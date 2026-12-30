# Black Ops on the Vita (feasibility, 2026-12-26)

The game's files are the player's own and never published. `../blackops-ref/{base,ascension,jool}` = the three GitHub projects this began from (see README), unmodified; only needed for comparing. The game: `~/Documents/Call of Duty - Black Ops` (read only).

- `engine/`: working copy of `ascension` (32-bit clean: its web build keeps every structure at its PC size, so `.ff` zones fit the Vita as they are). Changes so far: `src/web/compat/{bo1_web_prelude,mmintrin,xmmintrin,emmintrin}.h`, `src/glass/glass_allocator.h`.
- `tools/census.py [-c] [-j N] [filter]`: compiles for the Vita with Apple clang + VitaSDK headers (`-c` writes `build/obj`). All 1211 engine files compile; the 28 others are `src/web` / `src/native` platform files to be replaced. 227 names missing at link: Win32, `Sys_*`, D3D9, sound, controller.
- `tools/zone/account.cpp` -> `build/account zone.ff out.kbz`: bytes per kind of asset, map and model counts (`IMAGES=file` lists the pictures). Copy of jool's `ffconv` with counting added; every zone tried parses to the last byte.
- `tools/textures.py zone ...`: picture sizes with a limit on the longer side.

Kino der Toten (zombie_theater + patch + common_zombie + common + code_post_gfx + patch), MB:
zones 220 unpacked: models 52, animation 48, map picture 29, PC shaders 28 (not needed), sound 28, collision 5, textures in the zone 8.
Pictures 477 on the PC; longer side <= 256: 114, <= 128: 42. Colour + 2D only at 256: 48.
Engine: code 7.4, fixed tables 143 (cls 29, Actor_LogFall history 18, g_actors 10, skeleton memory 12, savegame buffers ~10, demo/multiplayer buffers).
Map: 338,378 triangles, 9,141 surfaces, 3,326 placed models. Zombies 3.3-5.7k triangles near, 200-500 far. First-person guns 12-18k triangles in ~41 parts.
Vita: 365 main (extended mode) + 112 video.

## The engine on the Vita, without a picture (2026-12-26)

Runs Kino der Toten in the emulator inside a real Vita's main memory: scripts, zombies, path finding, animation, collision, physics; the video memory is untouched.

