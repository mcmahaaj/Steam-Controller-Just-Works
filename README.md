# Steam Controller Just Works

Makes the **Steam Controller (2026)** work like an Xbox controller in every Windows game:
Game Pass, Epic, GOG, emulators, anything. No Steam needed, nothing to configure.

## Install
1. Download **SCJustWorks-Setup.exe** from the [latest release](../../releases/latest) and run it.
2. Click **Install**. Windows asks once to install the controller driver: say **Yes**.
3. Turn on your controller (USB cable, wireless puck or Bluetooth). Done.

It starts with Windows and **updates itself** automatically. You never have to open it.

Tray icon: green = working, grey = waiting for a controller, red dot = click it and choose **Fix it**,
yellow dot = resting because Steamless Controller / OpenSteamController is also running.

## Button mapping
Open the window (left-click the tray icon) and click any part of the controller picture,
or click **Change buttons**. Every button, trigger, back button,
the Steam and "..." buttons, both sticks and both trackpads can be set to an Xbox button,
a key, a mouse click, scrolling, media keys or a shortcut (Game Bar, screenshot, Alt+Tab...).
Sticks and trackpads can be an Xbox stick, D-pad, mouse, scroll, WASD or arrow keys.
While the panel is open, press a button on the controller to pick it. Changes save instantly;
parts you changed get a blue dot.

Defaults: back buttons L4/R4/L5/R5 = A/B/X/Y, "..." = Guide, right trackpad = mouse,
right pad click = left click, left pad click = right click, left trackpad = scroll.

## Steam
You don't need to close Steam. When a game launched from Steam (or Steam itself) is in front,
the app goes quiet so Steam Input handles it and you never get double input.

## How it works
- Reads the controller with SDL3's built-in Steam Controller driver (USB 28DE:1302, BLE 28DE:1303,
  puck 28DE:1304/1305) and turns off "lizard mode" while active.
- Presents a virtual Xbox 360 controller through the ViGEmBus driver; game rumble is passed back.
- Updates: checks this repo's latest GitHub release every 6 hours, downloads `SCJustWorks.exe`
  (and `SDL3.dll`), verifies their `.sha256`, swaps them in and restarts when no controller is in use.
- Settings: `%APPDATA%\SCJustWorks\mapping.ini`. Log: `%LOCALAPPDATA%\SCJustWorks\log.txt`.

## Releasing a new version
1. Bump the version in `src/version.h`.
2. Commit and push to `main`.
3. GitHub Actions builds everything and publishes release `vX.Y.Z`. Installed copies update themselves.

## Building locally (Linux)
`sudo apt install gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64 nsis` then `sh build.sh`.

## Code signing and privacy
See [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md). The only network traffic is the update check against this repo's GitHub releases.

## Credits
SDL3 (zlib), ViGEmClient (MIT) and the ViGEmBus driver (BSD-3) by Nefarius. See THIRD_PARTY_NOTICES.txt.
Not affiliated with Valve.
