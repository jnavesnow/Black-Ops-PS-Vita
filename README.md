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
- Your own PC copy from Steam.
- A Mac to prepare the data. The pictures, models, sounds and films are baked from your copy with the scripts here. There is no one-click data builder yet, and the program alone does not run without that data.
- For online play a free app of type PUN from [Photon](https://www.photonengine.com); see [Photon App ID](#photon-app-id).

## Photon App ID

Only online play needs it.

1. Take the blank file [card/ux0_data/blackops/appid.txt](card/ux0_data/blackops/appid.txt).
2. Paste your Photon App ID into it, nothing else.
3. Copy it to the Vita as `ux0:data/blackops/appid.txt`.

Everyone who plays together needs the same ID and the same version. Fill in the copy for your card, not the one in this folder, so that your ID does not end up in a commit.

## Building

Needs a Mac with Xcode's command line tools, [VitaSDK](https://vitasdk.org) in `~/vitasdk` and Python 3.

```bash
mkdir -p build && python3 tools/build.py -j 10
```

makes `build/blackops.vpk`. The data scripts expect the game in `~/Documents/Call of Duty - Black Ops` and only read it. How everything works, what was measured, and the tests: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Where things are

`vita/` renderer, sound, menus, saving and glue; `engine/` the engine with its changes for the Vita (`#ifdef __vita__`, tagged `mod (vita)`); `bake/` makes the data; `shaders/`; `net/` the Photon client; `tools/` build and tests.

## Credits and licences

The engine is decompiled from the PC game and is not under an open-source licence. It comes from [BO1-Ascension-ARM64](https://github.com/Zephelinn/BO1-Ascension-ARM64), which builds on [bo1-zombies-decompiled](https://github.com/MisaDev4/bo1-zombies-decompiled); [T5-Jool](https://github.com/Joolace/T5-Jool---Black-Ops-Recomp) (GPL-3.0) was read for comparison. See [engine/NOTICE.md](engine/NOTICE.md) and [engine/THIRD_PARTY_NOTICES.md](engine/THIRD_PARTY_NOTICES.md) for the owners' notice and the libraries' licences.

Call of Duty and Black Ops are trademarks of Activision Publishing, Inc.
