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
7. Are all four holes the same distance from their edges? yes / no (if no, measure each) yes

## Screen
8. **Glass width** (left to right edge of the glass): __69.2____  (`glass_w`, about 69.6)
9. **Glass height:** __50____  (`glass_h`)
10. **Board left edge to glass left edge:** ___9.0___  (`glass_x`)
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
    - Flange thickness, front face to back face: **2.8 mm**
    - Screw-hole center-to-center distance: **14 mm**
    - Screw-hole diameter: **1.5 mm**
    - Rear body width (ignore the flange): **10.5 mm**
    - Rear body height (ignore the flange): **9.6 mm**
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
