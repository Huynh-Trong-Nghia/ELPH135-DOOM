-- mbx.lua v2 : PC-side helper for the DOOM PTP mailbox (protocol version 2), for chdkptp r1528.
-- Use:  connect          (the game must be running, not paused)
--       !dofile('D:/Downloads/mbx.lua')     -- defines the global table 'mbx' and runs nothing
--       !mbx.test()                          -- header, command/event costs, key latency, burst, physical-key events
-- Hold a key:  !mbx.key(mbx.DK.LEFT,true)  ...  !mbx.key(mbx.DK.LEFT,false).  tap(code, hold_ms): 2nd argument is a time in ms, NOT true/false.
-- Watchdog: !mbx.wdog(ms) releases every injected key after ms without host activity (0 = off; test() switches it off at the end).
-- Other:  !mbx.poll()   !mbx.tap(mbx.DK.FIRE)   !mbx.key(mbx.DK.UP,true)   !mbx.key(mbx.DK.UP,false)   !mbx.release_all()
-- Layout and rules: docs/reference/PTP-MAILBOX.md (repository root)
-- Cost model (measured in game): about one PTP command per game frame, so an exchange = ONE write (commands) + ONE read (header + events).
local M = {}
M.ADDR    = 0x02F9F000          -- cached alias; PTP DMA reads/writes the same RAM the launcher sees through 0x42F9F000
M.MAGIC   = 0x58424D44
M.VERSION = 2
M.W = { magic=0, version=1, size=2, frames=3, ticks=4, flags=5, cmd_rd=7, pc_hb=8, wdog_ms=9, nkeys=10, evt_wr=11,
        vid_flags=12, vid_addr=13, vid_size=14, vid_ms=15, vid_seq=16, vid_w=17, vid_h=18 }   -- 12..18: video snapshot (see PTP-MAILBOX.md)
M.EVT_OFF, M.EVT_N = 32, 64     -- event ring (launcher -> host), words 32..95
M.CMD_OFF, M.CMD_N = 128, 256   -- command ring (host -> launcher), words 128..383
M.READ_BYTES = 384              -- header + event ring in ONE GetMemory
M.DK = { RIGHT=0xae, LEFT=0xac, UP=0xad, DOWN=0xaf, STRL=0xa0, STRR=0xa1, USE=0xa2, FIRE=0xa3,
         ESC=27, ENTER=13, TAB=9, RUN=0x80+0x36 }
local OC_CHDK, CMD_SETMEM = 0x9999, 2      -- CHDK PTP opcode and its SetMemory sub-command (core/ptp.h of this CHDK build)
local function now() return ticktime.get() end
local function u32(v)
  v = v % 4294967296
  return string.char(v%256, math.floor(v/256)%256, math.floor(v/65536)%256, math.floor(v/16777216)%256)
end
local function rd32(s, wi)                   -- word index wi (0-based) of string s
  local a,b,c,d = string.byte(s, wi*4+1, wi*4+4)
  return a + b*256 + c*65536 + d*16777216
