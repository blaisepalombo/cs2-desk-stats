# Front panel test print

File: `stl/deskpec_front_panel.stl` (97 x 63 x 14 mm, already lying front-face-down)

## Slicer settings
- **Material:** PLA (any color; it gets wrapped in fabric later)
- **Orientation:** as exported, front face flat on the bed. Don't rotate it.
- **Supports:** off. Nothing needs them (the screen window's edge is a 45° slope).
- **Layer height:** 0.2 mm (0.16 mm if you want a cleaner window edge)
- **Walls:** 3
- **Infill:** 15-20%
- **Brim:** not needed
- **Elephant's foot compensation:** about 0.15 mm if your slicer has it (keeps the
  first layer from bulging into the screen window)

## What to check when it's printed
1. **Glass:** the display's glass drops into the pocket from behind and sits fully down,
   without forcing. A slight wiggle is fine.
2. **Board:** the board sits flat against the back of the panel, with no rocking.
3. **Screw holes:** they line up with the board's 4 holes. Use **M2.5 x 5 mm** self-tapping
   screws (6 mm is too long and could reach the front). Snug, not tight.
4. **Window:** turn the display on. The whole picture shows, with no dark glass edge
   peeking out and no part of the image cut off. Check all four sides.
5. **Right edge:** the USB ports and the P1 connector aren't pressed against the inside wall.
6. **Front:** flat and smooth (it'll be under fabric, but bumps would show through).

Write down anything that's off and by roughly how much (e.g. "glass is 0.5 mm too tight on
the long side", "window shows 1 mm of dark edge at the top"). Each one maps to a setting in
`cs2_desk_stats_case.scad` and is a quick fix.

## Not tested by this print
The snap fit, back shell, USB-C socket and fabric wrap. Those come with the full case.

## Test-print results (2026-11-02)

- Glass and board fit well enough to test, but the board has not yet been screwed down.
- With the display powered, the visible picture appears high and right. About 1.6 mm of
  dark glass is visible along the left and bottom edges. Recheck all four edges after the
  board is located by screws before changing the window position.
- Viewed from behind the board, the two pilot holes on the USB-port side line up well.
  The two pilots on the opposite side are about 0.8-1.0 mm too far left and should move
  approximately 0.9 mm to the right. This means the model needs separate left/right hole
  positions instead of one symmetric horizontal inset.
