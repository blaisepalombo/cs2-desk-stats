# Parts per unit

| Part | Qty | Notes |
|---|---|---|
| ESP32-2432S028R "Cheap Yellow Display" | 1 | The display board |
| USB-C power breakout board, **with 5.1k CC resistors** | 1 | Power-only (2-pin VBUS/GND type is fine). Without the CC resistors, USB-C to USB-C chargers won't turn on. About 12 x 10 mm; measure yours |
| JST 1.25 mm 4-pin cable (one plug end) | 1 | Plugs into the display board's **P1** power connector (check the pin labels printed next to it) |
| M2.5 x 6 mm self-tapping screws, pan head | 4 | Board to front panel, from behind |
| 1" steel fender washers | 2 to 4 | Weight, in the two floor pockets |
| Rubber feet, about 10 mm | 4 | Stick into the recesses underneath |
| Gray speaker-grille fabric + spray adhesive | | Wraps both printed parts |
| Printed front panel + back shell | 1 each | `cs2_desk_stats_case.scad`, part = "front" / "back" |

## Power wiring
The case's USB-C port only carries power. Inside, a short wire runs from the breakout board to the display board:

- breakout **VBUS (+5 V)** to P1 **VIN** (or 5V)
- breakout **GND** to P1 **GND**
- leave P1's TX / RX unconnected

Double-check P1's printed labels before plugging in; reversed power can kill the board.

## Firmware updates
With the board in the case, its own USB port can't be reached, so new firmware goes over Wi-Fi:

```
curl -F "firmware=@cs2_desk_stats_cyd.ino.bin" "http://<display-ip>:3000/update?token=<key>"
```

The key is on the display's setup page config (`"token"`), and in the companion's `device.json`.
The board writes the new firmware to a spare slot and restarts into it; a failed update leaves the old one running.
