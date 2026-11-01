# CS2 Desk Stats

A standalone desk gadget that shows live Counter-Strike 2 stats (kills, deaths, assists, K/D, health, round kills) on a small touchscreen. Side project, intended to be sold online later (Etsy/Tindie, shipped, no customer contact).

## How it works
- CS2's official **Game State Integration (GSI)** POSTs JSON to an HTTP address set in a `.cfg` file in the CS2 `cfg` folder.
- The board runs a tiny web server on the home Wi-Fi and receives those POSTs directly. **No PC helper app, no game memory reading** (anti-cheat safe).
- Wi-Fi setup via WiFiManager captive portal (`CS2-Stats-Setup` network).
- Debug endpoint: `GET http://<device-ip>:3000/status` returns live parsed state as JSON.

## Hardware
- **Board:** ESP32-2432S028R "Cheap Yellow Display" (CYD), DIYmalls listing on Amazon. 2.8" 320x240 TFT, resistive touch (XPT2046), on-board RGB LED, no PSRAM.
- Manual says: **install the CH340 USB driver**, and use a **USB-A to USB-C** cable (not C-to-C).
- **Confirmed: single-USB ILI9341 version (TN panel).** `ILI9341_DRIVER` gives better color than `ILI9341_2_DRIVER` (which looked green head-on). Viewing angles are poor: colors look best from slightly right of center. An IPS CYD variant is worth a test buy for the product.
- Pins (verified against Random Nerd Tutorials CYD pinout): TFT MISO 12, MOSI 13, SCLK 14, CS 15, DC 2, BL 21 (HSPI). Touch IRQ 36, MOSI 32, MISO 39, CLK 25, CS 33 (VSPI). RGB LED R4 G16 B17, active low.

## Firmware (`cs2_desk_stats_cyd/`)
- Arduino sketch, board **ESP32 Dev Module**. Libraries: TFT_eSPI, XPT2046_Touchscreen, WiFiManager (tzapu), ArduinoJson v7.
- `User_Setup.h` must replace `Arduino/libraries/TFT_eSPI/User_Setup.h`.
- If TFT_eSPI misbehaves on the esp32 core 3.x, try esp32 core 2.0.x.
- Builds with arduino-cli 1.5.1, esp32 core **2.0.17**, TFT_eSPI 2.5.43, XPT2046_Touchscreen 1.4, WiFiManager 2.0.17, ArduinoJson 7.4.3 (FQBN `esp32:esp32:esp32`). Compiled and uploaded clean on first try (2026-10-31). Board is on **COM5**. Arduino user dir is `C:\Users\blais\OneDrive\Documents\Arduino` (original TFT_eSPI setup backed up as `User_Setup.h.original`).
- Features: full stats view and big kills/deaths view (tap to switch), green/red flash on kill/death (screen + LED), white flashed screen with a tilted M84 flashbang drawing (rotation helpers `Rot`/`rotRect`/`rotEllipse`; `struct Rot` sits near the top so Arduino's auto-prototypes see it), 3K/4K/ACE banner, ignores stats while spectating (compares `provider.steamid` to `player.steamid`).
- Power: auto screen-off after 5 min without a match, auto-wake when a match starts; hold 1 s for a menu (switch view / turn screen off / close); tap to wake. Manual off stays off until tap or the next match.
- Sprite buffer: tries 16-bit full screen, falls back to 8-bit, then direct drawing (no PSRAM).
- **Bomb timer intentionally left out:** CS2 delays the bomb-plant signal for players.
- `AUTH_TOKEN` in the sketch must match `"token"` in `gamestate_integration_deskstats.cfg`; the `.cfg` `"uri"` must be set to the IP the device shows on screen.

## Immediate next steps
1. ~~Install the CH340 driver~~ done (COM5).
2. ~~Compile and upload~~ done; screen works with `ILI9341_DRIVER`.
3. ~~Wi-Fi + .cfg + match test~~ done 2026-10-31: device at `http://192.168.4.37:3000`, stats, kill/death flashes, flashbang screen, big view and menu all confirmed in real matches. Token still the default `change-me-123`.
4. Tune touch calibration constants (`TOUCH_X_MIN` etc.) if menu taps land off.
5. Measure the board with calipers (outline, screen position, mounting holes, back-side component height, USB port position) for the case.

## Working preferences
- Show a preview (2x SVG of the 320x240 screen) of any visual change and get the user's OK before uploading.

## Decisions made so far
- Screen: CYD chosen for price (~$20 Amazon, ~$10–18 AliExpress for bulk). Capacitive CYD and bar-shaped screens considered and deferred.
- UI design: functional first; a proper visual design pass comes after the hardware works.
- **Case design (agreed):** curved back ("option #2"), flat bottom, entire body wrapped in the same gray mesh/speaker-grille fabric, front flush with the screen and a slim bezel, screen tilted back ~15°. Built as two prints: a fabric-wrapped **front piece** that the board screws onto (4 posts, screws from behind) plus the **body**, which clicks/screws together; seam hidden in a groove. Hidden **steel washers** in the base for weight, **rubber feet** underneath (can cover bottom screws), USB cable exits low on the back. First draft ~96 x 60 x 47 mm, sized to fit a 6x6x2" mailer. Case to be modeled in **OpenSCAD** with editable parameters at the top, exported to STL.
- Planned 3D printer: Bambu Lab A1 mini (not bought yet).

## Later / ideas
- Hell Let Loose support (user plays on Epic, server "Wild West Rangers"): only via servers running **CRCON** with public stats. CRCON source has `get_live_scoreboard` / `get_live_game_stats` endpoints in `rconweb/api/scoreboards.py`; need to confirm they're public and that WWR runs CRCON. Reading game memory/network is off the table (Easy Anti-Cheat).
- Other games: Lethal Company (existing LethalWebsocketEvents mod), War Thunder (local 8111 API).
- Feature ideas: match recap, personal records, speaker sounds, low-HP pulse, phone settings page, desk-dashboard mode that switches to CS2 when a match starts.
