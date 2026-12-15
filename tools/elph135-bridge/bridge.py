#!/usr/bin/env python3
"""
bridge.py - local web bridge for the DOOM PTP mailbox (Canon ELPH 135 / IXUS 145, CHDK).

  browser / phone  --HTTP-->  bridge.py  --stdin/stdout lines-->  chdkptp (bridge.lua)  --USB/PTP-->  camera (DOOM launcher mailbox)

Needs only Python 3.8+ (standard library) and chdkptp. See README.md.
Usage:  py bridge.py --chdkptp "C:\\Users\\Admin\\Music\\chdkptp-r1528\\chdkptp.exe"
        py bridge.py --mock            (no camera: a simulated mailbox, for trying the web page)
"""
import argparse
import collections
import json
import os
import queue
import re
import secrets
import shutil
import socket
import struct
import subprocess
import sys
import threading
import time
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

HERE = os.path.dirname(os.path.abspath(__file__))
RELEASE_ALL = 0x8000          # mailbox command word: release every key the host holds down
WDOG_MS = 3000                # launcher watchdog: injected keys are released after this long without host activity
CLIENT_DEADMAN_S = 1.5        # no request from the web page for this long -> release all keys
POLL_ACTIVE_S = 0.10          # poll rate while a page is open
POLL_IDLE_S = 0.50            # poll rate when nobody is looking
HEARTBEAT_S = 1.0
VIDEO_MS = 50                 # asked of the launcher: a new snapshot at most every 50 ms (it never goes below 30)
VIDEO_PERIOD_S = 0.05         # how often the worker tries to fetch one while a page watches
POLL_VIDEO_S = 0.25           # while a page watches the video, the status poll slows down to this (every PTP command costs about one game frame)
VIDEO_IDLE_STOP_S = 3.0       # no /api/frame request for this long -> tell the launcher to stop copying frames


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, flush=True)


def is_wsl():
    try:
        with open('/proc/version') as f:
            return 'microsoft' in f.read().lower()
    except OSError:
        return False


def win_path(p):
    """WSL: turn a Linux path into the Windows path a Windows .exe (chdkptp.exe) can open, e.g. /mnt/d/x -> D:/x"""
    try:
        out = subprocess.run(['wslpath', '-m', p], capture_output=True, text=True, timeout=5).stdout.strip()
        if out:
            return out
    except (OSError, subprocess.SubprocessError):
        pass
    m = re.match(r'^/mnt/([a-zA-Z])/(.*)$', p)
    return (m.group(1).upper() + ':/' + m.group(2)) if m else p


def make_png(w, h, pal, pix):
    """8-bit indexed PNG from a palette (768 bytes r,g,b) and w*h palette indices: small and cheap to make, every browser shows it."""
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    raw = b''.join(b'\x00' + pix[y * w:(y + 1) * w] for y in range(h))     # filter type 0 on every row
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 3, 0, 0, 0)) + chunk(b'PLTE', pal[:768])
            + chunk(b'IDAT', zlib.compress(raw, 1)) + chunk(b'IEND', b''))


# ----------------------------------------------------------------------------------------------------------------------------------
# Links to the camera: both speak the same text protocol as bridge.lua
# ----------------------------------------------------------------------------------------------------------------------------------
class LinkError(Exception):
    pass


