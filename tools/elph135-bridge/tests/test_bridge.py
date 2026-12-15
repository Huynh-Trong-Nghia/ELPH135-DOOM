#!/usr/bin/env python3
"""Self-test of bridge.py without a camera: python3 tests/test_bridge.py"""
import json, os, subprocess, sys, threading, time, urllib.request, urllib.error, socket
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
import bridge as B
from http.server import ThreadingHTTPServer

fails = []
def check(name, cond, extra=''):
    print(('PASS ' if cond else 'FAIL ') + name + (('  ' + str(extra)) if extra != '' else ''))
    if not cond: fails.append(name)

def free_port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); p = s.getsockname()[1]; s.close(); return p

def http(port, method, path, body=None, token=None, raw=None):
    req = urllib.request.Request('http://127.0.0.1:%d%s' % (port, path), method=method,
                                 data=(raw if raw is not None else (json.dumps(body).encode() if body is not None else None)))
    req.add_header('Content-Type', 'application/json')
    if token: req.add_header('X-Token', token)
    try:
        with urllib.request.urlopen(req, timeout=5) as r:
            return r.status, r.read()
    except urllib.error.HTTPError as e:
        return e.code, e.read()

def get_frame(port, token, after=0):
    req = urllib.request.Request('http://127.0.0.1:%d/api/frame?after=%d' % (port, after))
    req.add_header('X-Token', token)
    try:
        with urllib.request.urlopen(req, timeout=8) as r:
            return r.status, dict(r.headers), r.read()
    except urllib.error.HTTPError as e:
        return e.code, dict(e.headers), e.read()

def png_info(b):
    import zlib, struct
    assert b[:8] == b'\x89PNG\r\n\x1a\n'
    pos, idat, w = 8, b'', None
    while pos < len(b):
        n = struct.unpack('>I', b[pos:pos+4])[0]; t = b[pos+4:pos+8]; d = b[pos+8:pos+8+n]
        crc = struct.unpack('>I', b[pos+8+n:pos+12+n])[0]
        assert crc == (zlib.crc32(t + d) & 0xFFFFFFFF), 'bad crc in ' + str(t)
        if t == b'IHDR': w, h, bd, ct = struct.unpack('>IIBB', d[:10])
        if t == b'PLTE': plte = len(d)
        if t == b'IDAT': idat += d
        pos += 12 + n
    raw = zlib.decompress(idat)
    return w, h, bd, ct, plte, len(raw)

def status(port, token, since=0):
    c, b = http(port, 'GET', '/api/status?since=%d' % since, token=token)
    return c, json.loads(b)

def wait_for(fn, timeout=6.0):
    t = time.time()
    while time.time() - t < timeout:
        v = fn()
        if v: return v
        time.sleep(0.05)
    return None

# ---------------------------------------------------------------- in-process, MockLink
mock = B.MockLink()
mock.last_phys = 0                       # a pretend physical key right away
br = B.Bridge(mock)
token = 'secret123'
port = free_port()
srv = ThreadingHTTPServer(('127.0.0.1', port), B.make_handler(br, token)); srv.daemon_threads = True
threading.Thread(target=srv.serve_forever, daemon=True).start()
br.start()

c, _ = http(port, 'GET', '/api/status')
check('no token -> 403', c == 403, c)
c, b = http(port, 'GET', '/?t=wrong')
check('wrong token on page -> 403', c == 403, c)
c, b = http(port, 'GET', '/?t=' + token)
check('page served with token', c == 200 and b'<title>DOOM remote' in b, c)
ok = wait_for(lambda: status(port, token)[1]['state'] == 'ok')
check('bridge reaches state ok', bool(ok))
s = status(port, token)[1]
check('watchdog armed by the bridge (3000 ms)', wait_for(lambda: mock.wdog == 3000) is not None, mock.wdog)
check('frames counting', wait_for(lambda: status(port, token)[1]['frames'] > 0) is not None)

c, b = http(port, 'POST', '/api/keys', {'ev': [[163, 1]]}, token)
check('key down accepted', c == 200 and json.loads(b)['queued'] == 1, (c, b))
check('camera sees FIRE held', wait_for(lambda: 163 in mock.held) is not None, mock.held)
s = status(port, token)[1]
check('held reported in status', 163 in s['held'], s['held'])
c, b = http(port, 'POST', '/api/keys', {'ev': [[163, 0]]}, token)
check('camera sees FIRE released', wait_for(lambda: 163 not in mock.held) is not None, mock.held)
c, b = http(port, 'POST', '/api/keys', {'ev': [[173, 1], [160, 1], [173, 0]]}, token)
check('batch of 3 in order', wait_for(lambda: mock.held == {160}) is not None, mock.held)
n0 = mock.nkeys
http(port, 'POST', '/api/release', {}, token)
check('release all', wait_for(lambda: not mock.held) is not None, mock.held)

c, b = http(port, 'POST', '/api/keys', {'ev': [[999, 1]]}, token)
check('out-of-range code -> 400', c == 400, c)
c, b = http(port, 'POST', '/api/keys', raw=b'not json', token=token)
check('bad json -> 400', c == 400, c)
c, b = http(port, 'POST', '/api/keys', {'ev': 'x'}, token)
check('bad ev -> 400', c == 400, c)
c, b = http(port, 'POST', '/api/keys', {'ev': [[1, 1]]}, 'nope')
check('POST with wrong token -> 403', c == 403, c)

since = 0
evs = []
def got_events():
    global since
    s = status(port, token, since)[1]
    since = s['last_id']; evs.extend(s['events'])
    return any(e['type'] == 1 and e.get('key') == 0xAD for e in evs)
check('physical key events delivered', wait_for(got_events) is not None, evs[:2])

