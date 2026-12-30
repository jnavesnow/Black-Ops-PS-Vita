#!/usr/bin/env python3
"""Black Ops Vita Data Builder: makes the PS Vita port's data files from someone's own PC copy of Call of Duty: Black Ops.

  python3 app.py                                                the app: a page in the browser
  python3 app.py --game FOLDER --out FOLDER [--sets mp,sp] --go   without the page
  python3 app.py --check                                        are all its programs there, and do they run?
The game's folder is only read. Nothing here connects to the internet: the page is served to this computer alone."""
import argparse, glob, http.server, json, os, re, secrets, shutil, socketserver, subprocess, sys, tempfile, threading, time, urllib.request, webbrowser, zipfile

PACKED = getattr(sys, "frozen", False)
HERE = getattr(sys, "_MEIPASS", None) or os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import plan
WINDOWS, MAC = os.name == "nt", sys.platform == "darwin"
QUIET = {"creationflags": 0x08000000 | 0x00004000} if WINDOWS else {}   # no window, below normal priority
NAME, VERSION = "Black Ops Vita Data Builder", "1.0"
APP_ID = re.compile(r"[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}")
TOOLS = ("account", "bake", "env", "room", "films", "sounds", "pack", "ffmpeg")


def tool(name):
    for d in (HERE, os.path.join(HERE, "build", "bin"), None, "/opt/homebrew/bin", "/usr/local/bin"):
        p = shutil.which(name, path=d) if d else shutil.which(name) if name == "ffmpeg" else None
        if p:
            return p
    return None


def lists():
    return next(d for d in (os.path.join(HERE, "lists"), os.path.join(HERE, "..", "bake", "lists")) if os.path.isdir(d))


def known():
    """The game's files and the sizes they had when everything was made and tried."""
    out = {}
    with open(os.path.join(HERE, "files.txt"), encoding="utf-8") as f:
        for l in f:
            if l.strip():
                n, size = l.rstrip("\r\n").split("\t")
                out[n] = int(size)
    return out


def game_in(folder):
    """The game's folder in or below the one that was named, or None."""
    for below in ("", "Call of Duty Black Ops", "Call of Duty - Black Ops", "common/Call of Duty Black Ops", "steamapps/common/Call of Duty Black Ops"):
        d = os.path.join(folder, *below.split("/")) if below else folder
        if os.path.isdir(os.path.join(d, "zone", "Common")) and os.path.isfile(os.path.join(d, "main", "iw_00.iwd")):
            return os.path.abspath(d)
    return None


def find_game():
    """Where Steam puts it, in every library Steam knows."""
    roots = []
    if WINDOWS:
        import winreg
        for hive, key, name in ((winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"), (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath")):
            try:
                with winreg.OpenKey(hive, key) as k:
                    roots.append(winreg.QueryValueEx(k, name)[0])
            except OSError:
                pass
        roots.append(r"C:\Program Files (x86)\Steam")
    else:
        roots += [os.path.expanduser(p) for p in ("~/Library/Application Support/Steam", "~/.steam/steam", "~/.local/share/Steam")]
    for r in list(roots):
        try:
            with open(os.path.join(r, "steamapps", "libraryfolders.vdf"), encoding="utf-8", errors="replace") as f:
                roots += [p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]+)"', f.read())]
        except OSError:
            pass
    for r in roots:
        g = game_in(r)
        if g:
            return g
    return None


