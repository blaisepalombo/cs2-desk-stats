# deskpec — CYD firmware

A small desk display: a clock with local weather, a media player with album art and play/pause/next/previous for whatever's playing on your PC, and live Counter-Strike 2 stats when you're in a match. Think of it as a tiny second screen that takes up less space than a monitor. CS2 stats come from the game's official Game State Integration, so they work on any server and never touch game memory. **No soldering needed.**

## What it shows
- **Home:** big clock, date and (optionally) local weather. The PC companion supplies the time zone and weather.
- **Media:** song, artist, album art, progress and controls for the PC's current player (Spotify, browsers, etc.), via the companion.
- **CS2:** kills, deaths, assists, K/D, health, cash, round kills, plus ACE/MVP/streak screens and an end-of-match recap.
- **Settings (in the companion):** theme (Classic / 90s Dashboard), brightness, color tone (neutral/warm/cool), screen sleep, auto-switch to CS2 when a match starts.

## Parts
- ESP32-2432S028R "Cheap Yellow Display" (2.8" touchscreen, about $10–25)
- Micro-USB or USB-C data cable (must carry data, not just power) + any USB charger

## 1. Set up Arduino IDE
1. Install the **esp32** board package (Boards Manager, by Espressif).
2. Install libraries: **TFT_eSPI** (Bodmer), **XPT2046_Touchscreen** (Paul Stoffregen), **WiFiManager** (tzapu), **ArduinoJson** (v7).
3. Back up `Arduino/libraries/TFT_eSPI/User_Setup.h`, then replace it with the `User_Setup.h` from this folder.
4. Board: **ESP32 Dev Module**.
5. If the screen stays black or the board crashes on boot, try an older 2.0.x version of the esp32 board package — TFT_eSPI can be picky with newer versions.

## 2. Flash and connect
1. Upload the sketch. (If upload stalls at "Connecting...", hold the **BOOT** button on the back until it starts.)
2. On first boot the device creates a Wi-Fi network called **deskpec-setup**. Join it from your phone and choose your home Wi-Fi.
3. The screen then shows its address, e.g. `http://deskpec-1a2b.local` (or its IP).

After the first USB upload, firmware updates go over Wi-Fi (see the repo notes).

Tip: give the device a fixed IP in your router settings (DHCP reservation) so the address never changes.

## 3. Tell CS2 where to send data
**Easiest:** run the PC companion app (`companion/`). It finds the display, writes CS2's config for you and fixes it if the display's address ever changes.

**Without the companion:**
1. Open the address shown on the display (e.g. `http://192.168.1.50:3000`) in a browser on your PC.
2. Click **Download config**. It already contains the display's address and its own private key (made on first boot).
3. Put the file in `Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg\` and restart CS2.

If the address on the waiting screen turns amber, the router gave the display a new address: download the config again.

## Using it
- **Hold the screen for 1 second → APPS** to pick Home, Media, CS2 or Settings.
- **Tap the screen** (in CS2) to switch between the full stats view and a big kills/deaths view.
- **Hold the screen for 1 second** to open the menu: apps, switch view, turn the screen off, or close.
- **Screen off?** Tap anywhere to wake it.
- **Auto on/off:** the screen turns itself off after 5 minutes without a match and wakes on its own when a match starts. If you turned it off from the menu, it stays off for the rest of that match and wakes again for your next one. Change the timing in Settings (2/5/10/30 min or never) or in the companion.
- **Taps landing in the wrong spot on the menu?** Adjust the `TOUCH_X_MIN` / `TOUCH_X_MAX` / `TOUCH_Y_MIN` / `TOUCH_Y_MAX` values at the top of the sketch.
- The screen edge and the on-board LED flash **green on a kill** and **red on a death**; a flashbang shows a **flashbang screen**.
- An **ACE** (5 kills in one round) gets its own gold screen; in Deathmatch and Arms Race, every **5-kill streak** gets an amber screen. Tap to skip.
- Bottom row shows health, cash, round and K/D (score and kill streak instead of cash and round in Deathmatch / Arms Race).
- Stats freeze with a **SPECTATING** badge while you watch teammates after dying.

## Network requirements
- The device only joins **2.4 GHz** Wi-Fi with a normal password. It can't sign in to Wi-Fi that uses a login web page (common in student housing and campus networks).
- Your gaming PC and the device must be on the **same network**, and that network must let devices talk to each other. Some apartment and campus networks block this ("client isolation"). Test by opening `http://<device-ip>:3000/status` from the gaming PC's browser — if it loads, CS2 can reach it.

## Troubleshooting
- **White or garbled screen:** you probably have the two-port CYD. In `User_Setup.h`, swap `ILI9341_2_DRIVER` for `ST7789_DRIVER`.
- **Colors inverted (dark looks light):** set `INVERT_DISPLAY = true` in the sketch.
- **Nothing updates in-game:** open `http://<device-ip>:3000/status` in a browser. If `lastPacketMsAgo` is `-1`, CS2 isn't reaching the device — check the `uri`, token and that the PC and device are on the same network.
- **Screen flickers or colors look banded:** the board ran short of memory for its screen buffer. `/status` shows `"buffer"` as `8-bit` or `direct` instead of `16-bit halves`. It still works; it's cosmetic.

## Not included (on purpose)
- **Bomb timer** — CS2 deliberately delays the bomb-plant signal for players, so an accurate countdown isn't possible.
