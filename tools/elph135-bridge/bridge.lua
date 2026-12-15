-- bridge.lua : runs INSIDE chdkptp. It keeps the USB/PTP connection to the camera and answers a tiny line protocol on stdin/stdout,
-- so that bridge.py (the web server) never has to speak PTP itself.
--   chdkptp -c -e"!dofile('D:/.../bridge/bridge.lua')"        (bridge.py starts it for you; set BRIDGE_DIR to this folder)
-- You can also try it by hand:  connect  then  !dofile('D:/.../bridge/bridge.lua')  then type  P  or  S 429 173 ...  (Q quits)
-- Every reply is ONE line that starts with '@'. Anything else chdkptp prints is noise and is ignored by bridge.py.
--   S w1 w2 ...  send mailbox command words (decimal; see PTP-MAILBOX.md)        -> @ok
--   P            poll (header + new events)                                      -> @p frames ticks flags cmd_rd nkeys evt_wr wdog_ms lost vflags vms vseq vw vh n raw1 .. rawn
--   W ms         set the launcher watchdog (0 = off)                             -> @ok
--   H            heartbeat (tells the watchdog the host is alive)                -> @ok
--   M ms         video snapshots every ms (0 = off)                              -> @ok
--   V seq        fetch a new video frame if its sequence differs from seq        -> @v <seq> <w> <h> <hex palette + pixels>   or   @v none <same|torn|novideo|badsize>
--   Q            quit                                                            -> @bye
--   errors       -> @err <message>
local dir = os.getenv('BRIDGE_DIR')
if not dir then                                   -- run by hand with !dofile(...): use the folder this script was loaded from
  local ok, info = pcall(function() return debug.getinfo(1, 'S').source end)
  dir = (ok and info and info:match('^@(.*)[/\\][^/\\]*$')) or '.'
end
dofile(dir .. '/mbx.lua')

local function out(s) io.stdout:write('@', s, '\n'); io.stdout:flush() end
local HEX = {}
for i = 0, 255 do HEX[string.char(i)] = string.format('%02x', i) end
local function hex(s) return (s:gsub('.', HEX)) end                -- binary -> hex text (stdout is a text stream on Windows)
local function num(v) return string.format('%.0f', v) end          -- %d would break above 2^31 on 32-bit longs
local function words(rest)
  local t = {}
  for w in rest:gmatch('%S+') do
    local v = tonumber(w)
    if not v then error('bad number: ' .. w) end
    t[#t+1] = v
  end
  return t
end

out('ready')
while true do
  local line = io.read()
  if not line then break end
  local cmd, rest = line:match('^%s*(%S+)%s*(.-)%s*$')
  if cmd == 'Q' then out('bye') break end
  local ok, err = pcall(function()
    if cmd == 'S' then
      mbx.send(words(rest))
      out('ok')
    elseif cmd == 'P' then
      local h, ev, lost = mbx.poll()
      local parts = { 'p', num(h.frames), num(h.ticks), num(h.flags), num(h.cmd_rd), num(h.nkeys), num(h.evt_wr), num(h.wdog_ms), num(lost),
                 num(h.vid_flags), num(h.vid_ms), num(h.vid_seq), num(h.vid_w), num(h.vid_h), num(#ev) }
      for i = 1, #ev do parts[#parts+1] = num(ev[i].raw) end
      out(table.concat(parts, ' '))
    elseif cmd == 'W' then
      mbx.wdog(tonumber(rest) or 0)
      out('ok')
    elseif cmd == 'H' then
      mbx.hb()
      out('ok')
    elseif cmd == 'M' then
      mbx.video_start(tonumber(rest) or 0)
      out('ok')
    elseif cmd == 'V' then
      local seq, a, b, pal, pix = mbx.video_frame(tonumber(rest) or 0)
      if not seq then
        out('v none ' .. tostring(a))                       -- a = the reason
      else
        io.stdout:write('@v ', num(seq), ' ', num(a), ' ', num(b), ' ', hex(pal), hex(pix), '\n')
        io.stdout:flush()
      end
    elseif cmd == nil then
      out('ok')
    else
      error('unknown command: ' .. tostring(cmd))
    end
  end)
  if not ok then out('err ' .. (tostring(err):gsub('[\r\n]+', ' '))) end
end
