"""Tries a data builder through its page, as a person would: try.py <home> <game or -> <out> <seconds> <program...>. Without a game: only that the page works and refuses what is wrong. Ends the program."""
import json, os, re, subprocess, sys, time, urllib.error, urllib.request
home, game, out, limit, prog = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5:]
port = os.environ.get("TRY_PORT", "47823"); base = "http://127.0.0.1:" + port; W = os.environ.get("TRY_DRIVE", ""); bad = []
t0 = time.time(); p = subprocess.Popen(prog + ["--home", W + home, "--page", port, "--no-browser"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
while True:
    try: html = urllib.request.urlopen(base + "/", timeout=3).read().decode(); break
    except OSError:
        if time.time() - t0 > 120: sys.exit("the page never came")
        time.sleep(0.3)
print("page after %.1f s" % (time.time() - t0)); key = re.search(r'KEY="([^"]+)"', html)[1]
def call(path, body=None):
    r = urllib.request.Request(base + path, None if body is None else json.dumps(body).encode(), {"X-Key": key})
    try: return json.load(urllib.request.urlopen(r, timeout=60))
    except urllib.error.HTTPError as e: return json.load(e)
def expect(what, answer, error):
    ok = ("error" in answer) == error; print("ok   " if ok else "WRONG", what, answer, flush=True); ok or bad.append(what)
try: urllib.request.urlopen(base + "/state"); expect("state without the key", {}, True)
except urllib.error.HTTPError as e: expect("state without the key", {"error": e.code}, True)
expect("a folder without the game", call("/game", {"path": W + home}), True); expect("no App ID", call("/id", {"id": "hello"}), True)
expect("out", call("/out", {"path": W + out}), False); expect("App ID", call("/id", {"id": "00000000-0000-0000-0000-000000000000"}), False)
s = call("/state"); print("programs:", s["need"] or "all there"); s["id"] or bad.append("App ID not kept"); s["need"] and bad.append(s["need"]); expect("App ID taken away", call("/id", {"id": ""}), False)
if game == "-":
    expect("start without a game", call("/start", {}), True)
else:
    expect("game", call("/game", {"path": W + game}), False); expect("out inside the game", call("/out", {"path": W + game + "/main"}), True); expect("parts", call("/sets", {"sets": os.environ.get("TRY_SETS", "").split(",")}), False)
    s = call("/state"); print("short:", s["short"] or "nothing", "| other versions:", s["other"]); expect("start", call("/start", {}), False)
    if "TRY_STOP" in os.environ:
        time.sleep(int(os.environ["TRY_STOP"])); expect("folder while working", call("/out", {"path": W + home}), True); expect("stop", call("/stop", {}), False)
        while call("/state")["running"]: time.sleep(0.3)
        s = call("/state"); print("stopped at %d%%: %s" % (100 * s["share"], s["said"])); expect("go on", call("/start", {}), False)
    while time.time() - t0 < limit:
        s = call("/state")
        if not s["running"]: break
        time.sleep(1)
    print("%.0f s: %d%% %s failed %d ready %s left %s %s" % (time.time() - t0, 100 * s["share"], s["said"], s["failed"], s["ready"], s["left"], s["kinds"])); s["ready"] or bad.append("not ready")
call("/quit", {}); print("ended with", p.wait(60)); print("WRONG: " + "; ".join(bad) if bad else "all as it should be"); sys.exit(bool(bad))
