# Call of Duty: Black Ops on the PS Vita

A fan-made port of Call of Duty: Black Ops (2010) to the PlayStation Vita: the real engine, compiled for the Vita, with a renderer, sound mixer and network link written for it. It reads the player's own PC files.

> Not affiliated with or endorsed by Activision, Treyarch, Microsoft or any rights holder. **No game files are included.** You need your own copy of the PC version.

## State

| Part | On a real Vita | In the emulator |
|---|---|---|
| Zombies alone: Kino der Toten, "Five", Dead Ops Arcade | runs, 60 pictures a second, about 45 in a full crowd | runs |
| **Multiplayer: 14 maps, bots, online over Photon** | **UNTESTED** | runs |
| **Zombies online (up to 4 players)** | **UNTESTED** | runs with two and three players |
| **Campaign: all missions** | **UNTESTED** | every mission starts and 61 places in them were tried; nobody has played it from start to end |

Untested means what it says: speed, memory and stability there are unknown, and it may crash.

Not in: Theater, emblem editor. Zombies maps from downloadable content are not supported.

## What it needs

- A Vita that runs homebrew, with room for about 4.2 GB, or 9.8 GB with the campaign.
- Your own PC copy from Steam, in English.
- A Windows PC (64-bit, Windows 10 from version 1903, or 11) or a Mac with Apple silicon, to make the data from that copy with the data builder below. The program alone does not run without that data.
- For online play a free app of type PUN from [Photon](https://www.photonengine.com); see [Photon App ID](#photon-app-id).

## Installing

1. From the [latest release](https://github.com/jnavesnow/Black-Ops-PS-Vita/releases/latest) take `blackops-vita.vpk` and the data builder: `blackops-data-builder.exe` for Windows, `blackops-data-builder.dmg` for a Mac.
2. Start the data builder. It opens a page in your browser, finds the game if Steam has it, and asks what to make: Zombies, Multiplayer, the campaign. Then press Start. It takes minutes on a fast computer, longer on a slow one; it can be stopped and goes on from there. The game's folder is only read, and nothing is sent anywhere.
3. Install the vpk with VitaShell and copy the folder `blackops` that was made to `ux0:data/`.

Windows warns about the data builder because it is not signed: "More info", then "Run anyway". On a Mac: right-click, "Open". It is made from this repository by [GitHub's own machines](.github/workflows/data-builder.yml) for Windows.

If it says that files are of another version than the one it was tried with, it may still work, but nobody has tried it.

## Photon App ID

Only online play needs it. The data builder has a field for it; by hand:

1. Take the blank file [card/ux0_data/blackops/appid.txt](card/ux0_data/blackops/appid.txt).
2. Paste your Photon App ID into it, nothing else.
3. Copy it to the Vita as `ux0:data/blackops/appid.txt`.

Everyone who plays together needs the same ID and the same version. Fill in the copy for your card, not the one in this folder, so that your ID does not end up in a commit.

## Building

Needs a Mac with Xcode's command line tools, [VitaSDK](https://vitasdk.org) in `~/vitasdk` and Python 3.

```bash
mkdir -p build && python3 tools/build.py -j 10
```

makes `build/blackops.vpk`. The data builder: `sh builder/build.sh`, then `python3 builder/app.py` (on Windows in MSYS2's CLANG64 window, after `sh builder/ffmpeg.sh`). How everything works, what was measured, and the tests: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Where things are

`vita/` renderer, sound, menus, saving and glue; `engine/` the engine with its changes for the Vita (`#ifdef __vita__`, tagged `mod (vita)`); `bake/` makes the data, `builder/` is the data builder around it; `shaders/`; `net/` the Photon client; `tools/` build and tests.

## Credits and licences

The engine is decompiled from the PC game and is not under an open-source licence. It comes from [BO1-Ascension-ARM64](https://github.com/Zephelinn/BO1-Ascension-ARM64), which builds on [bo1-zombies-decompiled](https://github.com/MisaDev4/bo1-zombies-decompiled); [T5-Jool](https://github.com/Joolace/T5-Jool---Black-Ops-Recomp) (GPL-3.0) was read for comparison. See [engine/NOTICE.md](engine/NOTICE.md) and [engine/THIRD_PARTY_NOTICES.md](engine/THIRD_PARTY_NOTICES.md) for the owners' notice and the libraries' licences.

Call of Duty and Black Ops are trademarks of Activision Publishing, Inc.
