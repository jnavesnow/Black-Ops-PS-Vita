"""What has to be made, from which files, by which tool, and what must be there first. Paths of the steps are seen from the working folder."""
import os

ZOMBIES = ["zombie_theater", "zombie_pentagon", "zombietron"]
MP = ["mp_" + m for m in "array cairo cosmodrome cracked crisis duga firingrange hanoi havoc mountain nuked radiation russianbase villa".split()]
SP = "cuba vorkuta pentagon flashpoint khe_sanh hue_city kowloon fullahead creek_1 river wmd_sr71 wmd pow rebirth int_escape underwaterbase".split()
NOTES = ["so_narrative%d_frontend" % i for i in range(1, 6)]
SETS = ("zombies", "mp", "sp")
KINDS = {"game": "Level files", "map": "Levels and guns", "sound": "Sounds", "film": "Films"}
ROOM = {"zombies": 6, "mp": 4, "sp": 9}   # GB while it works, with some to spare

FILMS = {"zombies": "treyarch zombie_theater_load zombie_pentagon_load zombietron_load".split(),
         "sp": [m + "_load" for m in SP[:14] + ["Int_escape", "underwaterbase", "outro"] + NOTES] + ("mid_cuba_1 mid_cuba_3 mid_vorkuta_2 mid_vorkuta_3 mid_flashpoint_1 mid_flashpoint_2 mid_hue_city_2 mid_river_1 "
               "mid_rebirth_2 int_hudson_explains_2 int_reznov_disappearing_flashback number_lady_intro").split()}
INNER = ("countdown dragovich_flash_1 dragovich_flash_2 dragovich_flash_3 dropfirstperson_v2 flashpoint_number_flash_1 hudson_glasses int_2_vorkuta int_3_drag_krav int_4_krav_weaver int_4_nova6_bodies int_4_torturetable "
         "int_5_reznov_vorkuta int_drag_krav_stein_flash int_flaming_limo int_hudson_explains_1 int_hudson_explains_3 int_kennedy_pentagon_flash int_morgue_doors int_number_field int_number_flash_1 int_reznov_huecity_flash "
         "int_reznov_room int_rusalka_numbers_2 int_shocking_1 int_shocking_2 int_shocking_3 int_shocking_4 int_steiner_wmd_flash jfk_flash_1 jfk_flash_2 kennedy_screens reversefirstperson_v1 split_512x600 zmb_tron_victory").split()   # the films inside the level files
COMMON = ["code_post_gfx", "en_code_post_gfx", "code_post_gfx_mp", "patch"]
ZM = COMMON + ["common_zombie", "en_common_zombie"]
X264 = "-c:v libx264 -preset slow -profile:v main -level 3.1 -pix_fmt yuv420p -bf 1 -refs 2 -colorspace smpte170m -movflags +faststart".split()


def ff(z):
    """Where the game keeps a zone."""
    return ("zone/English/" if z.startswith("en_") else "zone/Common/") + z + ".ff"