# ---- video
s = status(port, token)[1]
check('status reports video available', s.get('vid_avail') is True, s.get('vid_avail'))
check('launcher video is off before anybody watches', mock.vid_ms == 0, mock.vid_ms)
c, h, body = get_frame(port, token, 0)
check('/api/frame returns a PNG', c == 200 and h.get('Content-Type') == 'image/png', (c, h.get('Content-Type')))
if c == 200:
    w, hh, bd, ct, plte, rawlen = png_info(body)
    check('PNG is 320x200, 8-bit indexed, 256-colour palette', (w, hh, bd, ct, plte) == (320, 200, 8, 3, 768), (w, hh, bd, ct, plte))
    check('PNG pixel data complete (200 rows of 1+320 bytes)', rawlen == 200 * 321, rawlen)
    check('X-W / X-H / X-Seq headers', h.get('X-W') == '320' and h.get('X-H') == '200' and int(h.get('X-Seq', '0')) >= 1, h)
    seq1 = int(h['X-Seq'])
    check('bridge armed the launcher (vid_ms = 50)', mock.vid_ms == 50, mock.vid_ms)
    c2, h2, body2 = get_frame(port, token, seq1)
    check('a newer frame arrives (id grows, picture moves)', c2 == 200 and int(h2['X-Seq']) > seq1 and body2 != body, (c2, h2.get('X-Seq'), seq1))
    c3, h3, _ = get_frame(port, token, 10 ** 9)
    check('nothing newer -> 204 after the long poll', c3 == 204, c3)
    check('video fps reported', wait_for(lambda: status(port, token)[1].get('vid_fps', 0) > 3) is not None, status(port, token)[1].get('vid_fps'))
time.sleep(B.VIDEO_IDLE_STOP_S + 1.5)
check('launcher video switched off when nobody watches', mock.vid_ms == 0, mock.vid_ms)

# dead-man: hold a key, then stop talking to the bridge
http(port, 'POST', '/api/keys', {'ev': [[174, 1]]}, token)
check('RIGHT held', wait_for(lambda: 174 in mock.held) is not None)
time.sleep(B.CLIENT_DEADMAN_S + 1.2)
check('dead-man released the key', 174 not in mock.held, mock.held)

# link failure: keys rejected while down
mock.alive = False
check('state goes down when the link dies', wait_for(lambda: br.state == 'down', 8) is not None, br.state)
c, b = http(port, 'POST', '/api/keys', {'ev': [[163, 1]]}, token)
check('keys refused with 503 while down', c == 503, (c, b))
br.stop_flag = True; srv.shutdown()

# ---------------------------------------------------------------- subprocess: real ChdkptpLink against fake_chdkptp.py
def run_bridge_proc(env_extra, extra_args=()):
    port = free_port()
    env = dict(os.environ); env.update(env_extra)
    p = subprocess.Popen([sys.executable, os.path.join(HERE, '..', 'bridge.py'), '--chdkptp',
                          '%s %s' % (sys.executable, os.path.join(HERE, 'fake_chdkptp.py')),
                          '--port', str(port), '--host', '127.0.0.1', '--token', 'tk'] + list(extra_args),
                         env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return p, port

p, port = run_bridge_proc({})
def st():
    try: return status(port, 'tk')[1]
    except Exception: return None
check('subprocess: state ok through the real link', wait_for(lambda: (st() or {}).get('state') == 'ok', 12) is not None, st())
c, b = http(port, 'POST', '/api/keys', {'ev': [[163, 1], [163, 0]]}, 'tk')
check('subprocess: keys accepted', c == 200, (c, b))
check('subprocess: nkeys counted by the fake camera', wait_for(lambda: (st() or {}).get('nkeys', 0) >= 2) is not None, st())
c, h, body = get_frame(port, 'tk', 0)
check('subprocess: video frame through the text pipe (130 KB hex line)', c == 200 and body[:4] == b'\x89PNG', (c, len(body)))
if c == 200:
    check('subprocess: PNG decodes to 320x200', png_info(body)[:2] == (320, 200), png_info(body)[:2])
p.terminate(); p.wait(timeout=5)

# fake dies after 12 commands -> bridge must report down, restart it and recover
p, port = run_bridge_proc({'FAKE_DIE_AFTER': '12'})
seen = set()
def watch():
    s = st()
    if s: seen.add(s['state'])
    return 'ok' in seen and ('down' in seen or 'starting' in seen) and (s or {}).get('state') == 'ok' and len(seen) >= 2
r = wait_for(watch, 25)
check('subprocess: link dies -> down/starting -> ok again', r is not None, seen)
p.terminate(); p.wait(timeout=5)

# no mailbox for 3 s, then it appears
p, port = run_bridge_proc({'FAKE_NOBOX_S': '3'})
seen = set()
def watch2():
    s = st()
    if s: seen.add(s['state'])
    return 'nomailbox' in seen and (s or {}).get('state') == 'ok'
check('subprocess: nomailbox -> ok when the game appears', wait_for(watch2, 15) is not None, seen)
p.terminate(); p.wait(timeout=5)

# tuning flags: --video-ms 33 reaches the launcher
p, port = run_bridge_proc({}, ['--video-ms', '33', '--video-poll-ms', '400'])
check('subprocess: ready for the flags test', wait_for(lambda: (st() or {}).get('state') == 'ok', 12) is not None)
get_frame(port, 'tk', 0)
check('--video-ms 33 is what the launcher is asked for', wait_for(lambda: (st() or {}).get('vid_ms') == 33) is not None, (st() or {}).get('vid_ms'))
p.terminate(); p.wait(timeout=5)

print('\n%d failure(s)' % len(fails) if fails else '\nALL PASSED')
sys.exit(1 if fails else 0)
