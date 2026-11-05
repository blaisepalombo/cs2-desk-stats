# deskpec case v3 prototype print pack

This is the first physical-fit prototype of the approved smooth, fully printed
deskpec enclosure. It is designed for the measured two-USB
ESP32-2432S028R/CYD board and the measured ALMOCN prewired USB-C panel socket.

For a school or managed print service, upload
`deskpec_v3_complete_print_plate.stl`. It contains all five pieces already
oriented and arranged inside a roughly 130 x 112 mm footprint. Ask for **PETG,
no supports**; the operator can use their standard profile for everything else.

The final enclosure is screwless. The PCB uses two tapered locating pins and
two split snap posts, the power socket uses a removable slide-in retainer, and
the front clicks into the rear shell along the side seam.

## Print these first

1. `pcb_snap_coupon.stl`
   - Check the tapered pin and split snap post in two of the board's 3 mm holes.
   - The locating pin should enter freely without rocking excessively.
   - The split post should click with gentle finger pressure and release without
     whitening, cracking or visibly bending the PCB.
2. `usb_socket_coupon.stl` and `deskpec_usb_retainer_v3.stl`
   - Insert the USB-C socket from the outside-facing side of the coupon.
   - The flange must sit flat, and the collar should enter without force.
   - Slide the retainer into the rear tracks. It should capture the socket body
     without crushing it and remain removable with its pull tab.

Do not force either real component. If a coupon is too tight or loose, change
the relevant clearance in `case/cs2_desk_stats_case.scad` and re-export before
printing the full enclosure.

## Full enclosure

- `deskpec_front_v3.stl` — already oriented with its visible face on the bed.
- `deskpec_back_v3.stl` — print on its flat bottom.
- `deskpec_usb_retainer_v3.stl` — already oriented flat.

Approximate finished envelope: **95.8 mm wide × 47.1 mm deep × 58.6 mm tall**.
The display leans back 15 degrees.

## Starting slicer settings

- Material: PETG
- Layer height: 0.20 mm
- Nozzle: 0.4 mm
- Walls: 3
- Top/bottom layers: 4
- Infill: 15% gyroid
- Supports: off
- Brim: off unless the printer has first-layer adhesion trouble
- Elephant-foot compensation: use the printer's normal PETG profile

Use the same filament and slicer profile for the coupons and full enclosure.
Snap behavior changes with material, temperature and first-layer calibration.

## Assembly order

1. Place the display glass into the front pocket without pressing on the LCD.
2. Align the two PCB locating holes, then gently click the other two holes over
   the split posts.
3. Insert the USB-C socket through the rear shell from inside until its hidden
   flange seats flat against the internal ledge.
4. Slide the retainer down behind the socket body and route the wires through
   its center opening.
5. Verify polarity, then connect the socket wires to P1 VIN and GND.
6. Engage the front lip with the rear shell and press along the long side edges
   until both sides click. Do not press directly on the display glass.

The ALMOCN socket used for this prototype has no USB-C CC resistors. Power this
specific build with a USB-A-to-USB-C cable. Use a CC-resistor-equipped socket or
breakout for units intended for sale.