def pick_folder(words):
    """The computer's own window for choosing a folder; None if it was closed."""
    if MAC:
        r = subprocess.run(["osascript", "-e", 'POSIX path of (choose folder with prompt "%s")' % words], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        return r.stdout.decode("utf-8", "replace").strip() or None
    if WINDOWS:
        import ctypes
        from ctypes import wintypes as w

        class Ask(ctypes.Structure):
            _fields_ = [("owner", w.HWND), ("root", ctypes.c_void_p), ("name", w.LPWSTR), ("title", w.LPCWSTR), ("flags", w.UINT), ("fn", ctypes.c_void_p), ("param", w.LPARAM), ("image", ctypes.c_int)]
        ole, shell = ctypes.windll.ole32, ctypes.windll.shell32
        shell.SHBrowseForFolderW.restype, shell.SHBrowseForFolderW.argtypes = ctypes.c_void_p, [ctypes.POINTER(Ask)]
        shell.SHGetPathFromIDListW.argtypes, ole.CoTaskMemFree.argtypes = [ctypes.c_void_p, w.LPWSTR], [ctypes.c_void_p]
        ole.CoInitialize(None)
        try:
            name, path = ctypes.create_unicode_buffer(260), ctypes.create_unicode_buffer(260)
            it = shell.SHBrowseForFolderW(ctypes.byref(Ask(ctypes.windll.user32.GetForegroundWindow(), None, ctypes.cast(name, w.LPWSTR), words, 0x41, None, 0, 0)))
            if not it:
                return None
            shell.SHGetPathFromIDListW(it, path)
            ole.CoTaskMemFree(it)
            return path.value or None
        finally:
            ole.CoUninitialize()
    raise ValueError("Type the folder instead")


def memory():
    """GB in this computer."""
    try:
        if WINDOWS:
            import ctypes
            class M(ctypes.Structure):
                _fields_ = [("n", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [(k, ctypes.c_ulonglong) for k in "abcdefg"]
            m = M(); m.n = ctypes.sizeof(M)
            ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
            return m.a / 2 ** 30
        return os.sysconf("SC_PAGE_SIZE") * os.sysconf("SC_PHYS_PAGES") / 2 ** 30
    except (ValueError, OSError, AttributeError):
        return 8


class Builder:
    def __init__(self, home):
        self.home = home
        os.makedirs(home, exist_ok=True)
        self.lock = threading.Condition(threading.RLock())
        self.game, self.out, self.sets = find_game() or "", os.path.join(os.path.expanduser("~"), "Documents", "Black Ops Vita data"), list(plan.SETS)
        self.running, self.halt, self.said, self.failed, self.live, self.began, self.did, self.thread, self.known = False, False, "", [], {}, 0, 0, None, known()
        try:
            with open(os.path.join(home, "settings.json"), encoding="utf-8") as f:
                k = json.load(f)
            self.game = game_in(k.get("game") or "") or self.game if k.get("game") else self.game
            self.out, self.sets = k.get("out") or self.out, [s for s in plan.SETS if s == "zombies" or s in k.get("sets", plan.SETS)]
        except (OSError, ValueError, AttributeError, TypeError):
            pass
        self.look()

    # ---- what is chosen ----
    def keep(self):
        with open(os.path.join(self.home, "settings.json"), "w", encoding="utf-8") as f:
            json.dump({"game": self.game, "out": self.out, "sets": self.sets}, f, indent=1)

    def in_game(self, p):
        return os.path.join(self.game, *p.split("/"))

    def look(self):
        have = lambda p: not self.game or os.path.isfile(self.in_game(p))
        self.all = plan.jobs(self.sets, have)
        need = [n for n in plan.wanted_files(self.sets) + sorted(n for n in self.known if n.endswith(".iwd")) if n in self.known]
        self.short = [n for n in dict.fromkeys(need) if not os.path.isfile(self.in_game(n))] if self.game else []
        self.other = [n for n in dict.fromkeys(need) if n not in self.short and os.path.getsize(self.in_game(n)) != self.known[n]] if self.game else []
        self.done = set()
        try:
            with open(self.path("builder-log", "done.txt"), encoding="utf-8") as f:
                was = {l.strip() for l in f}
            self.done = {j["id"] for j in self.all if j["id"] in was and self.there(j)}
        except OSError:
            pass

    def there(self, j):
        """Is what a job gives still in its place? Guns are many files of one job: the folder must have some."""
        for src, to in j["give"]:
            if to[0] not in "?=" and not (os.path.isdir(self.data(to)) if to.endswith("/") else os.path.isfile(self.data(to))):
                return False
        return True

    def path(self, *p):
        return os.path.join(self.out, *p)

    def work_in(self, p=""):
        return os.path.join(self.out, "builder-work", *p.split("/"))

    def data(self, to=""):
        return os.path.join(self.out, "blackops", *to.strip("/").split("/")) if to else os.path.join(self.out, "blackops")

    def still(self):
        if self.running:
            raise ValueError("Stop the work first")

    def set_game(self, folder):
        self.still()
        g = game_in(os.path.expanduser(folder.strip().strip('"')))
        if not g:
            raise ValueError("The game is not there. Choose the folder Call of Duty Black Ops, the one with the folders main and zone in it")
        self.game = g
        self.look(); self.keep()

    def set_out(self, folder):
        self.still()
        d = os.path.abspath(os.path.expanduser(folder.strip().strip('"')))
        if os.path.basename(d) == "blackops" and os.path.isdir(os.path.join(d, "gfx")):
            d = os.path.dirname(d)
        if self.game and (os.path.normcase(d) + os.sep).startswith(os.path.normcase(self.game) + os.sep):
            raise ValueError("Choose a folder outside the game's own")
        self.out = d
        self.look(); self.keep()

    def set_sets(self, s):
        self.still()
        self.sets = [k for k in plan.SETS if k == "zombies" or (isinstance(s, list) and k in s)]
        self.look(); self.keep()

    # ---- the Photon App ID ----
    def has_id(self):
        try:
            with open(self.data("appid.txt"), encoding="utf-8", errors="replace") as f:
                return bool(APP_ID.fullmatch(f.read().strip()))
        except OSError:
            return False

    def set_id(self, text):
        t = text.strip()
        if t and not APP_ID.fullmatch(t):
            raise ValueError("That is not an App ID. It has 36 characters, like 01234567-89ab-cdef-0123-456789abcdef")
        os.makedirs(self.data(), exist_ok=True)
        with open(self.data("appid.txt"), "w", encoding="utf-8", newline="") as f:
            f.write(t + "\n" if t else "")

    # ---- the work ----
    def start(self):
        with self.lock:
            self.still()
            if not self.game:
                raise ValueError("Choose the game's folder first")
            self.look()
            if self.short:
                raise ValueError(self.what_is_short())
            todo = {j["id"]: j for j in self.all if "temp" not in j and j["id"] not in self.done}
            try:
                for d in ("gfx", "snd", "video", "game/main", "game/zone/Common", "game/zone/English"):
                    os.makedirs(self.data(d), exist_ok=True)
                os.makedirs(self.path("builder-log"), exist_ok=True)
                for d in ("build/kbz", "build/snd", "build/films", "bake"):
                    os.makedirs(self.work_in(d), exist_ok=True)
                shutil.copytree(lists(), self.work_in("bake/lists"), dirs_exist_ok=True)
                if not os.path.exists(self.data("appid.txt")):
                    self.set_id("")
            except OSError as e:
                raise ValueError("Cannot write there: %s" % (e.strerror or e))
            if todo:
                weight = {k: sum(j["weight"] for j in plan.jobs([k] if k == "zombies" else ["zombies", k], lambda p: True)) for k in self.sets}
                for k in weight:
                    weight[k] -= weight["zombies"] if k != "zombies" else 0
                share = sum(j["weight"] for j in todo.values()) / max(1, sum(weight.values()))
                room, need = shutil.disk_usage(self.out).free / 1e9, max(2, sum(plan.ROOM[k] for k in self.sets) * share)
                if room < need:
                    raise ValueError("Not enough room there: about %.0f GB are needed while it works, %.1f GB are free" % (need, room))
            by = {j["id"]: j for j in self.all}
            line = list(todo.values())   # what they need, as far as it is not lying there
            for j in line:
                for n in j["needs"]:
                    if n not in todo and not all(os.path.isfile(self.work_in(t)) for t in by[n]["temp"]):
                        todo[n] = by[n]; line.append(by[n])
            order = {j["id"]: i for i, j in enumerate(self.all)}
            queue = sorted(todo.values(), key=lambda j: order[j["id"]])
            self.running, self.halt, self.failed, self.said, self.began, self.did = True, False, [], "", time.time(), 0
            self.thread = threading.Thread(target=self.work, args=(queue,), daemon=True)
            self.thread.start()

    def what_is_short(self):
        if any("English" in n for n in self.short) and not os.path.isdir(self.in_game("zone/English")):
            return "This is not the English version of the game; the port needs that one. In Steam: Properties, Language, English"
        return "%d of the game's files are missing, for example %s. In Steam: Properties, Installed Files, Verify integrity" % (len(self.short), self.short[0])

    def archives(self):
        """Which archive holds which file, for the sounds."""
        with open(self.work_in("build/archives.txt"), "w", encoding="utf-8", newline="") as f:
            for a in sorted(glob.glob(os.path.join(glob.escape(os.path.join(self.game, "main")), "*.iwd"))):
                with zipfile.ZipFile(a) as z:
                    for i in z.infolist():
                        f.write("%s\t%d\t%s\n" % (os.path.basename(a), i.file_size, i.filename))

    def work(self, queue):
        try:
            self.archives()
            cores, room = max(2, (os.cpu_count() or 4) * 3 // 4), max(2.0, memory() * 0.6)
            waiting, ready, broken, busy = list(queue), set(), set(), {}
            ours = {j["id"] for j in queue}
            users = {}
            for j in queue:
                for n in j["needs"]:
                    users[n] = users.get(n, 0) + 1

            def go(j):
                ok = False
                try:
                    ok = self.one(j)
                finally:
                    with self.lock:
                        busy.pop(j["id"], None)
                        (ready if ok else broken).add(j["id"])
                        for n in j["needs"]:   # a level file laid open takes 200 MB: away with it after the last one that needs it
                            users[n] -= 1
                            if not users[n] and not self.halt and n.startswith("read:") and n not in broken:
                                for t in next(x for x in self.all if x["id"] == n)["temp"]:
                                    if os.path.exists(self.work_in(t)):
                                        os.remove(self.work_in(t))
                        self.lock.notify_all()
            with self.lock:
                while (waiting or busy) and not (self.halt and not busy):
                    started = False
                    if not self.halt:
                        for j in list(waiting):
                            if any(n in broken for n in j["needs"]):
                                waiting.remove(j); broken.add(j["id"]); self.failed.append(j["id"]) if "temp" not in j else None
                                started = True
                                continue
                            if any(n in ours and n not in ready for n in j["needs"]) or any(n in ours and n not in ready and n not in broken for n in j.get("after", ())):
                                continue
                            if busy and (sum(x["cpu"] for x in busy.values()) + j["cpu"] > cores or sum(x["mem"] for x in busy.values()) + j["mem"] > room):
                                continue
                            waiting.remove(j); busy[j["id"]] = j; started = True
                            threading.Thread(target=go, args=(j,), daemon=True).start()
                    if not started:
                        self.lock.wait(1)
            if self.halt:
                self.said = "Stopped. Start again to go on where it was."
            elif self.failed:
                self.said = "%d steps did not work. Start again to try them once more; what went wrong is in builder-log." % len(self.failed)
            else:
                shutil.rmtree(self.work_in(), ignore_errors=True)
                self.said = "Finished."
        except Exception as e:   # the page has to hear of it
            self.said = "It stopped: %s" % e
        finally:
            self.live.clear()
            self.running = False

    def call(self, what, args, env):
        """One program; returns whether it went well and the end of what it said."""
        exe = tool(what)
        if not exe:
            return False, what + " is missing"
        e = dict(os.environ, BO1_GAME=self.game)
        e.update({k: v.replace("{out}", self.data().replace("\\", "/")) for k, v in env.items() if k != "?"})
        p = subprocess.Popen(([] if WINDOWS else ["nice", "-n", "15"]) + [exe] + args, cwd=self.work_in(), env=e, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **QUIET)
        said = []
        reader = threading.Thread(target=lambda: said.append(p.stdout.read()), daemon=True)
        reader.start()
        while p.poll() is None:
            if self.halt:
                p.kill()
            time.sleep(0.03)
        reader.join(5)
        text = (said[0] if said else b"").decode("utf-8", "replace")
        return p.returncode == 0 or ("?" in env and not os.path.exists(self.work_in(env["?"]))), text[-3000:] + ("" if p.returncode == 0 else "\n[%s ended with %s]" % (what, p.returncode))

    def film(self, src, to):
        """A film with its sound: the PC's second track are the back speakers, laid over the first; the missions' films have the voices on a middle track of their own."""
        r = subprocess.run([tool("ffmpeg"), "-hide_banner", "-i", src], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **QUIET)
        n = len(re.findall(rb"Stream #0:\d+.*: Audio:", r.stdout))
        a = {0: "", 1: ";[0:a:0]anull[a]", 2: ";[0:a:0][0:a:1]amix=inputs=2:normalize=0,alimiter=limit=0.95[a]"}.get(n, ";[0:a:1]pan=stereo|c0=0.707*c0|c1=0.707*c0[c];[0:a:0][c][0:a:2]amix=inputs=3:normalize=0,alimiter=limit=0.95[a]")
        return self.call("ffmpeg", ["-nostdin", "-v", "error", "-y", "-i", src, "-filter_complex", "[0:v]scale=960:544:out_color_matrix=bt601,setsar=1[v]" + a, "-map", "[v]"] + (["-map", "[a]"] if a else []) + plan.X264
                         + ["-b:v", "3M", "-maxrate", "5M", "-bufsize", "5M", "-g", "30"] + (["-c:a", "aac", "-b:a", "160k", "-ar", "48000", "-ac", "2"] if a else []) + [to], {})

    def step(self, what, args, env):
        if what == "copy":
            shutil.copyfile(args[0], self.work_in(args[1]))
        elif what == "note":
            open(self.work_in(args[0]), "w").close()
        elif what == "language":   # the engine only wants to see that there is a language: the smallest file of the archive
            with zipfile.ZipFile(args[0]) as z, zipfile.ZipFile(self.work_in(args[1]), "w", zipfile.ZIP_DEFLATED) as o:
                n = min(z.infolist(), key=lambda i: i.file_size or 1 << 30)
                o.writestr(n.filename, z.read(n))
        elif what == "film":
            return self.film(*args)
        else:
            return self.call(what, args, env)
        return True, ""

    def one(self, j):
        name, began = j["id"].split(":")[-1].split("/")[-1], time.time()
        with self.lock:
            self.live[j["id"]] = (plan.KINDS[j["kind"]] + ": " if j["kind"] else "Reading: ") + os.path.splitext(name)[0]
        ok, tail = True, ""
        try:
            for src, _ in j["give"]:   # half a file of a run that was ended
                for f in glob.glob(os.path.join(glob.escape(self.work_in()), *src.split("/"))):
                    os.remove(f)
            for what, args, env in j["steps"]:
                ok, text = self.step(what, [a.replace("{game}", self.game.replace("\\", "/")) for a in args], env)
                tail += "$ %s %s\n%s\n" % (what, " ".join(args), text)
                if not ok or self.halt:
                    ok = False
                    break
            for src, to in j["give"] if ok else ():
                found = sorted(glob.glob(os.path.join(glob.escape(self.work_in()), *src.split("/")))) if "*" in src else [self.work_in(src)]
                if to.startswith("?") and not os.path.exists(found[0]):
                    continue
                place = self.work_in(to[1:]) if to[0] == "=" else self.data(to.lstrip("?"))
                if to.endswith("/"):
                    os.makedirs(place, exist_ok=True)
                for f in found:
                    if to[0] != "=" and not os.path.getsize(f):
                        raise OSError(f + " is empty")
                    os.replace(f, os.path.join(place, os.path.basename(f)) if to.endswith("/") else place)
        except (OSError, zipfile.BadZipFile) as e:
            ok = False; tail += "%s\n" % e
        with self.lock:
            self.live.pop(j["id"], None)
            if ok:
                self.did += j["weight"]
                if "temp" not in j:
                    self.done.add(j["id"])
                    with open(self.path("builder-log", "done.txt"), "a", encoding="utf-8") as f:
                        f.write(j["id"] + "\n")
                with open(self.path("builder-log", "times.txt"), "a", encoding="utf-8") as f:
                    f.write("%s\t%.1f\n" % (j["id"], time.time() - began))
            elif not self.halt:
                self.failed.append(j["id"])
                with open(self.path("builder-log", "problems.txt"), "a", encoding="utf-8") as f:
                    f.write("=== %s\n%s\n" % (j["id"], tail[-6000:]))
        return ok

    def stop(self):
        self.halt = True

    def state(self):
        with self.lock:
            want = [j for j in self.all if "temp" not in j]
            total, have = sum(j["weight"] for j in want), sum(j["weight"] for j in want if j["id"] in self.done)
            kinds = {k: [0, 0] for k in plan.KINDS.values()}
            for j in want:
                k = kinds[plan.KINDS[j["kind"]]]
                k[0] += j["id"] in self.done
                k[1] += 1
            spent, left = time.time() - self.began if self.running else 0, None
            if self.running and spent > 45 and self.did > 60:
                left = int((total - have) * spent / self.did)
            miss = [t for t in TOOLS if not tool(t)]
            return {"game": self.game, "short": self.what_is_short() if self.short else "", "other": len(self.other), "example": self.other[0] if self.other else "", "out": self.out, "sets": self.sets, "running": self.running, "stopping": self.running and self.halt, "said": self.said, "failed": len(self.failed),
                    "share": have / total, "left": left, "kinds": [[k, v[0], v[1]] for k, v in kinds.items()], "live": sorted(self.live.values()), "ready": have == total, "id": self.has_id(), "need": miss[0] + " is missing" if miss else ""}


def show(path):
    subprocess.Popen(["open", path]) if MAC else os.startfile(path) if WINDOWS else subprocess.Popen(["xdg-open", path])


def page(b, port):
    key = secrets.token_urlsafe(18)
    hosts = {"127.0.0.1:%d" % port, "localhost:%d" % port}

    class Page(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def out(self, code, body, kind="application/json"):
            body = body if isinstance(body, bytes) else body.encode()
            self.send_response(code)
            for k, v in (("Content-Type", kind + "; charset=utf-8"), ("Content-Length", str(len(body))), ("Cache-Control", "no-store"), ("X-Frame-Options", "DENY"), ("Referrer-Policy", "no-referrer")):
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.headers.get("Host") not in hosts:
                return self.out(403, "{}")
            if self.path == "/":
                with open(os.path.join(HERE, "page.html"), encoding="utf-8") as f:
                    return self.out(200, f.read().replace("%KEY%", key), "text/html")
            if self.path == "/state" and self.headers.get("X-Key") == key:
                return self.out(200, json.dumps(b.state()))
            self.out(404, "{}")

        def do_POST(self):
            if self.headers.get("Host") not in hosts or self.headers.get("X-Key") != key:
                return self.out(403, "{}")
            try:
                n = int(self.headers.get("Content-Length", 0))
                if n > 65536:
                    raise ValueError("Too long")
                q = json.loads(self.rfile.read(n) or b"{}")
                if self.path == "/game":
                    w = q.get("path") or pick_folder("Choose the folder Call of Duty Black Ops")
                    w and b.set_game(str(w))
                elif self.path == "/out":
                    w = q.get("path") or pick_folder("Choose where the data files go")
                    w and b.set_out(str(w))
                elif self.path == "/sets":
                    b.set_sets(q.get("sets"))
                elif self.path == "/id":
                    b.set_id(str(q.get("id", "")))
                elif self.path == "/start":
                    b.start()
                elif self.path == "/stop":
                    b.stop()
                elif self.path == "/show":
                    show(b.data() if os.path.isdir(b.data()) else b.out)
                elif self.path == "/quit":
                    b.stop()
                    threading.Timer(0.3, self.server.shutdown).start()   # after the answer
                else:
                    return self.out(404, "{}")
                self.out(200, "{}")
            except (ValueError, OSError) as e:
                self.out(400, json.dumps({"error": str(e)}))

    class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
        daemon_threads = True
        allow_reuse_address = not WINDOWS   # there it would let a second one in
    return Server(("127.0.0.1", port), Page)


def check():
    """Do all the programs start here? Without a game: each has a word to say when it is asked for nothing; the films' one makes a short film, the packer packs."""
    bad = 0
    with tempfile.TemporaryDirectory(prefix="blackops \u00e4 ") as d:   # a space and a letter that is not English: folders have them
        os.makedirs(os.path.join(d, "build"))
        import zlib, struct
        body = bytes(range(256)) * 1000
        body = struct.pack("<I", len(body)) + body[:32] + body
        with open(os.path.join(d, "a.ff"), "wb") as f:
            f.write(b"IWffu100" + struct.pack("<I", 473) + zlib.compress(body))
        for t in TOOLS:
            exe = tool(t)
            args = {"pack": [os.path.join(d, "a.ff"), os.path.join(d, "b.ff")], "ffmpeg": ["-v", "error", "-y", "-f", "lavfi", "-i", "testsrc=s=320x240:d=1", "-f", "lavfi", "-i", "sine=d=1", "-vf", "scale=960:544:out_color_matrix=bt601,setsar=1"] + plan.X264 + ["-c:a", "aac", os.path.join(d, "x.mp4")], "room": ["nothing"], "env": ["nothing", "x"]}.get(t, [])
            try:
                r = subprocess.run([exe or t] + args, cwd=d, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, **QUIET)
                ok = r.returncode in (0, 1) and (t not in ("pack", "ffmpeg") or r.returncode == 0 and os.path.getsize(os.path.join(d, {"pack": "b.ff", "ffmpeg": "x.mp4"}[t])) > 1000)
                say = "%s: %s, ended with %d %s" % (t, "works" if ok else "DOES NOT WORK", r.returncode, "" if ok else r.stdout.decode("utf-8", "replace")[-500:])
            except (OSError, subprocess.SubprocessError) as e:
                ok, say = False, "%s: DOES NOT WORK, %s" % (t, e)
            bad += not ok
            print(say, flush=True)
    r = subprocess.run([tool("ffmpeg") or "ffmpeg", "-hide_banner", "-codecs"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **QUIET).stdout
    for c in (b"binkvideo", b"binkaudio_dct", b"binkaudio_rdft", b"aac", b"libx264"):
        if c not in r:
            bad += 1; print("the films' program lacks", c.decode(), flush=True)
    print("%s %s: %s" % (NAME, VERSION, "everything works" if not bad else "%d things do not work" % bad), flush=True)
    return bad


def main():
    home = os.path.join(os.environ.get("APPDATA") or os.path.expanduser("~"), NAME) if WINDOWS else os.path.expanduser("~/Library/Application Support/" + NAME if MAC else "~/.config/blackops-vita-data-builder")
    p = argparse.ArgumentParser(description="Makes the Vita port's data files from your own PC copy of Call of Duty: Black Ops")
    p.add_argument("--home", default=home, help=argparse.SUPPRESS)
    p.add_argument("--game", help="the game's folder")
    p.add_argument("--out", help="where the data files go")
    p.add_argument("--sets", help="besides Zombies: mp, sp, both with a comma between, or none")
    p.add_argument("--go", action="store_true", help="make them now, without the page")
    p.add_argument("--check", nargs="?", const="-", help="do its programs run here? A file's name: the answer goes there too")
    p.add_argument("--page", type=int, default=47813, help="the page's port")
    p.add_argument("--no-browser", action="store_true")
    a = p.parse_args()
    if sys.stdout is None:   # a program with a window of its own has no place to print to
        sys.stdout = sys.stderr = open(a.check if a.check and a.check != "-" else os.devnull, "w", encoding="utf-8")
    if a.check:
        sys.exit(1 if check() else 0)
    where = "http://127.0.0.1:%d/" % a.page
    if not a.go:
        try:   # started twice: the one that runs shows its page
            with urllib.request.urlopen(where, timeout=3) as r:
                if b"<title>%s</title>" % NAME.encode() in r.read():
                    a.no_browser or webbrowser.open(where)
                    return
        except OSError:
            pass
    b = Builder(a.home)
    try:
        a.game and b.set_game(a.game)
        a.out and b.set_out(a.out)
        a.sets is not None and b.set_sets(a.sets.split(","))
        if a.go:
            b.start()
            while b.running:
                s = b.state()
                print("\r%3d%%  %s        " % (100 * s["share"], (s["live"] or [""])[0][:60]), end="", flush=True)
                time.sleep(1)
            print("\n" + b.said, flush=True)
            sys.exit(1 if b.failed or b.said != "Finished." else 0)
        web = page(b, a.page)
    except (ValueError, OSError) as e:
        print(e, flush=True)
        sys.exit(1)
    print("%s is at %s  Ctrl+C ends it." % (NAME, where), flush=True)
    if not a.no_browser:
        webbrowser.open(where)
    try:
        web.serve_forever()
    except KeyboardInterrupt:
        pass
    b.stop()
    if b.thread:
        b.thread.join(10)


if __name__ == "__main__":
    main()