end
function M.setmem(addr, s) con:ptp_txn(OC_CHDK, CMD_SETMEM, addr, #s, {data=s}) end

local last_h                                  -- header of the last poll (video address/size come from it)
local sent, acked, last_evt, last_frames    -- sent: commands written so far; acked: launcher's consumed count (from the last poll)

-- ONE GetMemory (384 B): returns header table, list of new events, number of events lost (the ring holds 64)
function M.poll()
  local d = con:getmem(M.ADDR, M.READ_BYTES)
  local h = {}
  for name, i in pairs(M.W) do h[name] = rd32(d, i) end
  if h.magic ~= M.MAGIC then error(string.format("no mailbox here (magic=%08x). Is the game running, not paused, and A/DOOMMBX.OFF absent?", h.magic)) end
  if h.version ~= M.VERSION then error(string.format("mailbox is protocol version %d, this mbx.lua speaks %d", h.version, M.VERSION)) end
  last_h = h
  if last_frames and h.frames < last_frames then sent, last_evt = nil, nil end   -- the game was restarted: new mailbox, start over
  last_frames = h.frames
  acked = h.cmd_rd
  if not sent then sent = h.cmd_rd end       -- first contact: nothing is in flight
  if not last_evt then last_evt = h.evt_wr end -- first contact: only events from now on
  local first, lost, ev = last_evt, 0, {}
  if h.evt_wr - first > M.EVT_N then lost = h.evt_wr - first - M.EVT_N; first = h.evt_wr - M.EVT_N end
  for n = first, h.evt_wr - 1 do
    local w = rd32(d, M.EVT_OFF + (n % M.EVT_N))
    local typ = math.floor(w / 268435456)
    ev[#ev+1] = { type = typ, t = math.floor(w / 65536) % 4096, payload = w % 65536, raw = w,
                  key = (typ == 1) and (w % 256) or nil, down = (typ == 1) and (math.floor(w / 256) % 2 == 1) or nil }
  end
  last_evt = h.evt_wr
  return h, ev, lost
end
function M.show(h)
  h = h or M.poll()
  printf("magic=%08x ver=%d size=%d frames=%d ticks=%d flags=%d cmd_rd=%d wdog_ms=%d nkeys=%d evt_wr=%d\n",
         h.magic, h.version, h.size, h.frames, h.ticks, h.flags, h.cmd_rd, h.wdog_ms, h.nkeys, h.evt_wr)
  return h
end
-- ONE SetMemory per call (two only when the ring wraps). Every word carries its own tag, so no counter has to be written afterwards.
function M.send(words)
  if not sent then M.poll() end
  if (sent - acked) % 4294967296 + #words > M.CMD_N then M.poll() end
  if (sent - acked) % 4294967296 + #words > M.CMD_N then error("command ring would overflow: the launcher has not consumed enough yet") end
  local i = 1
  while i <= #words do
    local pos = sent % M.CMD_N
    local n = math.min(#words - i + 1, M.CMD_N - pos)
    local parts = {}
    for k = 0, n - 1 do
      local idx = (sent + k) % 32768
      parts[#parts+1] = u32((0x8000 + idx) * 65536 + words[i+k] % 65536)   -- tag in bits 31..16, command in bits 15..0
    end
    M.setmem(M.ADDR + (M.CMD_OFF + pos) * 4, table.concat(parts))
    sent = (sent + n) % 4294967296
    i = i + n
  end
end
function M.key(code, down) M.send({ (code % 256) + (down and 256 or 0) }) end
-- tap = down + up in ONE write; the launcher keeps the key held for at least one game frame (hold_ms: optional longer hold, in ms)
function M.tap(code, hold_ms)
  if type(hold_ms) ~= "number" then M.send({ (code % 256) + 256, (code % 256) }) return end   -- no / non-numeric 2nd argument: plain tap
  M.key(code, true)
  local t = now(); while (now() - t) * 1000 < hold_ms do end
  M.key(code, false)
end
function M.release_all()   M.send({ 0x8000 }) end
-- ---- video: the launcher copies the game frame into a snapshot buffer only while vid_ms is non-zero
function M.video_start(ms) M.setmem(M.ADDR + M.W.vid_ms * 4, u32(ms)) end        -- ms between snapshots (the launcher never goes below 30); 0 = off
-- ONE GetMemory of the whole snapshot buffer. Returns seq, w, h, palette (768 bytes r,g,b), pixels (w*h palette indices), or nil + reason:
-- 'novideo' (no buffer / not polled yet), 'torn' (the launcher was copying during the read: just try again), 'same' (nothing new since last_seq), 'badsize'.
function M.video_frame(last_seq)
  local h = last_h
  if not h or h.vid_addr == 0 or h.vid_size == 0 then return nil, 'novideo' end
  local d = con:getmem(h.vid_addr, h.vid_size)
  local seq_a = rd32(d, 0)
  local seq_b = rd32(d, (h.vid_size - 64) / 4)
  if seq_a == 0 or seq_a ~= seq_b then return nil, 'torn' end
  if seq_a == (last_seq or 0) then return nil, 'same' end
  local w, ht = rd32(d, 1), rd32(d, 2)
  if w < 1 or ht < 1 or w * ht > 64000 then return nil, 'badsize' end
  return seq_a, w, ht, d:sub(65, 64 + 768), d:sub(833, 832 + w * ht)
end
-- try it by hand:  !mbx.video_test()   or  !mbx.video_test(33)  (ms between snapshots, the launcher never goes below 30)
-- (the game must be running; prints frames/s and MB/s of the snapshot reads)
function M.video_test(ms)
  local h = M.poll(); M.show(h)
  if h.vid_flags % 2 ~= 1 then error('no video buffer (the launcher could not allocate it)') end
  M.video_start(ms or 50)
  local t0, got, same, torn, bytes, last = now(), 0, 0, 0, 0, 0
  while now() - t0 < 5.0 do
    local seq, a = M.video_frame(last)
    if seq then got = got + 1; last = seq; bytes = bytes + h.vid_size
    elseif a == 'same' then same = same + 1 elseif a == 'torn' then torn = torn + 1 end
  end
  local dt = now() - t0
  local h2 = M.poll()                           -- fresh header: the size of the last frame (the first poll was before the video started)
  M.video_start(0)
  printf("video (every %d ms): %d new frames in %.1f s = %.1f frames/s (%.2f MB/s); repeats %d, torn %d; %.0f reads/s; last frame %dx%d\n",
         ms or 50, got, dt, got / dt, bytes / 1048576 / dt, same, torn, (got + same + torn) / dt, h2.vid_w, h2.vid_h)
end
function M.wdog(ms)        M.setmem(M.ADDR + M.W.wdog_ms * 4, u32(ms)) end   -- 0 = off
local hbn = 0
function M.hb()            hbn = hbn + 1; M.setmem(M.ADDR + M.W.pc_hb * 4, u32(hbn)) end   -- counter: every call changes the word, so the launcher's watchdog sees activity
local function wait_ack(timeout)             -- polls until the launcher has consumed everything sent
  local t0 = now()
  while now() - t0 < timeout do
    M.poll()
    if acked == sent then return true, (now() - t0) * 1000 end
  end
  return false, timeout * 1000
end
function M.test()
  local h = M.poll(); M.show(h)
  M.wdog(3000)                               -- safety: stuck keys are released after 3 s without host activity
  local N = 20
  local t0 = now()
  for i = 1, N do M.poll() end
  printf("poll (header + events, %d B): %.2f ms\n", M.READ_BYTES, (now() - t0) * 1000 / N)
  t0 = now()
  for i = 1, N do M.tap(M.DK.RUN) end        -- RUN down+up: harmless
  printf("send (one tap = one SetMemory): %.2f ms\n", (now() - t0) * 1000 / N)
  wait_ack(2.0)
  local sum, worst, fails = 0, 0, 0
  for i = 1, N do
    local ts = now()
    M.tap(M.DK.RUN)
    local ok = wait_ack(2.0)
    local dt = (now() - ts) * 1000
    if ok then sum = sum + dt; if dt > worst then worst = dt end else fails = fails + 1 end
  end
  printf("tap -> acknowledged (1 write + polls): avg %.1f ms, worst %.1f ms, timeouts %d/%d\n", sum / math.max(1, N - fails), worst, fails, N)
  -- burst: 32 commands in ONE write
  local burst = {}
  for i = 1, 16 do burst[#burst+1] = (M.DK.RUN % 256) + 256; burst[#burst+1] = M.DK.RUN % 256 end
  local ts = now(); M.send(burst); local ok, dt = wait_ack(3.0)
  printf("burst of %d commands in one write -> acknowledged: %s, %.1f ms\n", #burst, ok and "yes" or "NO", (now() - ts) * 1000)
  -- events: physical keys the player presses on the camera
  printf("Press some physical keys on the camera now (3 s)...\n")
  local t1, shown = now(), 0
  while now() - t1 < 3.0 do
    local _, ev, lost = M.poll()
    for _, e in ipairs(ev) do
      if e.type == 1 then printf("  event: key %02x %s (game clock %d ms mod 4096)\n", e.key, e.down and "down" or "up", e.t); shown = shown + 1 end
    end
    if lost > 0 then printf("  (%d events lost)\n", lost) end
  end
  printf("%d key events seen\n", shown)
  M.wdog(0)                                  -- test() armed a 3 s watchdog; switch it off again so held keys (key(code,true)) are not released after 3 s
  M.show()
end
mbx = M
return M