class ChdkptpLink:
    """Starts chdkptp running bridge.lua and exchanges one line per command / one '@' line per reply."""

    def __init__(self, exe, verbose=False):
        self.exe = exe
        self.verbose = verbose
        self.proc = None
        self.rx = queue.Queue()
        self.lock = threading.Lock()

    def start(self, ready_timeout=20.0):
        self.stop()
        env = dict(os.environ)
        args = list(self.exe) if isinstance(self.exe, list) else [self.exe]
        here = HERE.replace('\\', '/')
        if os.name != 'nt' and str(args[-1]).lower().endswith('.exe'):
            here = win_path(HERE)                      # WSL running the Windows chdkptp.exe: it needs a Windows path (keep this folder on a Windows drive)
            if here.startswith('/') or here.startswith('//wsl'):
                log('warning: this folder is inside the Linux filesystem (%s); chdkptp.exe may not open it. Move the folder to a Windows drive, e.g. /mnt/d/...' % here)
        env['BRIDGE_DIR'] = here
        script = here + '/bridge.lua'
        cwd = None
        if len(args) == 1 and os.path.isfile(args[0]):
            args[0] = os.path.abspath(args[0])
            cwd = os.path.dirname(args[0])             # chdkptp finds its lua/ folder next to the exe
        cmd = args + ['-c', "-e!dofile('%s')" % script]
        try:
            self.proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                         env=env, cwd=cwd, bufsize=-1)
        except OSError as e:
            raise LinkError('cannot start chdkptp: %s' % e)
        self.rx = queue.Queue()
        threading.Thread(target=self._reader, args=(self.proc, self.rx), daemon=True).start()
        deadline = time.time() + ready_timeout
        while time.time() < deadline:
            try:
                line = self.rx.get(timeout=0.2)
            except queue.Empty:
                if self.proc.poll() is not None:
                    raise LinkError('chdkptp exited (code %s): is the camera connected and CHDK running?' % self.proc.returncode)
                continue
            if line == 'ready':
                return
            if line is None:
                raise LinkError('chdkptp exited before it was ready (camera connected? driver? another chdkptp still running?)')
        raise LinkError('chdkptp did not become ready in %.0f s' % ready_timeout)

    def _reader(self, proc, rx):
        try:
            for raw in iter(proc.stdout.readline, b''):
                line = raw.decode('utf-8', 'replace').strip()
                if line.startswith('@'):
                    rx.put(line[1:].strip())
                elif line and self.verbose:
                    log('chdkptp:', line)
        except (OSError, ValueError):
            pass
        rx.put(None)                      # EOF marker

    def call(self, line, timeout=3.0):
        with self.lock:
            if not self.proc or self.proc.poll() is not None:
                raise LinkError('chdkptp is not running')
            try:
                self.proc.stdin.write((line + '\n').encode())
                self.proc.stdin.flush()
            except (OSError, ValueError) as e:
                raise LinkError('write to chdkptp failed: %s' % e)
            try:
                reply = self.rx.get(timeout=timeout)
            except queue.Empty:
                raise LinkError('no reply from chdkptp within %.1f s (camera busy, game paused, or Settings -> Yield CPU to chdkptp is OFF?)' % timeout)
            if reply is None:
                raise LinkError('chdkptp exited')
            return reply

    def stop(self):
        p, self.proc = self.proc, None
        if p and p.poll() is None:
            try:
                p.stdin.write(b'Q\n')
                p.stdin.flush()
            except (OSError, ValueError):
                pass
            try:
                p.wait(timeout=1.5)
            except subprocess.TimeoutExpired:
                p.kill()


