# Parts per unit

| Part | Qty | Notes |
|---|---|---|
| ESP32-2432S028R "Cheap Yellow Display" | 1 | The display board |
| USB-C power socket **with red/black wires already attached** ("USB-C female 2-pin power connector with leads"), **with 5.1k CC resistors** / "works with C-to-C" | 1 | Easiest: only the two P1 joints to solder. Without the CC resistors, USB-C to USB-C chargers won't turn on. The case's holder gets fitted to the exact socket you buy (measure it) |
| *or:* bare USB-C power breakout board + 26-28 AWG red/black wire, ~8 cm each | 1 | Same thing, but 4 solder joints (2 on the breakout, 2 on P1) |
| Soldering iron + rosin-core solder, multimeter | tools | Harbor Freight basics are fine; the multimeter confirms VIN/GND before powering up |
| M2.3 x 5 mm self-tapping screws, pan head (Taiss 888pcs kit, B0GY2HSQDP) | 4 | Board to front plate posts (1.9 mm pilot holes), from behind |
| M1.7 x 8 mm self-tapping screws, pan head (same kit) | 2 | USB-C socket flange to the pillar wall, from outside (1.9 mm wall holes) |
| 1" steel fender washers | 2 to 4 | Weight, in the two floor pockets |
| Rubber feet, about 10 mm | 4 | Stick into the recesses underneath |
| Gray speaker-grille fabric + spray adhesive | | Wraps both printed parts |
| Printed front panel + back shell | 1 each | `cs2_desk_stats_case.scad`, part = "front" / "back" |

## Power wiring
The case's USB-C port only carries power. **P1** on the display board is the white 4-pin
connector on the right edge, just below the board's own USB-C port. Its pins are labeled
**VIN, TX, RX, GND** on the board. A plug would stick out past the board edge, where the slim
case has no room, so solder the wires straight onto P1's metal pins on the inner side of the
connector (toward the middle of the board):

- breakout **VBUS (+5 V)** -> P1 **VIN** (red)
- breakout **GND** -> P1 **GND** (black)
- leave TX and RX alone

Route the wires toward the middle of the board and down to the breakout at the back. Check the
pin labels again before powering up: reversed power can kill the board.

## Firmware updates
With the board in the case, its own USB port can't be reached, so new firmware goes over Wi-Fi:

```
curl -F "firmware=@cs2_desk_stats_cyd.ino.bin" "http://<display-ip>:3000/update?token=<key>"
```

The key is on the display's setup page config (`"token"`), and in the companion's `device.json`.
The board writes the new firmware to a spare slot and restarts into it; a failed update leaves the old one running.
