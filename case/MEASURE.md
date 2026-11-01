# Measuring the board for the case

Use digital calipers in **mm**. Hold the board **screen facing you, USB port on the right**.
"Left/bottom edge" always means the edge of the **yellow board**, not the screen glass.
Write each number next to its line and send them back; each one maps to a setting in
`cs2_desk_stats_case.scad`.

## The board
1. **Board length** (left edge to right edge): ______  (`pcb_w`, expected about 86)
2. **Board height** (bottom edge to top edge): ______  (`pcb_h`, expected about 50)
3. **Board thickness** (just the yellow board, at an edge): ______  (`pcb_t`, about 1.6)

## Mounting holes (the 4 holes in the corners)
4. **Hole diameter:** ______  (`hole_d`)
5. **From the left edge to the center of a left hole:** ______  (`hole_inset`)
   Tip: measure to the hole's near side, then add half the hole diameter.
6. **From the bottom edge to the center of a bottom hole:** ______
7. Are all four holes the same distance from their edges? yes / no (if no, measure each)

## Screen
8. **Glass width** (left to right edge of the glass): ______  (`glass_w`, about 69.6)
9. **Glass height:** ______  (`glass_h`)
10. **Board left edge to glass left edge:** ______  (`glass_x`)
11. **Board bottom edge to glass bottom edge:** ______  (`glass_y`, 0 if the glass reaches the edge)
12. **How far the glass front sticks out above the board front:** ______  (`glass_t`, about 4.2)
    Tip: lay the board screen-up and use the caliper's depth rod.
13. **Picture area:** turn the display on and measure from the glass left edge to where the
    picture starts: ______ (`active_x`), and from the glass bottom edge: ______ (`active_y`)

## Back of the board
14. **Tallest part on the back** (with the board face-down, how high the tallest part sticks up): ______  (`back_clear`)
    Usually the white connectors or the USB port.
15. **USB-C port:** board bottom edge to the center of the port: ______  (`usb_y`)
16. **Anything that needs to stay reachable?** Reset / BOOT buttons, SD card slot. Note which edge they're on: ______

## Power (the case's USB-C port)
17. **Power connector:** which edge is the small white 4-pin connector labeled **P1** on, and how far is it from the board's bottom edge? ______
    Also write down the labels printed next to its pins (e.g. VIN, TX, RX, GND): ______
18. **USB-C breakout board** (once you have one): width ______ (`usbc_pcb_w`), length ______ (`usbc_pcb_l`),
    thickness ______ (`usbc_pcb_t`), and how tall the USB-C socket stands above the board ______ (`usbc_sock_h`)