- `vita/`: `main.cpp` (memory sizes, clocks, command line from `ux0:data/blackops/args.txt` or the menu), `screen.cpp` (menu, figures, map from above), `test.cpp` (figures out of the engine, sticks into the test player), `tls.cpp` (own `thread_local`: libgcc's shares variables between threads when pthread-embedded draws the same key twice), `stubs.cpp`, `nogfx.cpp` (no Direct3D), `platform.h`.
- `tools/build.py -k -j 10` (all: 3-4 minutes; after a small change seconds) -> `build/blackops.vpk`. `-fsigned-char` is needed: the PC's `char` is signed, the ARM's is not.
- `tools/kino.sh [seconds] [arguments]` runs it in an emulator with data of its own (`build/emu`; `MAP=zombie_pentagon` for another map), `tools/where.py` names the addresses of a "VITA stack" line. The emulator refuses memory a Vita would not have.
- `tools/files.sh <folder>`: the 18 zones and the small packs the test needs (172 MB) from the install, packed again. `tools/export.sh`: the package for a real Vita in `export/`.
- `FAKE=1 tools/emu.sh "" 60`: starts from the menu like on a Vita (entry 1), uses the sticks, leaves pictures of the screen (`tools/raw2png.py`).
- `tools/build.py --align` -> `build/align/blackops.vpk`: names every word read from an odd address (`VITA align` lines). The emulator allows those, a Vita only for single words.
- `tools/zonecuts.py` -> `engine/src/database/vita_zone_cuts.h`: bytes of PC shaders and sound in each zone. The loader reads past them (`DB_VitaSkip`) and never reserves room for them.

Trimmed for memory, all under `__vita__`: PC mod headroom (1024 actors -> retail's 32, skeleton memory, map kit), server browser rows, savegame buffers (saving is skipped), kill-cam ring (not recorded in Zombies), 4 player slots in Zombies instead of 32, debug memory 23 -> 4 MB, PC renderer buffers. Fixed tables 143 -> 46 MB.

What a real Vita needs and the emulator does not show:
- Odd addresses: script code and the memory manager use them. `-arm-load-store-opt=false` keeps word loads single, `unhint` in `tools/build.py` takes the alignment promises out of NEON loads, vectors in script code are padded to a multiple of four (`EmitGetVector`, `Scr_ReadVector`, and the stepper near line 433 of `cscr_vm.cpp`; the pad must not be zero, the byte before a vector marks a constant one).
- The card's root is never listed (`web_path.cpp`).

Budget, measured with Kino running: main memory 365 MB = program 55, heap 240 (level memory 186, of which Kino uses 173 and Five 178, and 31 besides), thread stacks, **58 MB free**. Video memory 112 MB, free but for 4 MB of the test's screen. Pictures (48 MB for colour at 256, see above) and map geometry must fit into those two.

**Real Vita, test 1 (2026-12-26, Kino rounds 1-2, 94 s, no crash):** 14.0-14.4 ms a step with 8 zombies, 7 with none; four steps of 35-91 ms, nearly all script; loading 31 s (common_zombie 9.5, zombie_theater 10.9). Memory as in the emulator. That is **about 5.4 times the emulator's step and 11 times its loading**. The old profiler itself cost an estimated 2-3 ms of the 14 (a look at the clock is 677 ns there, 85 in the emulator). 24 zombies and Five are not measured on a Vita yet: test 2.

**Real Vita, test 2 (2026-12-26, Kino from round 20, 171 s, no crash, `build/logs-test2`):** 8.6 ms a step with 8 zombies (test 1: 14), 21.8 with 22-24 (19-24 by window), worst step after the start 40 ms, none over the 50 allowed. Of the 21.8: trace 4.7, script 4.2, physics 3.3, anim 3.1, actor 2.8, ents 1.3. Loading about 22 s (common_zombie 5.8, zombie_theater 6.6). Memory as in the emulator to the KB: main 61,440, video 109,568 free before the picture. Again **5.4 times the emulator's step**. Five has not been run on a Vita.

Emulator on the Mac, test 1 -> test 2, 24 zombies, both at the same time: Kino 7.6 -> 4.8 ms, Five 10.3 -> 5.5; loading 3.1 -> 1.7 s.

What test 2 changed:
- Asserts compile to nothing on the Vita, checks for the script debugger too (`VITA_FAST`, not in `--align`); critical sections go to the kernel only when two threads meet (`win_sync.cpp`); thread variables through one register read (`tls.cpp`); a thread that looks once a millisecond replaces the profiler's clock reads (`test.cpp`), and slow steps name the script functions.
- The build uses a profile: `tools/build.py --count`, then `tools/count.sh keep` (both maps, a minute) -> `tools/kino.profdata` (not in the repository: it holds the paths of the machine that made it; without it the build works, the program is somewhat slower). Repeat after larger changes, changed functions lose theirs. `tools/hot.py` lists the busiest functions.
- Five: `CM_SortNode` walked its models 58,000 times a step for nothing; 190 parts of standing lifts were relinked every step (`Vita_StillLinked`; `--align` relinks them anyway and compares: 0 of 240,000 differed).
- Zones are packed again with LZ4 (`tools/pack.c`, `Vita_Unpack` in `db_auth.cpp`), 151 -> 172 MB on the card. Original zones still load.
- `log.cpp`: this C library has no locks on its files. Two threads printing overran the log's buffer and killed about one start in fifty (test 1 has that too). Printing now goes through a locked ring that the screen's thread writes to the card. `args.txt` with `logtest` is the stress test, `tools/logtest.py` checks it; `tools/starts.sh` starts again and again.
- The runs with 24 zombies mix two ways of listing who is near (`bo1_mod_svab`), step by step; `tools/ab.py <log>` compares. The Vita says no as well: +0.63 +-0.11 ms a step with 24 zombies, nearly all in the traces (28 windows). They stay off; the menu no longer compares (after test 3, whose two round-20 entries still do).
- The emulator loads the program 0x1000 above the ELF's addresses: take that off a `pc` in its fault lines.

This install mixes versions: `patch.ff` is of November 2010, the zombie maps' patches of October 2011. Five runs only without its patch. Dead Ops Arcade needed `getdvarvector` in the server's scripts (added in `g_scr_main_mp.cpp`) and runs with `zombietron_patch.ff` since test 11. Not looked into: whether Steam's file check would bring the newer `patch.ff`.

## The picture (test 3, 2026-12-26)

Kino der Toten drawn by an own renderer (gxm) beside the engine. The engine still runs as a server without a client; the picture copies the server's state after every step.

- **Bake (Mac)**: `bake/bake.cpp` -> `build/bake zombie_theater build/zombie_theater.pak` (83 MB) and one small pack per first-person gun or pair of hands (`build/guns/*.gun`, 64, 39 MB). Built with `clang++ -std=c++17 -O2 -w -o build/bake bake/bake.cpp build/wavelet.o -lz` (`bake/wavelet.sh` makes the second). `bake/lists/` says which models the running game can show; `tools/models.sh` adds what a run names. `CAPG` limits the guns' textures (512).
- **Shaders**: `shaders/*.cg` with `shaders/list.txt`; `shaders/make.sh 110` compiles them with the owner's own `libshacccg.suprx` in a private emulator folder, `shaders/embed.py` puts the results into the program. The compiler never goes into a package.
- **Light**: the PC works in squares: colour^2 x light x exposure / 8, fog, square root. The light pictures hold the square root / 1.45. A second light picture holds the lights that change (`GpLight`, by number or by the event of the client scripts). Moving models get the light grid's six sides and one direction.
- **`vita/`**: `gfx.cpp` (rooms and portals, map, text, settings that need other shaders: `relink`), `gfxmove.h` (moving models, gun cache of 6 x 1.75 MB), `gfxglow.h` (the glow), `scene.cpp` (copy of the state, bones only of what was in sight), `gun.cpp` (first-person hands and gun: the client's own code on an own `cg_s`), `client.cpp` (what the client scripts of Kino put into the map: lamps, box lights, clock, guns floating out of the box), `show.cpp` (picture thread on core 0, between the last two steps, pad, settings).
- **Memory** with everything open: heap 227 of 240 MB, 31 MB main and 15 MB video free.
- **Emulator**: 60 pictures/s with the screen's limit, 105-120 without; 24 zombies close by: cpu 1.4 + 0.4 ms, the engine's thread 1.0 ms a step for the copy. The real Vita is about 5 times slower for such work.
- **Checks**: `tools/play.sh seconds interval "arguments"` (`FROM=60` starts the pictures later; `DIR=emu2` a second emulator), `tools/look.sh columns width pictures...` -> `build/sheet.png`, `test/gfx.sh "x y z yaw pitch;..."` still pictures without the engine. Arguments of the Vita part: `vita_watch 1` (the test player plays), `vita_tobox 1` (stands at the open box), `vita_where 1` (positions each second, else every ten), `vita_nopicture`. `ux0:data/blackops/fakepad.txt`: from to lx ly rx ry buttons(hex), a line each, 128 at most. `FAKE=n tools/emu.sh ""` picks menu entry n, counted from 0.
- When a game is over (`ExitLevel`), or with "End the game", the program starts itself anew (`vita_restart`): loading a second level in the same run ends in an endless recursion of the animation trees (not looked into).

- Steps of 50-370 ms in the emulator late in a run: two emulators with different maps had them at the same moments, so that is the Mac being busy. The real Vita had none.
- `build/test3.elf` to `build/test7.elf` belong to the exported tests (for `addr2line`).

**Real Vita, test 3 (2026-12-26, `build/logs-test3`: Kino round 20 for 227 s, Kino 45 s, Five round 20 for 166 s; no crash):** 60 pictures a second in the lobby up to 22 zombies, 45 with 24 of them pressed round the player (245,000 triangles). Graphics chip: 12.2 ms + 0.49 for each 10,000 triangles of zombies (about 11 clocks a triangle: the points' program is the limit). Processor for a picture 5-8 ms + 0.5-3.8 for the bones, on its own core. The engine's step 21.6 ms with 24 zombies + 6.6 for the picture's copy, worst 38. Memory as in the emulator (31.7 MB main, 15.4 MB video free). The map's pack is read in 4.7 s. Five: 35.8 ms a step (worst 53, once 131), traces 15 and movers 6 of it.

What test 4 changes because of it (not measured on a Vita yet):
- Zombies' points: the fog once for a figure (`air`, `airAt`), 1548 -> 1220 bytes of program; most difference in the shown brightness 0.5 %, with the dogs' fog 3 %.
- The baker orders each piece's triangles for the chip's store of finished points (`inOrder`): walls 1.88 -> 1.48 points a triangle, zombies 1.25 -> 1.07. The same triangles (compared).
- `crowd()` in `gfxmove.h`, setting "A whole crowd close by". Coarser heads and hands close by look bad (tried), so by default only bodies farther off than 130 units and behind the first four, over 185,000 triangles.
- Five: `Vita_Carries` in `g_mover.cpp` skips the search of 190 standing lift parts for riders; `vita_checkmovers 1` searches all the same and counts (109,000 looks, none missed). `intersect_extents_aabb` first tests three axes at once (30 million random lines, same answers).
- Test 3's entry with 60000 points gave none (`bo1_testclient_score` pays only during the test player's shopping list): `vita_points n`. `VITA where` lines now also tell points and ammunition.
- No hit in test 3's logs (points stayed 500): shooting works in the emulator with test 3's and test 4's build (10 points a hit into a crowd at round 20), so either nobody fired or nothing was hit; test 4's log will tell.
- The hands differ from start to start (the game draws one of the four characters); the dark gloves look the same in both builds.

## The on-screen display (test 5, 2026-12-26)

The original's own client code works it out (menus `ui/hud.txt` and `hud_zombie.txt`, the scripts' elements, hints, crosshair, scoreboard), once per engine step.
- `vita/hud.cpp`: the client's state (copied from the server's), `CG_Draw2DInternal`'s order, the drawing commands (`R_GetCommandBuffer` -> `vita_hud_command`), and the original `RB_*Cmd` functions that turn them into quads (`HudList` in each `Scene`). `gfxFlatDraw` draws them, between the last two steps.
- What a server never starts and the display needs: `Expression_Init`, `CG_RegisterDvars`, `CG_AntiBurnInHUD_RegisterDvars`, `rgp.defaultMaterial`, `gpad_enabled` 1 (the controller's d-pad instead of key names), the last two commands (`cmds`, for the ammo's fading), `tanHalfFov` (crosshair). `hudmedia.inc`: the pictures' names as in jool, ascension's are shifted.
- The scripts' font sizes go through the same rounding as on the original's way through the net (6 bits: 8 becomes 1.6).
- `build/bake 2d zombie_theater build/zombie_theater.2d`: 265 materials, 256 pictures, 5 MB; needs `build/kbz`.
- Cost in the emulator: 0.3 ms a step, 15-65 quads; 5 MB of video memory (10.2 MB free now).
- `vita_button` names the Vita's buttons in the hints; keep it in step with `vita_pad_command`. D-pad left/right are the original's slots 3 and 4 (launcher on the gun, claymores).
- Not in yet: grenade marks, other players' names, the burnt and electrified screens, `CG_DrawGenericOverlay`.
- Checks: `tools/try.sh "<arguments>" pictures seconds` (short look, `build/$DIR-sheet.png`); `ux0:data/blackops/fakeplace.txt`, lines "second x y z": the player stands in front of what is there; the game's clock is about 9 s ahead of `FROM`. `+set bo1_exprdebug n` lists all menus at step n. `+set bo1_testclient_hurtstep "17000 30 700 3"` hurts the test player (only while it plays itself).

## Sound (test 6, 2026-12-26)

The sound engine is the game's own; `vita/sound.cpp` is its driver, `vita/mixer.cpp` the mixer, `vita/cgame.cpp` the client side that asks for the sounds (events, the zombies' steps and voices, `clientscripts/*.csc`). `bake/sound.cpp` makes the packs (MS-ADPCM); the heads of these files say how. Main menu's pack: `NAMES=build/snd/names-frontend.txt build/sounds build/frontend.snd "<game>/main" build/snd/iwd.txt build/snd/frontend.snd build/snd/en_frontend.snd build/snd/code_post_gfx.snd build/snd/code_post_gfx_mp.snd`.

