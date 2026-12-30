"""One file to start: pack.py, after build.sh. blackops-data-builder.exe on Windows, .dmg on a Mac. Needs PyInstaller."""
import os, shutil, subprocess, sys
D = os.path.dirname(os.path.abspath(__file__)); B = os.path.join(D, "build"); WIN = os.name == "nt"; N = "blackops-data-builder"; V = "1.0"
OUT, PI = os.path.join(B, "out"), os.path.join(B, "pi")
for d in (OUT, PI):
    shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
run = lambda *a: subprocess.run(a, check=True)
A = [sys.executable, "-m", "PyInstaller", "--noconfirm", "--log-level", "WARN", "--windowed", "--name", N, "--workpath", PI, "--specpath", PI, "--paths", D, "--hidden-import", "plan"]
for f in ("page.html", "files.txt"):
    A += ["--add-data", os.path.join(D, f) + os.pathsep + "."]
A += ["--add-data", os.path.join(D, "..", "bake", "lists") + os.pathsep + "lists"]
for f in os.listdir(os.path.join(B, "bin")):
    A += ["--add-binary", os.path.join(B, "bin", f) + os.pathsep + "."]
if WIN:
    A += ["--onefile", "--icon", os.path.join(D, "icon.ico"), "--add-data", os.path.join(B, "ffmpeg", "ffmpeg-license.txt") + os.pathsep + ".", "--distpath", OUT, os.path.join(D, "app.py")]
    run(*A)
else:
    I = os.path.join(B, "icon.iconset"); shutil.rmtree(I, ignore_errors=True); os.makedirs(I)
    for n in (16, 32, 128, 256, 512):
        for k in (1, 2):
            subprocess.run(["sips", "-s", "format", "png", "-z", str(n * k), str(n * k), os.path.join(D, "icon.png"), "--out", os.path.join(I, "icon_%dx%d%s.png" % (n, n, "@2x" if k == 2 else ""))], check=True, stdout=subprocess.DEVNULL)
    run("iconutil", "-c", "icns", I, "-o", os.path.join(B, "icon.icns"))
    T = os.path.join(B, "dmg"); shutil.rmtree(T, ignore_errors=True)
    run(*A, "--add-binary", "/opt/homebrew/bin/ffmpeg:.", "--icon", os.path.join(B, "icon.icns"), "--osx-bundle-identifier", "local.blackopsvita.databuilder", "--distpath", T, os.path.join(D, "app.py"))
    shutil.rmtree(os.path.join(T, N), ignore_errors=True); app = os.path.join(T, N + ".app"); P = os.path.join(app, "Contents", "Info.plist")
    need = sorted((l.split()[1] for f in ("/opt/homebrew/bin/ffmpeg", sys.executable, os.path.join(B, "bin", "bake")) for l in subprocess.run(["vtool", "-show-build", os.path.realpath(f)], capture_output=True, text=True).stdout.splitlines() if "minos" in l), key=lambda v: [int(x) for x in v.split(".")])[-1]
    for k, t, v in (("LSUIElement", "bool", "true"), ("CFBundleShortVersionString", "string", V), ("CFBundleVersion", "string", V), ("LSMinimumSystemVersion", "string", need)):
        subprocess.run(["/usr/libexec/PlistBuddy", "-c", "Delete :" + k, P], stderr=subprocess.DEVNULL); run("/usr/libexec/PlistBuddy", "-c", "Add :%s %s %s" % (k, t, v), P)
    run("codesign", "--force", "--deep", "--sign", "-", app); run("codesign", "--verify", "--deep", "--strict", app)
    import glob
    shutil.copy(glob.glob("/opt/homebrew/opt/ffmpeg/COPYING.GPLv3")[0], os.path.join(T, "ffmpeg-license.txt")); os.symlink("/Applications", os.path.join(T, "Applications"))
    run("hdiutil", "create", "-quiet", "-volname", "Black Ops Vita Data Builder", "-srcfolder", T, "-format", "UDZO", "-ov", os.path.join(OUT, N + ".dmg")); print("needs macOS", need)
print(*("%s %.1f MB" % (f, os.path.getsize(os.path.join(OUT, f)) / 1e6) for f in os.listdir(OUT)))