class MockLink:
    """A simulated launcher mailbox, so the web page can be tried without a camera."""

    def __init__(self):
        self.t0 = time.time()
        self.held = set()
        self.nkeys = 0
        self.cmd_rd = 0
        self.evt_wr = 0
        self.events = []
        self.wdog = 0
        self.last_activity = time.time()
        self.last_phys = time.time()
        self.vid_ms = 0
        self.alive = False

    def start(self, ready_timeout=0):
        self.alive = True
        self.t0 = time.time()

    def stop(self):
        self.alive = False

    def _tick(self):
        now = time.time()
        if self.wdog and self.held and now - self.last_activity > self.wdog / 1000.0:
            self.held.clear()
        if now - self.last_phys > 4.0:       # a pretend physical key press on the camera now and then
            self.last_phys = now
            for down in (1, 0):
                self.events.append((1 << 28) | (int((now * 1000) % 4096) << 16) | (0x100 if down else 0) | 0xAD)
                self.evt_wr += 1

    def call(self, line, timeout=3.0):
        if not self.alive:
            raise LinkError('mock link stopped')
        time.sleep(0.012)                     # about what one PTP command costs while a game runs
        parts = line.split()
        cmd = parts[0] if parts else ''
        self._tick()
        if cmd == 'S':
            self.last_activity = time.time()
            for w in map(int, parts[1:]):
                self.cmd_rd += 1
                if w & 0x8000:
                    self.held.clear()
                elif w & 0x100:
                    self.held.add(w & 255)
                    self.nkeys += 1
                else:
                    self.held.discard(w & 255)
                    self.nkeys += 1
            return 'ok'
        if cmd == 'P':
            ms = int((time.time() - self.t0) * 1000)
            ev, self.events = self.events, []
            vseq = (int(ms / max(self.vid_ms, 30)) + 1) if self.vid_ms else 0
            head = 'p %d %d 1 %d %d %d %d 0 1 %d %d 320 200 %d' % (ms // 28, ms, self.cmd_rd, self.nkeys, self.evt_wr, self.wdog,
                                                                  self.vid_ms, vseq, len(ev))
            return head + (' ' + ' '.join(map(str, ev)) if ev else '')
        if cmd == 'M':
            self.vid_ms = int(parts[1]) if len(parts) > 1 else 0
            return 'ok'
        if cmd == 'V':
            if not self.vid_ms:
                return 'v none novideo'
            ms = int((time.time() - self.t0) * 1000)
            seq = int(ms / max(self.vid_ms, 30)) + 1
            if seq == (int(parts[1]) if len(parts) > 1 else 0):
                return 'v none same'
            pal = bytes(((i * 3) & 255, (255 - i) & 255, (i * 7) & 255) [j] for i in range(256) for j in range(3))
            shift = (ms // 20) & 255
            pix = bytes(((x + y // 4 + shift) & 255) for y in range(200) for x in range(320))   # moving test pattern
            return 'v %d 320 200 %s' % (seq, (pal + pix).hex())
        if cmd == 'W':
            self.wdog = int(parts[1]) if len(parts) > 1 else 0
            return 'ok'
        if cmd == 'H':
            self.last_activity = time.time()
            return 'ok'
        return 'err unknown command'


# ----------------------------------------------------------------------------------------------------------------------------------
# The bridge: one worker thread owns the link; HTTP handlers only queue work and read the shared state
# ----------------------------------------------------------------------------------------------------------------------------------
class Bridge:
    def __init__(self, link, verbose=False):
        self.link = link
        self.verbose = verbose
        self.q = queue.Queue()
        self.lock = threading.Lock()
        self.stop_flag = False
        self.state = 'starting'           # starting | ok | nomailbox | down
        self.message = 'starting chdkptp...'
        self.held = set()                 # keys the web page holds down (for the dead-man release)
        self.last_seen = 0.0              # last request from a web page
        self.events = collections.deque(maxlen=200)
        self.ev_id = 0
        self.status = {'frames': 0, 'ticks': 0, 'flags': 0, 'cmd_rd': 0, 'nkeys': 0, 'evt_wr': 0, 'wdog_ms': 0, 'lost': 0}
        self.fps = 0.0
        self.lat_send_ms = 0.0
        self.lat_poll_ms = 0.0
        self._prev = None
        self._errs = 0
        self._last_poll = 0.0
        self._last_hb = 0.0
        self._next_retry = 0.0
        # video
        self.last_video_req = 0.0          # last /api/frame request from a web page
        self.vid_avail = False
        self.vid_cond = threading.Condition()
        self.frame = None                  # {'id', 'w', 'h', 'png'}
        self.frame_id = 0
        self.vid_fps = 0.0
        self._vid_count = 0
        self._vid_t0 = time.time()
        self._vms = 0                      # the launcher's current vid_ms (from the last poll)
        self._vseq_prev = 0
        self._vid_on = False
        self._vid_seq_sent = 0             # launcher's sequence number of the last frame we took
        self._last_vid = 0.0
        self.thread = threading.Thread(target=self._run, daemon=True)

    # ---- called from HTTP threads
    def touch(self):
        self.last_seen = time.time()

    def submit_keys(self, events):
        """events: list of (code, down). Returns (ok, why)."""
        if self.state not in ('ok',):
            return False, self.message
        words = []
        with self.lock:
            for code, down in events:
                words.append((code & 255) | (0x100 if down else 0))
                (self.held.add if down else self.held.discard)(code & 255)
        self.q.put(words)
        return True, ''

    def release_all(self):
        with self.lock:
            self.held.clear()
        self.q.put([RELEASE_ALL])

    def snapshot(self, since):
        with self.lock:
            evs = [e for e in self.events if e['id'] > since]
            return {
                'state': self.state, 'message': self.message, 'fps': round(self.fps, 1),
                'lat_send_ms': round(self.lat_send_ms, 1), 'lat_poll_ms': round(self.lat_poll_ms, 1),
                'held': sorted(self.held), 'events': evs, 'last_id': self.ev_id,
                'vid_avail': self.vid_avail, 'vid_fps': round(self.vid_fps, 1), 'vid_ms': self._vms, **self.status,
            }

    def wait_frame(self, after, timeout=0.4):
        """Long poll: the newest frame if it is newer than 'after', else wait a little. Also tells the worker a page is watching."""
        self.last_video_req = time.time()
        end = time.time() + timeout
        with self.vid_cond:
            while not (self.frame and self.frame['id'] > after):
                left = end - time.time()
                if left <= 0 or self.stop_flag:
                    return None
                self.vid_cond.wait(left)
            return self.frame

    # ---- worker thread
    def start(self):
        self.thread.start()

    def stop(self):
        self.stop_flag = True
        try:
            if self.state == 'ok':
                self.link.call('S %d' % RELEASE_ALL, timeout=1.0)
                if self._vid_on:
                    self.link.call('M 0', timeout=1.0)
        except LinkError:
            pass
        self.link.stop()

    def _set(self, state, message):
        if state != self.state or message != self.message:
            log('link:', state, '-', message)
        self.state, self.message = state, message

    def _connect(self):
        if time.time() < self._next_retry:
            time.sleep(0.2)
            return
        self._set('starting', 'starting chdkptp...')
        try:
            self.link.start()
            self._errs = 0
            self._prev = None
            self._set('nomailbox', 'connected, waiting for the game (mailbox not found yet)')
        except LinkError as e:
            self._set('down', str(e))
            self._next_retry = time.time() + 3.0

    def _fail(self, why):
        self._errs += 1
        if self._errs >= 3:
            self._set('down', why)
            self.link.stop()
            self._next_retry = time.time() + 2.0
        else:
            self.message = why                       # transient: keep the state, keys are still accepted
            if self.verbose:
                log('transient link error:', why)

    def _call(self, line, timeout=3.0):
        t = time.time()
        reply = self.link.call(line, timeout=timeout)
        return reply, (time.time() - t) * 1000.0

    def _poll(self):
        self._last_poll = time.time()
        reply, ms = self._call('P')
        if reply.startswith('err'):
            if 'no mailbox' in reply or 'magic' in reply or 'version' in reply:
                self._errs = 0
                self._prev = None
                self._set('nomailbox', reply[4:] or 'mailbox not found: start a game (not paused)')
            else:
                self._fail(reply)
            return
        p = reply.split()
        if not p or p[0] != 'p' or len(p) < 15:
            self._fail('bad reply: %s' % reply[:80])
            return
        v = [int(x) for x in p[1:]]
        frames, ticks, flags, cmd_rd, nkeys, evt_wr, wdog, lost, vflags, vms, vseq, vw, vh, n = v[:14]
        raws = v[14:14 + n]
        self.vid_avail = bool(vflags & 1)
        self._vms = vms
        if vseq < self._vseq_prev:                        # the game restarted: its snapshot numbering starts again
            self._vid_seq_sent = 0
        self._vseq_prev = vseq
        self._errs = 0
        with self.lock:
            self.lat_poll_ms = ms
            if self._prev and ticks > self._prev[1]:
                self.fps = (frames - self._prev[0]) * 1000.0 / (ticks - self._prev[1])
            self._prev = (frames, ticks)
            self.status = {'frames': frames, 'ticks': ticks, 'flags': flags, 'cmd_rd': cmd_rd, 'nkeys': nkeys,
                           'evt_wr': evt_wr, 'wdog_ms': wdog, 'lost': lost}
            for raw in raws:
                typ = raw >> 28
                self.ev_id += 1
                e = {'id': self.ev_id, 'type': typ, 't': (raw >> 16) & 0xFFF}
                if typ == 1:
                    e['key'] = raw & 0xFF
                    e['down'] = bool(raw & 0x100)
                self.events.append(e)
        self._set('ok', 'game running, mailbox connected')
        if wdog == 0:                                  # the launcher resets it whenever the game (re)starts
            self._call('W %d' % WDOG_MS)

    def _video_step(self):
        """One video exchange: (re)arm the launcher if needed, then ONE read of the snapshot buffer."""
        if not self._vid_on or self._vms == 0:
            self._call('M %d' % VIDEO_MS)
            self._vid_on = True
            self._vid_seq_sent = 0
            self._vms = VIDEO_MS
        self._last_vid = time.time()
        reply, ms = self._call('V %d' % self._vid_seq_sent, timeout=6.0)
        if reply.startswith('err'):
            self._fail(reply)
            return
        self._errs = 0
        if not reply.startswith('v ') or reply.startswith('v none'):
            return                                          # same / torn / novideo: try again next time
        try:
            _, seq, w, h, hx = reply.split(' ', 4)
            seq, w, h = int(seq), int(w), int(h)
            data = bytes.fromhex(hx)
            pal, pix = data[:768], data[768:768 + w * h]
            if len(pix) != w * h or w < 1 or h < 1:
                return
            png = make_png(w, h, pal, pix)
        except ValueError:
            return
        self._vid_seq_sent = seq
        with self.vid_cond:
            self.frame_id += 1
            self.frame = {'id': self.frame_id, 'w': w, 'h': h, 'png': png}
            self.vid_cond.notify_all()
        self._vid_count += 1
        now = time.time()
        if now - self._vid_t0 >= 1.0:
            self.vid_fps = self._vid_count / (now - self._vid_t0)
            self._vid_count, self._vid_t0 = 0, now

    def _run(self):
        while not self.stop_flag:
            try:
                if self.state in ('starting', 'down'):
                    self._vid_on = False
                    self._connect()
                    continue
                now = time.time()
                active = (now - self.last_seen) < 3.0
                watching = (now - self.last_video_req) < VIDEO_IDLE_STOP_S
                # a web page that disappeared must not leave a key held down
                with self.lock:
                    stale = bool(self.held) and (now - self.last_seen) > CLIENT_DEADMAN_S
                    if stale:
                        self.held.clear()
                if stale and self.state == 'ok':
                    log('web page gone: releasing all keys')
                    self.q.put([RELEASE_ALL])
                poll_every = POLL_ACTIVE_S if active else POLL_IDLE_S
                if watching and self.vid_avail:
                    poll_every = max(poll_every, POLL_VIDEO_S)
                due = self._last_poll + poll_every
                if watching and self.vid_avail:
                    due = min(due, self._last_vid + VIDEO_PERIOD_S)
                wait = max(0.0, min(due - now, 0.1))
                words = []
                try:
                    words.extend(self.q.get(timeout=wait))
                    while True:
                        words.extend(self.q.get_nowait())
                except queue.Empty:
                    pass
                if words and self.state == 'ok':
                    for i in range(0, len(words), 48):
                        reply, ms = self._call('S ' + ' '.join(str(w) for w in words[i:i + 48]))
                        self.lat_send_ms = ms
                        if reply.startswith('err'):
                            self._fail(reply)
                            break
                        self._errs = 0
                if self.q.empty():
                    if time.time() - self._last_poll >= poll_every:
                        self._poll()
                    watching = (time.time() - self.last_video_req) < VIDEO_IDLE_STOP_S
                    if self.state == 'ok' and self.vid_avail and watching:
                        if time.time() - self._last_vid >= VIDEO_PERIOD_S and self.q.empty():
                            self._video_step()
                    elif self._vid_on and self.state == 'ok' and not watching:
                        self._call('M 0')                    # nobody watches: the launcher stops copying frames
                        self._vid_on = False
                if self.state == 'ok' and active and time.time() - self._last_hb >= HEARTBEAT_S:
                    self._last_hb = time.time()
                    self._call('H')
            except LinkError as e:
                self._fail(str(e))
            except Exception as e:                       # never let the worker die
                log('worker error:', repr(e))
                self._fail(repr(e))
                time.sleep(0.2)


# ----------------------------------------------------------------------------------------------------------------------------------
# HTTP
# ----------------------------------------------------------------------------------------------------------------------------------
def make_handler(bridge, token):
    index_path = os.path.join(HERE, 'web', 'index.html')

    class Handler(BaseHTTPRequestHandler):
        protocol_version = 'HTTP/1.1'

        def log_message(self, *a):
            pass

        def _auth(self, qs):
            if not token:
                return True
            got = self.headers.get('X-Token') or (qs.get('t') or [''])[0]
            return secrets.compare_digest(got, token)

        def _send(self, code, body, ctype='application/json'):
            if isinstance(body, (dict, list)):
                body = json.dumps(body).encode()
            elif isinstance(body, str):
                body = body.encode()
            self.send_response(code)
            self.send_header('Content-Type', ctype)
            self.send_header('Content-Length', str(len(body)))
            self.send_header('Cache-Control', 'no-store')
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            u = urlparse(self.path)
            qs = parse_qs(u.query)
            if not self._auth(qs):
                return self._send(403, {'ok': False, 'why': 'bad or missing token'})
            if u.path == '/':
                try:
                    with open(index_path, 'rb') as f:
                        return self._send(200, f.read(), 'text/html; charset=utf-8')
                except OSError:
                    return self._send(500, 'web/index.html missing', 'text/plain')
            if u.path == '/api/frame':
                bridge.touch()
                try:
                    after = int((qs.get('after') or ['0'])[0])
                except ValueError:
                    after = 0
                fr = bridge.wait_frame(after)
                if fr is None:
                    self.send_response(204)
                    self.send_header('Cache-Control', 'no-store')
                    self.send_header('Content-Length', '0')
                    self.end_headers()
                    return
                self.send_response(200)
                self.send_header('Content-Type', 'image/png')
                self.send_header('Content-Length', str(len(fr['png'])))
                self.send_header('Cache-Control', 'no-store')
                self.send_header('X-Seq', str(fr['id']))
                self.send_header('X-W', str(fr['w']))
                self.send_header('X-H', str(fr['h']))
                self.end_headers()
                self.wfile.write(fr['png'])
                return
            if u.path == '/api/status':
                bridge.touch()
                try:
                    since = int((qs.get('since') or ['0'])[0])
                except ValueError:
                    since = 0
                return self._send(200, bridge.snapshot(since))
            return self._send(404, {'ok': False, 'why': 'not found'})

        def do_POST(self):
            u = urlparse(self.path)
            qs = parse_qs(u.query)
            try:
                n = int(self.headers.get('Content-Length') or 0)
            except ValueError:
                n = -1
            if n < 0 or n > 8192:
                self.close_connection = True
                return self._send(413, {'ok': False, 'why': 'body too large or bad length'})
            raw = self.rfile.read(n) if n else b''          # always consume the body so a keep-alive connection stays in sync
            if not self._auth(qs):
                return self._send(403, {'ok': False, 'why': 'bad or missing token'})
            try:
                data = json.loads(raw) if raw else {}
                if not isinstance(data, dict):
                    raise ValueError
            except ValueError:
                return self._send(400, {'ok': False, 'why': 'bad json'})
            bridge.touch()
            if u.path == '/api/keys':
                evs = []
                try:
                    for code, down in data.get('ev', [])[:64]:
                        code = int(code)
                        if not 0 <= code <= 255:
                            raise ValueError
                        evs.append((code, bool(down)))
                except (ValueError, TypeError):
                    return self._send(400, {'ok': False, 'why': 'ev must be [[code 0..255, down 0/1], ...]'})
                ok, why = bridge.submit_keys(evs)
                return self._send(200 if ok else 503, {'ok': ok, 'why': why, 'queued': len(evs) if ok else 0})
            if u.path == '/api/release':
                bridge.release_all()
                return self._send(200, {'ok': True})
            return self._send(404, {'ok': False, 'why': 'not found'})

    return Handler


def lan_ips():
    ips = []
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(('10.255.255.255', 1))          # no packet is sent; just asks the OS which interface would be used
        ips.append(s.getsockname()[0])
        s.close()
    except OSError:
        pass
    try:
        for ip in socket.gethostbyname_ex(socket.gethostname())[2]:
            if ip not in ips and not ip.startswith('127.'):
                ips.append(ip)
    except OSError:
        pass
    return ips or ['127.0.0.1']


def find_chdkptp(arg):
    if arg:
        return arg
    env = os.environ.get('CHDKPTP')
    if env:
        return env
    found = shutil.which('chdkptp') or shutil.which('chdkptp.exe')
    if found:
        return found
    default = r'C:\Users\Admin\Music\chdkptp-r1528\chdkptp.exe'
    return default if os.path.isfile(default) else None


def main(argv=None):
    global VIDEO_MS, POLL_VIDEO_S
    ap = argparse.ArgumentParser(description='Local web bridge for the DOOM PTP mailbox')
    ap.add_argument('--chdkptp', help='path to chdkptp(.exe); also read from the CHDKPTP environment variable')
    ap.add_argument('--host', default='0.0.0.0', help='address to listen on (default: all interfaces, so a phone on the same WiFi can connect)')
    ap.add_argument('--port', type=int, default=8765)
    ap.add_argument('--no-token', action='store_true', help='do NOT require the secret token (anyone on your network could press keys)')
    ap.add_argument('--token', help='use this token instead of a random one')
    ap.add_argument('--video-ms', type=int, default=VIDEO_MS, help='ask the launcher for a snapshot at most every N ms (default %d; it never goes below 30). Lower = more new frames, but the game slows a little' % VIDEO_MS)
    ap.add_argument('--video-poll-ms', type=int, default=int(POLL_VIDEO_S * 1000), help='status poll interval while the video is watched (default %d ms). Higher leaves more PTP time for video' % int(POLL_VIDEO_S * 1000))
    ap.add_argument('--mock', action='store_true', help='simulate the camera (no chdkptp, no hardware)')
    ap.add_argument('--verbose', action='store_true', help='also print what chdkptp itself prints')
    args = ap.parse_args(argv)

    VIDEO_MS = max(30, args.video_ms)
    POLL_VIDEO_S = max(0.1, args.video_poll_ms / 1000.0)
    if args.mock:
        link = MockLink()
    else:
        exe = find_chdkptp(args.chdkptp)
        if not exe:
            sys.exit('chdkptp not found. Use --chdkptp "C:\\path\\to\\chdkptp.exe" (or set CHDKPTP).')
        if isinstance(exe, str) and ' ' in exe and not os.path.isfile(exe):
            exe = exe.split()                           # allows e.g.  --chdkptp "python3 tests/fake_chdkptp.py"
        link = ChdkptpLink(exe, verbose=args.verbose)
    token = '' if args.no_token else (args.token or secrets.token_urlsafe(9))
    bridge = Bridge(link, verbose=args.verbose)
    srv = ThreadingHTTPServer((args.host, args.port), make_handler(bridge, token))
    srv.daemon_threads = True
    bridge.start()
    suffix = ('/?t=' + token) if token else '/'
    log('bridge ready. Open on this PC:  http://127.0.0.1:%d%s' % (args.port, suffix))
    if args.host in ('0.0.0.0', ''):
        for ip in lan_ips():
            log('               on a phone:  http://%s:%d%s' % (ip, args.port, suffix))
    if is_wsl():
        log('WSL detected: from the Windows browser use http://localhost:%d%s .' % (args.port, suffix))
        log('A phone on your WiFi cannot reach the WSL address printed above unless WSL uses mirrored networking or a port proxy (see README).')
    log('start a DOOM game on the camera (not paused); Ctrl+C here to stop (all keys are released).')
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        log('stopping...')
        bridge.stop()
        srv.server_close()


if __name__ == '__main__':
    main()