## Main menu and films (test 7, 2026-12-26)

- The main menu is the level `frontend` with its own scripts. `vita/menu.cpp` lets the original's menu code (`ui_shared.cpp`, `ui_main.cpp`) draw into the "ui3d" picture (`gfxwin.h`) that the television shows, and carries the messages between menus and scripts. `Menus_AddToStack` / `Menus_RemoveFromStack` tell the scripts "mlvl open/close <menu>" as the original does (SP 0x0082F910 / 0x0082F880); without them the view does not turn (limits: yaw 5 to -130, pitch -19 to 60).
- Choosing a map writes `next.txt` and the program starts itself anew with it. No arguments: Treyarch's film, main menu, the map's film, game. L held at the start: the old list of tests.
- `bake/video.sh`: the films as H.264 (`build/video`), `vita/video.cpp` plays them through SceAvPlayer. A loading film stays until the level is ready and the player stands in it (`there` in `scene.cpp`: the first steps show a spectator).
- The security camera's picture is drawn only while its screen is in sight (`s_camSeen`).
- Memory (emulator): main menu heap 226 of 240 MB, 36 MB main and 42 MB video free; Kino's film while Kino loads 31.7 MB main and 3 MB video free; Kino 19.5 MB main and 9.2 MB video free.
- Checks: `tools/menu.sh [pictures] [interval] "arguments"`; `BARE=1` as on a real Vita; `VPK=` a path from here. `fakepad.txt` counts the level's seconds, before the level the program's seconds less 1000; presses of 0.4 s (from 0.5 s on the menu repeats them).

## Reflections on the gun (test 7, 2026-12-26)

