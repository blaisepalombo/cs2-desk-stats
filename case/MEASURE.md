# Measuring the board for the case

Use digital calipers in **mm**. Hold the board **screen facing you, USB port on the right**.
"Left/bottom edge" always means the edge of the **yellow board**, not the screen glass.
Write each number next to its line and send them back; each one maps to a setting in
`cs2_desk_stats_case.scad`.

## The board
1. **Board length** (left edge to right edge): __86____  (`pcb_w`, expected about 86)
2. **Board height** (bottom edge to top edge): ___50___  (`pcb_h`, expected about 50)
3. **Board thickness** (just the yellow board, at an edge): ___1.5___  (`pcb_t`, about 1.6)

## Mounting holes (the 4 holes in the corners)
4. **Hole diameter:** ____3.0__  (`hole_d`)
5. **From the left edge to the center of a left hole:** ___3.5___  (`hole_inset`)
   Tip: measure to the hole's near side, then add half the hole diameter.
6. **From the bottom edge to the center of a bottom hole:** ____4.0__
   **Remeasured 2026-11-05:** hole 2.8 mm; edge to near side of hole 2.4 on every side; outer edge to outer edge 81.0 (left-right) and 45.0 (top-bottom). Hole centers are 78.2 x 42.2 apart, which puts each center ~3.9 mm in from every edge (2.4 + 1.4 = 3.8 by direct measure). Use 3.9 for all four; the old 3.5 / 4.0 above was wrong. Holes fit M2.5 screws, not M3.
7. Are all four holes the same distance from their edges? yes / no (if no, measure each) yes

## Screen
8. **Glass width** (left to right edge of the glass): __69.0__ (remeasured 2026-11-05, was 69.2)  (`glass_w`, about 69.6)
9. **Glass height:** __50____  (`glass_h`)
10. **Board left edge to glass left edge:** ___8.5___ (2026-11-05: board left edge to glass right edge = 77.5, minus glass 69.0; direct readings were 8.6, earlier 9.0)  (`glass_x`)
    Right side (glass right edge to board right edge): 86 - 77.5 = **8.5** (a direct reading said 8.1)
11. **Board bottom edge to glass bottom edge:** ___0___  (`glass_y`, 0 if the glass reaches the edge)
12. **How far the glass front sticks out above the board front:** ___3.5___  (`glass_t`, about 4.2)
    Tip: lay the board screen-up and use the caliper's depth rod.
13. **Picture area:** turn the display on and measure from the glass left edge to where the
    picture starts: ___2.3___ (`active_x`), and from the glass bottom edge: ___2.4___ (`active_y`)

## Back of the board
14. **Tallest part on the back** (with the board face-down, how high the tallest part sticks up): ____4.3__  (`back_clear`)
    Usually the white connectors or the USB port.
15. **USB-C port:** board bottom edge to the center of the port: ___22.5___  (`usb_y`)
16. **Anything that needs to stay reachable?** Reset / BOOT buttons, SD card slot. Note which edge they're on: __upper side, on the left of board if facing screen____

## Power (the case's USB-C port)
17. ~~Power connector~~ found: **P1** (VIN, TX, RX, GND) is on the right edge below the USB-C port. Nothing to measure.
18. **Prewired USB-C panel socket** (ALMOCN two-screw flange). Hold it with the USB-C opening facing you and the two screw holes left/right:

    - Flange overall width, left to right: **18.8 mm**
    - Flange overall height, top to bottom: **5.2 mm**
    - Flange thickness, front face to back face: **3.0 mm** (rechecked 2026-11-06; first reading was 2.8)
    - Screw-hole center-to-center distance: **14 mm**
    - Screw-hole diameter: **1.5 mm**
    - Rear body width (ignore the flange): **10.5 mm**
    - Rear body height (ignore the flange): **5.2 mm** (rechecked 2026-11-06, same as the flange; the old 9.6 was wrong)
    - Rear body depth, flange back to where the wires begin: **5.3 mm**
    - USB-C metal opening width: **8.6 mm**
    - USB-C metal opening height: **3 mm**

    **Raised plastic collar and metal protrusion:**
    - Raised plastic collar outer width: **10.5 mm**
    - Raised plastic collar outer height: **5.2 mm**
    - Raised plastic collar sticks out from flange front: **1.5 mm**
    - Metal USB-C socket sticks out beyond the plastic collar: **2 mm**
    - Total metal socket protrusion from flange front: **3.5 mm**

    **Important:** The metal USB-C socket extends 2 mm beyond the raised plastic collar, not directly beyond the flange. The total forward projection is 1.5 + 2 = **3.5 mm**.

    The flange will mount from inside the back shell; its screw heads and joint stay hidden inside the case.

    Also take one straight-on photo and one side photo next to the calipers. The
    flange will mount from inside the back shell; its screw heads and joint stay
    hidden inside the case.

## Micro-USB port (measured 2026-11-05)
On the **back**, right edge (screen facing you), toward the bottom. 7.4 mm wide, from 9.0 to 16.4 mm up from the board's bottom edge. 5.5 mm long in total: 4.7 mm over the board plus **0.8 mm sticking out past the right edge** (board + port = 86.8). 3.0 mm tall from the back of the board (remeasured; first reading was 3.2). The USB-C port is flush with the edge (sticks out 0 mm).

## Picture area, remeasured 2026-11-05 (screen on)
From the glass edges: left E 3.0, bottom F 3.5, right I 8.0, top J 3.0; picture 57 x 43 (panel spec 57.6 x 43.2).
Sums come out short (E+G+I = 68 vs 69.2, F+H+J = 49.5 vs 50), and an earlier try gave E 2.0 / F 2.5, so the position is only good to about +/-0.5 mm.
Working values: picture 57.6 x 43.2 at E 3.0 / F 3.5; make the case window about 0.5 mm bigger on every side. A white 1-px frame test screen would pin it down exactly.

## Picture area, measured with the white test frame (2026-11-05, firmware 1.20 `/testframe`)
From the glass edges to the white line on the outermost pixels: left **2.7**, bottom **3.0**; picture 57 x 43 by calipers (panel spec 57.6 x 43.2, 0.18 mm pixels).
**Final values: picture 57.6 x 43.2, starting 2.7 from the glass left edge and 3.0 from the glass bottom edge.** These replace the glow-based estimates above. A ~0.3 mm extra margin around the case window is enough now.
Show the frame again: `curl "http://deskpec-2288.local:3000/testframe?token=<token>"` (tap or `&on=0` to close).
