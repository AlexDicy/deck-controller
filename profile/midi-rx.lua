-- The Grid Editor profile's MIDI receive code: paste it into the code block of the MIDI receive
-- action on the System element (without the wrapper lines the editor adds). The daemon drives the LEDs
-- through it, so with this in place "Sync LED intensity" and "Update intensity automatically" should
-- be off everywhere.
--
--   CC 32..39  brightness of element 0..7, 0..127
--   CC 60..83  colour: three controllers per element (red, green, blue), 0..127 each, doubled here
--
-- An element that has been given a colour is dimmed by scaling the colour itself. `led_value` does
-- not do it: at 0 it left the colour lit on layer 2, measured on the device. A colour scaled to black
-- is dark. Elements that have only had a brightness, never a colour, still use `led_value`.
--
-- FULL is what `led_value` takes for full intensity: 0..255 on this firmware.
local FULL = 255

dc_rgb = dc_rgb or {}
dc_level = dc_level or {}

local function dc_paint(e)
  local colour = dc_rgb[e] or { 0, 0, 0 }
  local scale = (dc_level[e] or FULL) / FULL
  led_color(e, 2, math.floor(colour[1] * scale + 0.5), math.floor(colour[2] * scale + 0.5),
    math.floor(colour[3] * scale + 0.5))
  led_value(e, 2, FULL)
end

local cmd, p1, p2 = event[2], event[3], event[4]

if cmd == 176 and p1 >= 32 and p1 <= 39 then
  local e = p1 - 32
  dc_level[e] = math.floor(p2 * FULL / 127 + 0.5)
  led_value(e, 1, dc_level[e])
  if dc_rgb[e] then
    dc_paint(e)
  end
elseif cmd == 176 and p1 >= 60 and p1 <= 83 then
  local n = p1 - 60
  local e = math.floor(n / 3)
  local part = (n % 3) + 1
  dc_rgb[e] = dc_rgb[e] or { 0, 0, 0 }
  dc_rgb[e][part] = math.min(255, p2 * 2)
  dc_paint(e)
end