As on the PC (technique 10 of the guns' techsets), START > "Reflections on the gun", on by default (the owner's wish).
- The PC: cube(R, 8 x roughness)^2 x 8 x (metal^2 + f (1 - metal^2)) x strength x envMapParms.x x light^2 x 31.875, f = (1 - facing)^3 / (3.5 roughness + 1), light = the mean of the light grid's directions. Metal and roughness: `specularMap`; strength: `occMap` rgb (`_wpn_`); materials of the kind sc0x0 have "how little of a metal", shade and roughness in one picture: metal is their own colour there, 0.2 elsewhere.
- Here: `bake/env.cpp` -> `build/<map>.env` (`build/env zombie_theater build/zombie_theater.env`): the map's own cube (Kino has one), 64 x 64 and smaller, 132 KB. `makeShine` in `bake.cpp`: metal x root of strength and roughness in one picture for each material (256, on two big guns 128), at most 1.75 MB a gun as before. The vertex program works out the direction and how strong; the pixel reads two pictures more. `build/bake guns zombie_theater` bakes the guns alone (2 s).
- Not as on the PC: the normal map is left out of the reflection, f is worked out for each point with the material's mean roughness, light^2 is the mean of the six sides' squares; the direct highlight of a lamp (technique 15) is missing. Hands and skin do not reflect; sleeves do where their material says so.
- The guns' colour is now also darkened by `occMap`'s alpha, and metal of the kind sc0x0 loses its colour to the reflection, both as on the PC, with the setting on or off.
- Checked with a cube of six plain colours (sides) and of seven (sizes). Cost in the emulator, `vita_blink 1` (on and off every two seconds, from the same place): lost in the noise, 13.8 ms with and 14.5 without. **On a real Vita not measured yet.**
- `--align` needs a smaller heap (`HEAP_MB` 233): its program is 23 MB larger.

## The settings crash (test 8, 2026-12-27)

- Settings > Graphics looked up PC settings that do not exist here (null pointers in `ui_shared.cpp`); a second crash sat behind "Default system settings" (`vid_restart`). Missing settings are now left out, and Graphics opens the port's own list. The volumes are kept in `volume.txt`.
- Check: `tools/monkey.sh <n> [seconds]` presses buttons by chance in all menus (`vita_monkey n`). 244 to 568 presses a run, without a crash, also in the strict build.

## The invisible guns (test 8b, 2026-12-27)
Test 8 on the real Vita: Kino runs and looks right, but no gun and no hands, with the setting on. No log yet, so the cause is **likely, not proven**: the loading film (since test 7) plays while the level is read, and its player takes video memory as it likes. In the emulator the pack is read in 0.3 s, so the guns' block (10.5 MB) always came first; on a real card that takes seconds, and the player there keeps more pictures than Vita3K's.
- Shown with `tools/hog.sh 11` (film plus 11 MB, a slow card): the old code says "VITA no guns in the picture: no video memory" and shows no gun, the new one does.
- Now `gfxGuns` runs before the film; `g_videoKeep` (video.h) holds what the level's files still need, and `takeFrame` in `video.cpp` leaves that alone and goes on in main memory that lies in one piece ("joined", 26 MB). Under 20 MB for the film: no film.
- A gun that fails says why in the log and on the screen (`gfxGunTrouble`); if the reflections' programs fail, guns are drawn without them (`vita_dull 1` checks that).

## The grenade crash (test 8c, 2026-12-27)
A grenade's explosion stopped the game (seen in the emulator, test 8b too): `CG_EntityEvent` reads `r_watersim_enabled`, a setting only the PC's renderer makes.
- `vita/dvars.cpp` gives 19 such settings a stand-in that says "off"; `tools/nodvars.py` lists reads of others that nobody checks (the 7 left are screen code that never runs here).
- `tools/arms.sh` fires 14 weapons that explode or have effects of their own, two emulators at once, and looks for faults (`vita_weapon a,b,c`: the next one every five seconds). Clean for 8c and for the program with effects.
- 8c = the source of 8b (`build/before14`) plus this fix, built in `build/t8c`.

## Effects (test 9, 2026-12-27)

The engine's own effects system (`EffectsCore`) runs on core 2 beside engine and picture; `vita/fx.cpp` sets out its triangles, `vita/gfxfx.h` draws them. Nothing invented: `build/bake fx zombie_theater build/zombie_theater.fx` takes the 257 materials, pictures and models from the game's files (6.4 MB of video memory).
- What starts them: the engine's events (shots, hits, blood, casings, explosions) and the map's own client scripts (`playfx` and so on in `cgame.cpp`). Names of built-in effects come from the owner's `BlackOpsZm.exe`.
- The picture never waits for them: it takes what is finished, waits 1 ms at most, otherwise shows the last ones ("times it was not ready" in the log).
- `roofs()`: weather and drips that the PC hides indoors go by the world's own `$outdoor` picture (256 x 256 in the .fx; `build/outdoor` asks the PC's map).
- `faint()`: triangles with all three corners under 8/255 are left out (0.4 to 1.2 screens of drawing), START > "The faintest smoke too" brings them back. START > "Effects" switches all.
- Materials with the technique `projected_decal` (shapes 411 and 412) are boxes through which the PC throws blood on walls. Drawn as boxes they are black, so the bake leaves them out: **new .fx and new .pak belong together**.
- Left out: heat haze (`gfx_fxt_fx_distortion_*`), marks on walls, beams, projected blood, light from flashes on walls, soft edges at walls.
- Emulator, round 20: 1.6 to 2.3 ms to move + 0.7 to 1.0 to set out on core 2, the picture waits 0.1 to 0.8 ms, 2.4 to 3.7 screens of drawing. **What a screen costs on the real chip is not known**; test 9 asks for on and off from the same place.
- Memory in Kino with effects: 17 MB main, 3 MB video, 26 MB joined free; `tools/hog.sh 5` and `11`: guns, display, film and effects all there. Without the .fx the level runs without effects.
- `tools/kino.profdata` is measured with effects. Checks: `vita_fxsheet n` (every material), `vita_fxlist 1`, `vita_fxbins 1`, `vita_nofx`, `tools/fxnames.py`, `tools/black.py` (black boxes in pictures), `tools/arms.sh`.
- Strict build (`--align`): round 20 and all 14 weapons without a fault; nothing unaligned that was not there before.

