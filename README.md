<div align="center">

# Steam Controller Just Works

**Use your Steam Controller (2026) in every game, not just Steam ones.**<br>
Game Pass, Epic, GOG, emulators, anything that supports an Xbox controller.<br>
Install it once and forget about it.

### [⬇ Download for Windows](https://github.com/mcmahaaj/steam-controller-just-works/releases/latest/download/SCJustWorks-Setup.exe)

Windows 10 or 11 (64-bit) · Free and open source · [All releases](https://github.com/mcmahaaj/steam-controller-just-works/releases)

<img src="docs/remap.png" width="620" alt="The app window: a picture of the Steam Controller, and a panel below showing the buttons set up for one game">

<sub>Click a button on the picture and pick what it should do, for every game or just one. (Illustration of the app window.)</sub>

</div>

## What you get

- **Works by itself.** The installer sets up everything, including the driver. The app starts with Windows and connects over the USB cable, the wireless puck or Bluetooth.
- **Remap by clicking.** Click any part of the controller picture, or press it on the controller, and choose an Xbox button, key, mouse action or shortcut.
- **Different buttons per game.** Add a game and give it its own buttons. They switch on by themselves whenever that game is in front.
- **Smart trackpads.** They move the mouse and scroll on the desktop, then become the right stick and D-pad in fullscreen games.
- **Gets along with Steam.** Keep Steam open. When a Steam game is in front, the app goes quiet so you don't get double input.
- **Updates itself.** New versions install when you're not playing.
- **The small stuff.** Rumble, battery level, a live button tester, pointer speed, a stick drift fix, and turning the controller off, by hand or after 10, 15 or 30 minutes without use.

## Install

1. [Download **SCJustWorks-Setup.exe**](https://github.com/mcmahaaj/steam-controller-just-works/releases/latest/download/SCJustWorks-Setup.exe) and run it.
2. Click **Install**. Windows asks once to install the controller driver: say **Yes**.
3. Turn on your controller, or plug it in. Done.

**Seeing "Windows protected your PC"?** The app isn't code-signed yet, so Windows doesn't recognize it. Click **More info**, then **Run anyway**.
If you'd rather check first, all the code is here, releases are [built by GitHub](.github/workflows/release.yml), and each download has a `.sha256` file to compare against.

## Common questions

**Does the Steam Controller work with Xbox Game Pass on PC?**
Not by itself outside Steam. This app makes Windows see it as an Xbox 360 controller, which Game Pass games support.

**Do I need Steam installed or running?**
No. If you do have it, you can leave it open.

**What does the tray icon mean?**
Green: working. Grey: waiting for a controller. Red dot: click it and choose **Fix it**. Yellow dot: resting because SteamlessController or OpenSteamController is also running.

**Can I have different buttons for each game?**
Yes. Click **Change buttons**, then **+ Add a game**. Pick the game from the list, or find its `.exe`. Every other game keeps using the **All games** buttons.

**Does it support gyro or the original 2015 Steam Controller?**
Not today.

**It isn't working. What now?**
[Open an issue](https://github.com/mcmahaaj/steam-controller-just-works/issues) and attach the log: right-click the tray icon, then **Open troubleshooting log**. This is a new app that has been tested on very few PCs, so reports really help.

## How it compares

[SteamlessController](https://github.com/ddeverill/SteamlessController) is a good, more established app for the same job. The two aim at different people:

| | Steam Controller Just Works | SteamlessController |
|---|---|---|
| Cable, puck and Bluetooth | Yes | Yes |
| Works with Steam open | Yes | Yes |
| Remapping | Every button, stick and trackpad, by clicking a picture | Back buttons and trackpads |
| Installs its own updates | Yes | Not mentioned |
| Per-game profiles | Yes | Yes |
| Can act as a PlayStation controller | No | **Yes** |
| Code-signed | Not yet | **Yes** |

Choose this one if you want to install something and never think about it. Choose SteamlessController if you need a PlayStation controller or a signed installer today.
<sub>Based on SteamlessController's README on 22 December 2026. Something out of date? Please open an issue.</sub>

## Default buttons

Everything matches an Xbox controller, plus:

| Part | Does |
|---|---|
| Back buttons L4 / R4 / L5 / R5 | A / B / X / Y |
| "..." button | Xbox Guide |
| Right trackpad | Mouse, or right stick in fullscreen games |
| Left trackpad | Scroll, or D-pad in fullscreen games |
| Right / left trackpad click | Left / right mouse click on the desktop |

To change one, left-click the tray icon and click that part of the picture. Changes save instantly, and changed parts get a blue dot.

## How it works
- Reads the controller with SDL3's built-in Steam Controller driver (USB 28DE:1302, BLE 28DE:1303,
  puck 28DE:1304/1305) and turns off "lizard mode" while active.
- Presents a virtual Xbox 360 controller through the ViGEmBus driver; game rumble is passed back.
- Updates: checks this repo's latest GitHub release every 6 hours, downloads `SCJustWorks.exe`
  (and `SDL3.dll`), verifies their `.sha256`, swaps them in and restarts when no controller is in use.
- Settings: `%APPDATA%\SCJustWorks\mapping.ini`, plus one file per game in `profiles\` next to it. Log: `%LOCALAPPDATA%\SCJustWorks\log.txt`.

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