def jobs(sets, have):
    """The jobs for the chosen parts, in the order they are wanted. have(path) says whether the game has a file (a few zones are optional)."""
    J, read = [], {}

    def add(id, kind, weight, steps, give, needs=(), mem=0.6, cpu=1, after=()):
        J.append({"id": id, "kind": kind, "weight": weight, "steps": steps, "give": give, "needs": list(needs), "mem": mem, "cpu": cpu, "after": list(after)})

    def zone(z):   # a zone of the game laid open; thrown away once nobody needs it any more
        if z not in read:
            read[z] = "read:" + z
            J.append({"id": "read:" + z, "kind": "", "weight": 0, "needs": [], "mem": 0.7, "cpu": 1, "temp": ["build/kbz/%s.kbz" % z, "build/snd/%s.snd" % z],
                      "steps": [("account", ["{game}/" + ff(z), "build/kbz/%s.kbz.new" % z], {"SNDOUT": "build/snd/%s.snd.new" % z})],
                      "give": [("build/kbz/%s.kbz.new" % z, "=build/kbz/%s.kbz" % z), ("build/snd/%s.snd.new" % z, "=build/snd/%s.snd" % z)]})
        return read[z]

    def zones(names):
        return [zone(z) for z in names if have(ff(z))]

    def pack(z):
        if have(ff(z)):
            add("game/" + ff(z), "game", 1 if z.startswith("en_") or "patch" in z or z.startswith("so_") else 14, [("pack", ["{game}/" + ff(z), "build/%s.ff" % z], {})], [("build/%s.ff" % z, "game/" + ff(z))], mem=0.4)

    def level(m, base, folder, first, two=True, fx=True, env=True):
        steps, give = [], []
        if fx:   # first: the level takes the list of the effects' models
            steps.append(("bake", ["fx", m, "build/%s.fx" % m], {})); give.append(("build/%s.fx" % m, "gfx/%s.fx" % m))
        if env:
            steps.append(("env", [m, "build/%s.env" % m], {"?": "build/%s.env" % m}))   # ?: a level without cubes has none
            give.append(("build/%s.env" % m, "?gfx/%s.env" % m))
        guns = {"GUNS": "build/guns-" + m, "HAVE": "{out}/gfx/" + folder}   # each gun once: the first level brings most of them, so the others wait for it
        steps.append(("bake", [m, "build/%s.pak" % m], guns)); give.append(("build/%s.pak" % m, "gfx/%s.pak" % m))
        if base is not ZM or m == "zombietron":   # the other two take their guns along by themselves
            steps.append(("bake", ["guns", m], guns))
        if two:
            steps.append(("bake", ["2d", m, "build/%s.2d" % m], {})); give.append(("build/%s.2d" % m, "gfx/%s.2d" % m))
        give.append(("build/guns-%s/*.gun" % m, "gfx/%s/" % folder))
        add("level:" + m, "map", 30, steps, give, zones([m] + ([m + "_patch"] if base is ZM else []) + ["en_" + m] + base), mem=2.0, cpu=4, after=["level:" + first] if m != first else [])

    def sounds(name, names, mem=1.5):
        names = [z for z in names if have(ff(z))]
        add("snd/%s.snd" % name, "sound", 12 if name in ZOMBIES else 60, [("sounds", ["build/%s.snd" % name, "{game}/main", "build/archives.txt"] + ["build/snd/%s.snd" % z for z in names], {})], [("build/%s.snd" % name, "snd/%s.snd" % name)], zones(names), mem=mem, cpu=4)

    def film(name, src, size, rate, gop, needs=(), sound=False, seconds=6):
        o = "build/%s.mp4" % name.lower()
        big = rate == 5
        steps = [("ffmpeg", ["-v", "error", "-y", "-i", src, "-an", "-vf", "scale=%s%s:out_color_matrix=bt601,setsar=1" % (size, ":flags=area" if big else "")] + X264 + (["-b:v", "5M", "-maxrate", "8M", "-bufsize", "8M"] if big else ["-b:v", "3M", "-maxrate", "5M", "-bufsize", "5M"]) + ["-g", str(gop), o], {})]
        if sound:   # which tracks there are is only known from the film: the app puts the rest together
            steps = [("film", [src, o], {})]
        add("video/%s.mp4" % name.lower(), "film", seconds, steps, [(o, "video/%s.mp4" % name.lower())], needs, mem=0.8, cpu=3)

    def movie(n, seconds):
        film(n, "{game}/main/video/%s.bik" % n, "960:544", 3, 30, sound=True, seconds=seconds)

    # ---- Zombies, the menus and what everything stands on ----
    base = "code_pre_gfx_mp code_post_gfx_mp code_post_gfx patch_mp patch common_zombie zombie_theater zombie_theater_patch zombie_pentagon frontend terminal zombietron zombietron_patch common_mp ui_mp".split()
    base += ["en_" + z for z in "code_pre_gfx_mp code_post_gfx_mp code_post_gfx dev_mp patch_mp patch common_zombie zombie_theater zombie_pentagon frontend terminal zombietron common_mp ui_mp".split()]
    for z in base:
        pack(z)
    add("game/main/iw_00.iwd", "game", 1, [("copy", ["{game}/main/iw_00.iwd", "build/iw_00.iwd"], {})], [("build/iw_00.iwd", "game/main/iw_00.iwd")])
    add("game/localization.txt", "game", 1, [("copy", ["{game}/localization.txt", "build/localization.txt"], {}), ("language", ["{game}/main/localized_English_iw00.iwd", "build/language.iwd"], {})], [("build/localization.txt", "game/localization.txt"), ("build/language.iwd", "game/main/localized_English_iw00.iwd")])
    for m in ZOMBIES:
        level(m, ZM, "guns", "zombie_theater")
    # The main menu's room: the still part is drawn here once (bake/room.cpp). The missions' interrogations play in it.
    add("menu:frontend", "map", 8, [("bake", ["frontend", "build/frontend.pak"], {"GUNS": "build/guns-frontend"}), ("bake", ["2d", "frontend", "build/frontend.2d"], {})], [("build/frontend.pak", "gfx/frontend.pak"), ("build/frontend.2d", "gfx/frontend.2d"), ("build/guns-frontend/*.gun", "gfx/guns/")], zones(["frontend", "en_frontend"] + ZM + NOTES), mem=1.8, cpu=4)
    add("menu:room", "map", 120, [("room", ["frontend", "build/frontend.room"], {})], [("build/frontend.room", "gfx/frontend.room")], zones(["frontend", "en_frontend", "common_zombie", "en_common_zombie", "code_post_gfx"]), mem=2.0, cpu=6)
    add("gfx/zm.looks", "map", 2, [("bake", ["looks", "zombie_theater", "build/zm.looks"], {})], [("build/zm.looks", "gfx/zm.looks")], zones(["zombie_theater", "zombie_theater_patch", "en_zombie_theater"] + ZM), mem=1.0, cpu=2)
    sounds("frontend", ["frontend", "en_frontend", "code_post_gfx", "code_post_gfx_mp"])
    for m in ZOMBIES:
        sounds(m, [m, "en_" + m] + ([] if m == "zombietron" else ["common_zombie", "en_common_zombie"]) + ["code_post_gfx", "code_post_gfx_mp"])
    def out_of(z):   # the short films that lie inside a level file
        if not any(j["id"] == "films:" + z for j in J):
            add("films:" + z, "", 0, [("films", [z], {}), ("note", ["build/films/%s.done" % z], {})], [], [zone(z)], mem=0.7)
            J[-1]["temp"] = ["build/films/%s.done" % z]
    out_of("frontend")
    film("frontend", "build/films/frontend.bik", "1024:720", 5, 30, needs=["films:frontend"], seconds=10)
    for n in FILMS["zombies"]:
        movie(n, 20)

    if "mp" in sets:
        for m in MP:
            pack(m); pack("en_" + m)
        both = ["common_mp", "en_common_mp", "code_post_gfx_mp", "en_code_post_gfx_mp"]
        for m in MP:
            level(m, both, "mpguns", MP[0], two=False)
        every = [z for m in MP for z in (m, "en_" + m)]
        add("gfx/mp.2d", "map", 12, [("bake", ["2d", "mp", "build/mp.2d"], {})], [("build/mp.2d", "gfx/mp.2d")], zones(both + ["ui_mp", "en_ui_mp", "ui_viewer_mp"] + every), mem=4.0, cpu=6)
        add("gfx/mp.looks", "map", 2, [("bake", ["looks", "mp_nuked", "build/mp.looks"], {})], [("build/mp.looks", "gfx/mp.looks")], zones(["mp_nuked", "en_mp_nuked"] + both), mem=1.0, cpu=2)
        sounds("mp", ["common_mp", "en_common_mp", "code_post_gfx_mp"] + MP + ["en_" + m for m in MP], 2.0)

    if "sp" in sets:
        both = COMMON + ["common", "en_common"]
        for z in ["common", "outro"] + SP + NOTES:
            pack(z); pack("en_" + z)
        for m in SP + ["outro"]:
            level(m, both, "spguns", SP[0])
        add("gfx/sp.looks", "map", 2, [("bake", ["looks", "rebirth", "build/sp.looks"], {})], [("build/sp.looks", "gfx/sp.looks")], zones(["rebirth", "en_rebirth"] + both), mem=1.0, cpu=2)
        sounds("sp", [z for m in SP for z in (m, "en_" + m)] + ["common", "en_common", "code_post_gfx", "code_post_gfx_mp"], 4.0)
        inside = ["frontend", "zombietron", "outro"] + SP + NOTES
        for z in inside:
            out_of(z)
        for n in INNER:
            film(n, "build/films/%s.bik" % n, "512:512" if n in ("countdown", "int_reznov_room", "kennedy_screens", "int_morgue_doors") else "512:608" if n == "split_512x600" else "960:544", 3, 15, needs=["films:" + z for z in inside], seconds=2)
        film("int_screens", "{game}/main/video/int_screens.bik", "1024:720", 5, 30, seconds=20)
        for n in FILMS["sp"]:
            movie(n, 20)
    return J


def wanted_files(sets, have=lambda p: True):
    """The game's files these jobs read, without the archives."""
    out = set()
    for j in jobs(sets, have):
        for _, args, _ in j["steps"]:
            out.update(a[7:] for a in args if a.startswith("{game}/") and a != "{game}/main")
    return sorted(out)