The launcher under a gun (`m16_gl_upgraded_zm`, D-pad left) emptied the hand: the engine wants `lastWeaponAltModeSwitch` in every command, the gun it hangs on (`hangsOn` in `test.cpp`). A launcher given alone (`gl_m16_upgraded_zm` in `tools/arms.sh`) still shows nothing, which is the engine's rule. Its ammunition number is not shown; the counter is the original's code, not looked into. `vita_gunsay 1` logs the gun's state.

## The main menu's room (test 8, 2026-12-27)

The menu's eye never moves (50.9 459.5 62.0; it only turns, yaw 5 to -130, pitch -40 to 60) and none of the room's 12 lights change. So the Mac draws the still room with the PC's whole light, and the Vita looks it up.
- `bake/room.cpp` (+ `roomwrite.inc`): rays from that eye, 16 a pixel, against walls, placed models and still things, with the PC's own formulas: bumps, three light maps, shine from the room's cube, the lamps' highlights, layers, glass. Six pictures round about (2048, the one behind 512), strength in UBC4 and colour in UBC1 at half size, and the 47,000 triangles the eye can see, for the depth alone: `build/frontend.room`, 17.7 MB. `build/room frontend build/frontend.room` takes a minute; `LOOK=x ONLY=1` draws only what the eye sees (`YAW`, `PITCH`), `PICK="yaw pitch x y"` says what is at a dot.
- `bake/lists/frontend-room.txt`: what stands still, from two lists the game writes ("+set vita_room 8 28") through `tools/roomlist.py`.
- `vita/gfxroom.h`: the picture is used only while the eye is within 0.1 units of the baked place and every one of the 41 things is at its place; otherwise (out of the chair) the room is drawn as any other. Screens, cables, the figures behind the glass and the player's body are drawn as before. The glass is in the picture; over the figures it is drawn once more, by a mark in the stencil.
- Smooth edges: four points a pixel (`smoothOpen` in `gfx.cpp`, 8 MB) in this room only. **The emulator does not show them, so neither their look nor their cost is known.** If the menu stays under 56 pictures a second they are left out for a try, and for good if that helps (`vita_slow 1`, `2` check it).
- START > "Main menu: room in full light" and "Main menu: smooth edges", both on.
- Emulator: 73,000 triangles and 163 draws instead of 113,000 and 248, cpu 0.9 ms instead of 1.1; 16 MB of video memory free. `vita_blink 2` / `3` switch room / edges every two seconds, `vita_look 1` turns the head.
- Found on the way: painted signs (blend ONE, 1 - alpha) are too bright when the Vita draws them itself: the PC multiplies the colour by alpha first. Not changed for the maps.
- Maps keep their light as it is (the owner's decision, 2026-12-27); the guns' reflections stay.

## "Five" (test 10, 2026-12-27)

`build/bake zombie_pentagon build/zombie_pentagon.pak`, then `2d`, `fx`, `guns zombie_pentagon`, `build/env`, `build/sounds` (names: `build/snd/names-pentagon.txt`), `bake/video.sh`, `python3 tools/programs.py`. The guns folder is the union of both maps.
- Runs without `zombie_pentagon_patch.ff` (see above). The main menu offers every map whose `gfx/<map>.pak` is on the card.
- `s_mirror` in `client.cpp`: on every map but Kino the client scripts' own models and lights are shown as those scripts have them (`vita_client_own` in `cgame.cpp`); Kino keeps its hand-written part.
- 254 moving walls: the plaster the zombies break through, doors, lifts, screens. A wall's groups are looked for in the rooms by the map's own tree (`boxCells`, `wallIn` in `gfx.cpp`), worked out anew only when it moves. Moving models too (`around(..., true)`); posing them uses the rough test by the rooms' boxes, because the exact one takes thousands of steps for boxes as large as the map.
- An eye a little inside a wall keeps the last room (`draw`), else all 50 rooms would be drawn.
- Effects: `gfxFxHide` leaves out what is in rooms not seen, `gfxFxSend` puts the corners in drawing order, so that one material is one draw (12 to 20 instead of 83 to 134). When they were late once, the next 60 pictures do not wait for them.
- **Still models** (`bake/merge.inc`, Five only: `g_merge`): the war room had 242,000 triangles and 2,450 draws. `coarser()` makes up to four levels for each model (nothing moves by more than 0.9 of a pixel where a level begins; the points are shared, only corners are added) and leaves out parts of fewer than 30 pixels; `merge()` puts small things that stand together (3,705 in 617 bundles) into one model from 300 units on, with each one's light in its points; nearer they are drawn one by one. `GpInst.pad`: bundle, and how many things follow it. `bunches()`: moving walls that hang together. `SINGLE=1` bakes without all this, for comparison. Bundling larger things (radius up to 100) saved only 5 to 10 % of the draws for 2 to 4 MB, so it was not done.
- Pictures finer than 12 points a unit are halved (`g_dense`, env `DENSE`): 244 pictures, 52 -> 40 MB with the models'. `roomy()`: the models' corners fit into video memory.
- War room now: 1,125 to 1,300 draws, 130,000 to 146,000 triangles, 59 pictures a second and 2.9 ms cpu in the emulator with nothing beside it (was 26 to 31 with a second emulator running). By test 3's figures (about 1 ms + 0.0144 ms a draw) that is 17 to 20 ms on the real Vita, so perhaps 50 there; **not measured**.
- Memory (emulator, with film, also with 5 and 11 MB less): heap 234 of 240 MB, 14 MB main, 6 MB video, 26 MB joined free. Nearly five minutes of round 20 (284 s, 48 zombies killed): heap 234,241 KB after two minutes, 234,242 after four, no fault. A change of round was not part of that run.
- Seen working: power, all 8 doors, lift 2, teleporter, the four DEFCON switches and the Pack-a-Punch room, the thief (steals the gun, flees to the labs), Winter's Howl, fighting in the war room, 14 weapons (`tools/arms.sh`), strict build with round 20. **Not seen closely**: the crawlers, the electric traps, the Pack-a-Punch machine at work.
- Checks: `tools/two.sh seconds interval "plan A" "plan B"` (two emulators, `fakeuse.txt`: `second name` uses a thing, `second = x y z yaw pitch` puts the player there, `!kill until`, `!face until`), `tools/heavy.py pak x y z yaw [pitch]` (what a view costs, on the Mac), `tools/walls.py room.txt` (moving walls of a view), `bo1_testclient_dogs 1` brings the thief in the next round (with `mutator_quickStart 1` and `bo1_testclient_round 1` after about 30 s). The log's "VITA draws" splits each picture by kind.

## Sky, controls, chair, Dead Ops Arcade (test 11, 2026-12-27)

- **Sky**: the pictures of the sky were wrong in both maps' packs, so `zombie_theater.pak` and `zombie_pentagon.pak` are new. They also hold right colours for trees: "treecanopy" materials keep wind data in the corners' colours, the light is 1 + canopy x (alpha - 1) (`Mat.canopy` in `bake.cpp`).
- **Controls**: Settings > Controls opens the game's own Gamepad page (look inversion, sensitivity, stick and button layout); the same four are at the end of START's list. Kept in `picture.txt`.
- **Chair**: L, R, L, R in turn, each within 1.5 s (`lr_buttuncheck_for_chair` in the game's `frontend_anim.gsc`), only with no other window open; a minute without moving puts the player back. The computer stands behind the chair, Square uses it: `engine/src/dec20`, the original terminal with its keyboard on the screen (`terminal.ff`). `doa` starts the arcade.
- **Dead Ops Arcade** (`zombietron`): `build/bake zombietron build/zombietron.pak`, `2d`, `fx`, `build/env`, `build/sounds` with `build/snd/names-zombietron.txt`, `bake/video.sh`. It loads no `common_zombie`. The eye hangs 600 units up, so 6 texture points a unit are enough (`g_dense`): 77.6 MB of video memory instead of 88.8, without which the display found no room.
  - Camera, twin sticks, marks for the exits and the score display in the corners are taken from the original program (`cg_sp_hud.cpp`, `vita/above.cpp`), the scoreboard's columns and colours too.
  - Water: two layers of the game's wave picture slide over each other and bend the mirror (`shaders/world.cg`, materials "wq").
  - Glow: additive effects between two covering ones are grouped by material (`fxKeys`), 10 draws instead of 100 to 300.
  - In water deeper than 45 units the gun is put away: the original's rule (`player_disableWeaponsInWater`), not a fault.
  - Checked: menu, chair, terminal, arcade, three lives, closing scene, Game Over, back to the menu, also in the strict build (nothing new unaligned) and with 5 and 11 MB less memory. **Not seen by me**: each of the ten arenas' end boss played by hand, two or more players.
  - Emulator: 59.5 to 60 pictures a second in all ten arenas, 114 to 364 draws, 20,000 to 68,000 triangles; 2 to 8 MB of video memory free.
  - `"+set developer_script 1 +set vita_tour N"` goes through the arenas from round N, 30 s each.
- The press of Square that sits the player down no longer counts as leaving too: the terminal takes no keys for its first half second (`s_sat` in `menu.cpp`).
- **Quit** in the main menu ran the PC's shutdown (`ui_main.cpp`) and crashed while the mixer played; it now leaves as the console's `quit` does (`vita_client_text`).
- **Player's death** on SP levels tells the scripts attacker, cause, weapon and inflictor (it came in the multiplayer's form).
- **Bubble and start screen**: `bake/art.sh` makes icon, background, button and the picture at the start from the owner's files into `build/sce_sys`; `tools/build.py` packs them. The vpk therefore holds the game's artwork too.
- Never edit a script in `tools/` while a run uses it: the shell reads on in the changed file.

Missing: the effects named above as left out, characters' shadows, vision sets of Kino's extra rooms, the original's pause menu, the campaign, playing online.

## Zombies together over Photon (test 12, 2026-12-28)

- **Link** (`vita/link.cpp`, `net/photon.c` in C, `net/standin.py` = a stand-in server for this Mac): a thread on core 2 owns the connection. The engine's own packets travel as messages of code 1, addressed 10.66.0.<number in the room>; the lobby's words have codes 2 to 5. About 40 messages a second for a host with two guests, 8 KB/s out, 2 KB/s in; a guest 20 and 1 KB/s.
- **Host**: the engine as before (a server with a test client in slot 0). **Guest** (`vita/join.cpp`): loads the same map, never runs the level, and lays the host's snapshots over its things ("mirror"); walks by itself with the game's own movement code until the host's word arrives. It costs about a third of the host's step.
- **Lobby** (`vita/lobby.cpp`): the original pages with rooms behind them: `Z1c...` private, `Z1m...` search, `Z1g...` a game. Every start of a match restarts both programs; `lobby.txt` remembers the way back.
- What the snapshots lack in Dead Ops Arcade (lives, bombs, boosters, exit arrows) travels as word 5 when it changes. A weapon without a clip name has the clip -1, which came out of 11 bits as 2047: the guest's gun looked empty (`msg_mp.cpp`).
- **Bodies**: the four players were packed as rigid models (nobody saw them in single player); now jointed: +1.6 MB in Kino, +2.1 MB in Five. `build/pakbones <pak> <name>` shows how a model is packed.
- A lone survivor of a match begun by two has no `self.lives` in the original script: two harmless script errors, then GAME OVER as it should.
- Checks: `tools/net.sh`, `net3.sh` (three), `lobby.sh` (from the main menu; `REAL=1` over the real Photon), `quit.sh` (START -> QUIT, `ENTRY=97` RESTART LEVEL), `said.sh`, `friend.sh` (this Mac joins a real lobby).
- The reporting build (`--align`) is 12 MB larger and no longer fits with Five or the arcade; Kino runs with it.

## Regular multiplayer (test 13, 2026-12-28)

Same program, started without `bo1_zombies 1`: `vita_mp()` is true, the zones are `code_pre/post_gfx_mp`, `dev_mp`, `patch_mp`, `common_mp`, `mp_X` and their English halves; the menus add `ui_mp`, `en_ui_mp`. All 14 maps of the disc are baked: array, cairo, cosmodrome, cracked, crisis, duga, firingrange, hanoi, havoc ("Jungle"), mountain ("Summit"), nuked, radiation, russianbase, villa.

### From the menus into a match and back
- `level()` in `vita/main.cpp`: `mp` = the original's multiplayer menus without a map (`vita_front 1`, `vita/front.cpp`: 30 steps a second, `Menu_PaintAll`), `mp_X` = a match with room for 12. Every change restarts the program; the menus' settings travel in `ux0:data/blackops/match.txt`.
- Loading page (`vita/loading.cpp`): the menus draw the original page "connect" and store it (`loading.bin`); the match shows it from the first second, with the real share of the files read. It lives in a small display store in main memory until the real one is there, so it takes no video memory from the map.
- End of a match: report, scoreboard, the same map again. Leaving goes back to the menus.
- Statistics, ranks, points, classes, challenges: the engine's own (`mpstats_offline*.bin`), never written without a valid header. "Everything unlocked (multiplayer)" is a setting of the port.

### Online
- One Photon room a match, found by its name: `M<kind><map><marks><most><id>.<mode>.<host>` (`vita/online.cpp`). Server Browser, Ranked Match, Wager Match, Private Match, passwords, favorites and recent hosts read only that. Up to 8 players, bots fill up as set.
- Ranked and Wager go into the fullest room there is, or open their own. The bet is asked for first (`QuickWagerConfirmation`), as on the PC.
- The host's engine is the server; guests mirror its snapshots (`vita/join.cpp`), as in Zombies. A guest's statistics are the guest's own: they go to the host at the start and home before the report (words W_STATS ... W_AGAIN).
- Players' numbers: 0x10000 + number in the room; bots 0.

### Menus with pad and finger
- Pad: the nearest entry in the pressed direction. Pages made for a mouse (Server Browser, Combat Record, reports) get an orange frame around what the cross would click; in the Server Browser left/right change the tab, square refreshes, cross joins.
- A finger is the PC's mouse. Text fields open the Vita's own keyboard (`vita/ime.cpp`).

### In a match
- Up = grenade, touch upper left = flash/smoke, touch lower left = equipment, touch right half = knife, left = launcher on the gun, right = killstreak (knife when there is none). Hold circle = lie down, while running = dive. L aims, throws a satchel charge and fires the left one of two guns; square twice sets a charge off.
- Target assist as on the consoles, switchable. Tracers, which were missing everywhere (Zombies too), are back.

### Odd surfaces (`shaders/world.cg`, `bake/bake.cpp`, matOf)
Programs of a few surfaces only, each written after the PC's own shader (`ZONE=mp_X build/ps <program> 11 1` prints it):
- `l_scrolluv_*` (Radiation's belts, Summit's clouds): walls' light, the picture slides; speed as a signed root in the material's `gloss`/`edge`.
- `water` (Radiation): one colour from the material's numbers; its picture is a blue placeholder the PC never shows.
- `sw_water_stagnant` (Firing Range's puddles): the flat water with the edge from the picture's alpha.
- `sw_rainfall_ledge` (fountains on Villa and Havana): strands that run down and mirror the surroundings. Their rings are baked as walls; alpha and brightness come from the material's numbers.
- `sw4_3d_caustics_*` (Villa's pool): 16 pictures in one, 12 a second.
- `cod7water_cp` like `cod7water_vg`.

### Scopes (all modes)
- A scope's picture sits where the gun points (`C->gunPitch/gunYaw`). Nobody wrote them, so it slid off the screen with the player's compass direction, also in Zombies of test 12. `vita/hud.cpp` writes them now.
- `shaders/flat.cg`, `LENS`: the glass reads the finished scene again and bends it as `sw4_2d_reticule_wa2000` does; `HOT` is the infrared glass (`sw4_2d_infrared`: bent, with grain). Materials get them by `GpMat.prog` 6 and 7 in `mp.2d`.
- Infrared: colour table `infrared`, everybody plain white except those with the perk against it, teammates with the beating heart effect. The guided missile's camera has its table `tvguided_mp`. `vita_sight()` in `vita/cgame.cpp` says which holds. Left out: the ghosting of the infrared picture.
- `build/x/scope.sh WEAPON [x:y:z:yaw]` looks through one.

### Kept from the original
Wager matches start with a round of free choice until enough players are there. Two idle players are moved to spectating and kicked.

### Tests
`tools/expcheck.sh` starts every map from the exported package alone. `tools/front.sh` (menus, WALK=...), `tools/match.sh` (one match), `tools/mpnet.sh` (host and guest), `tools/mpnetn.sh` (host and up to three guests), `tools/mapview.sh`, `tools/bakemaps.sh`.

## The campaign, first look (2026-12-28)
The engine already has a campaign half (`engine/src/game_sp`: AI, players, saving, level start). Of 8,834 different functions the shared scripts and those of `cuba`, `vorkuta`, `flashpoint` and `khe_sanh` call, about 70 are missing: `python3 tools/spcalls.py <folders of scripts>` lists them.

Prepared, nothing of it run yet: `Com_SPGame()` tells a mission from a match at run time (one program for all three modes); 273 lines in 85 engine files; objectives display in `engine/src/cgame/cg_sp_objectives.cpp`; zone cuts for all missions in `engine/src/database/vita_zone_cuts.h`; `tools/mission.sh MISSION` starts one. T5-Jool is GPL-3.0 and was only read; if anything here is ever published, look at its terms first.

## The campaign and what came after test 13 (test 14, 2026-12-29)
All missions start and run from their own scripts (`+set vita_mission 1`, `com_spCampaign`). A failed mission and every change of map restart the program.

### Saving
Checkpoints: two buffers of 2 MB, the last one also on the card (`ux0:data/blackops/save/<map>`), progress in `campaign.txt`. A checkpoint on the card belongs to the build that wrote it. `trying 1` stands there while one is being put back: if the program dies meanwhile, the next start does not try again. After a restore the path links are cleared first (`Path_InitPaths`), else a vehicle or door in the way ended the game.

### The picture
- **Fewer calls**: a call costs the real Vita 14.4 us on top of 1 ms, so 60 pictures a second allow about 1,000. Copies of a still model go together (`gfxsame.h`), walls of one look too (`gfxrun.h`). Triangles: about 200,000, above that `easeStep` takes coarser models nearer by.
- **Shadows of figures** (`gfxshade.h`), **bullet holes** (`gfxmark.h`), the inside of boats (`hole()`, stencil bit 0x80; the shadows use 0x7F).
- **Light from effects** (`gfxflash.h`): `R_AddOmniLightToScene` with the PC's numbers: reach at most 200, two within 10 units are one, the four that look largest count. Wall sections and models they touch get programs with one (x) or two (y) more lights, made when first wanted. The PC allows three to a surface. Walls take their normal from the slope of the position on the screen; models are lit per point. Lights are one picture late, because walls are drawn before the effects are ready. Not there: spot lights (five effects have one). Tests: `vita_flashes 1`, `vita_flash "x y z reach r g b"`.
- The emulator gets some of the compiler's paired instructions wrong (`FRSQ + VMOV` that share a register, `VSSQ + FADD`): white walls, black hands. Its disassembly is in `shaderlog/<title>/*.dsm`; the programs are worded so that such pairs do not arise. `ONLY='^m0x_v' shaders/make.sh` compiles only some.
- **Heat shimmer** (`gfxwarp.h`, `GF_WARP`): the PC's distortion materials show the finished picture shifted along a normal map (`distortionScale` in units). They are drawn while the scene goes to the screen; what stands in front is told by the scene's depth, which is written to memory only while such an effect was seen in the last second. Switch "Heat shimmer", on.
- **Soft smoke** (`S` in `fx.cg`): where smoke cuts into a wall it fades by the PC's feather number. It asks the depth of the picture before, at the place the point had then, so the scene stays in one piece; two depths take turns (2 MB more). Switch "Smoke fades out before walls", off until a real Vita has measured it. Trap: `tex2Dproj` with four coordinates is a shadow comparison on the Vita; with three it gives the depth.

- **Clouds of many flakes** (`fxParts`, `gfxfx.h`): a cloud lies in 64 boxes, only the visible ones are sent; when the picture gets heavy, far clouds send fewer and larger flakes. What figures carry takes coarser shapes from 250 units on. WMD's opening went from 339,000 to 221,000-249,000 triangles.
- **Hand-held things that no weapon names** (knives, tokarev flashlight, diving mask): `both()` in `bake.cpp`. `build/x/arms MISSION` lists what a mission's weapons ask for.

### Vehicles and view
Every vehicle has its original button table; second guns, seats and attached parts work. A missile's camera is `CAM 6`. The end of a scene may give a pitch of 353: it is made -7 before it goes to `g_view`. One engine step never counts more than 100 ms (`com_maxFrameTime`): the game slows down instead of jumping.

### Traps
- A sticky projectile (Semtex, bolt, tomahawk) on a player who was just dying read the body's number far outside a table (`g_missile.cpp`, a decompiler's leftover: right only for the PC program's memory) and crashed the match. Other `[376 * x - 1495]`-like places were compared with their structures: those of the objectives and of the player numbers are right.
- Client scripts play faces into the server's animation tree (`vita_actor_obj`); a client's text number must never go there (`CScr_SetAnimKnobInternal`): it took an endless lock in Hue City.
- **A string given back once too often** (Cuba, after the car crash, the game froze for good): `SetEntityTarget(.., tag)` kept the tag without a reference, `Sentient_Free` gave one back. The count then went below zero in memory already free, where the free list keeps its links, and `MT_RemoveMemoryNode` ran in a circle. Found with the watchdog, which now also names the script (`VITA stop: part .. functions deep`).
- The same scene fires so many scripted bullets that all 1,022 entities were taken: the oldest bullet hit makes room (`G_Spawn`).
- `once.cpp`: two threads that set up the same static value at the same moment.

### Tests
`tools/pairs.py` reads all baked packs: does each vertex program hand over what its fragment program reads? (Firing Range had a moving monitor for which it did not: garbage on a Vita, the end of the emulator. The `k0/k1/m0` with `mre` it lists are the guns' and get their `e` program while loading; programs "missing" that exist with a `p` are laid over.)
`build/x/survey.sh` (61 starting points, about 100 s each), `tools/mission.sh`, `build/x/ride.sh`, `build/x/saveres.sh`, `tools/camp.sh`, `build/x/hunt.sh` (matches until one crashes). `EXACT=false` before an emulator run gives the exact address of a crash, `tools/where.py` its name.

## The data builder (2026-12-30)

`builder/app.py` with `page.html` makes the whole folder `blackops` from a PC copy, on Windows and on a Mac: what `tools/files.sh`, `bakemaps.sh`, `bakesp.sh`, `bake/video.sh` and `tools/export.sh` did here, in one go.
- `plan.py`: every job, its tools, and which level files must lie open for it. A level file laid open takes up to 210 MB (`builder-work/build/kbz`) and goes after the last job that needs it. Jobs run side by side as far as cores (three quarters) and memory (60%) allow.
- `files.txt`: the files read and their sizes in the copy all tests were made with. Missing ones stop it, other sizes are only named.
- `builder-log/`: `done.txt` (it goes on from there), `times.txt`, `problems.txt` (what failed, with what the tool said).
- The tools are those of `bake/` and `tools/`; `bake/port.h` holds what Windows lacks and `BO1_GAME`, the game's folder. On Windows they are made with clang and libc++ (MSYS2 CLANG64), as here: gcc works out a call's arguments in another order, and the packs would differ.
- `ffmpeg.sh`: an ffmpeg with only Bink, WMA, H.264 and AAC.
- `.github/workflows/data-builder.yml` makes the exe and tries it on two clean Windows machines: `--check` (every tool starts, in a folder with a space and an umlaut in its name) and `try.py` (the page).
- `compare.py <made> <good...>` compares with an export.
- Every gun is made once (`HAVE`): all 32 levels gave the same bytes for the same gun. Measured on this Mac (18 cores): everything 7 minutes, Zombies alone 2.
- The Windows exe with the real game files, under Wine: levels, guns, effects, displays, reflections and level files as on the Mac (28 of 35 levels to the byte, the others differ in single values); loaded sounds differ by the decoder's rounding, streamed ones not at all.
- Against the export of test 14: `-ffp-contract=off` rounds differently (with the old switches the bytes are the same), and the builder finds 356 streamed sounds that `build/snd/iwd.txt` did not list.
- `tools/expcheck.sh` with `DATA=<folder blackops>` starts every map and mission from made data.
