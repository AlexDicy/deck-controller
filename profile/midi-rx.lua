-- The Grid Editor profile's MIDI receive code: paste it into the code block of the MIDI receive
-- action on the System element (without the wrapper lines the editor adds). The daemon drives the LEDs
-- through it, so with this in place "Sync LED intensity" and "Update intensity automatically" should
-- be off everywhere.
--
--   CC 32..39  intensity of element 0..7, 0..127
--   CC 60..83  colour: three controllers per element (red, green, blue), 0..127 each, doubled here
--
-- FULL is what `led_value` takes for full intensity: 0..255 on this firmware (confirmed on the
-- device; the first version of this script passed 100 and so never reached full brightness).
local FULL = 255

dc_rgb = dc_rgb or {}
dc_level = dc_level or {}
local cmd, p1, p2 = event[2], event[3], event[4]

if cmd == 176 and p1 >= 32 and p1 <= 39 then
  local e = p1 - 32
  dc_level[e] = math.floor(p2 * FULL / 127 + 0.5)
  led_value(e, 1, dc_level[e])
  if dc_rgb[e] then
    led_value(e, 2, dc_level[e])
  end
elseif cmd == 176 and p1 >= 60 and p1 <= 83 then
  local n = p1 - 60
  local e = math.floor(n / 3)
  local part = (n % 3) + 1
  dc_rgb[e] = dc_rgb[e] or { 0, 0, 0 }
  dc_rgb[e][part] = math.min(255, p2 * 2)
  -- Layer 1 is the profile's own gradient, and its low end is not black, so an element the daemon
  -- colours would stay lit at intensity 0. Black it out: the daemon's colour is layer 2 alone.
  led_color(e, 1, 0, 0, 0)
  led_color(e, 2, dc_rgb[e][1], dc_rgb[e][2], dc_rgb[e][3])
  -- The colour keeps the level the daemon last set, so a colour change never undoes the brightness
  -- and never lights an element while the LEDs are off.
  led_value(e, 2, dc_level[e] or FULL)
end
