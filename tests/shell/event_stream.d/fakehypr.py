#!/usr/bin/python3 -I
# A fake Hyprland for tests/shell/event_stream_lost.sh (Python's standard library only): one output, no window, its request
# socket answering the JSON queries of Quickshell's Hyprland module, its event socket open to any number of subscribers. The
# shell's echo request (`dispatch hl.dsp.event("gfecho/1 <instance>.<n>")`, shell/platform/EventEcho.js) is served as MODE says:
#   alive     every echo is written to the subscribers (`custom>>gfecho/1 ...`), then answered "ok": Hyprland's own order;
#   deaf      the first echo as in alive; then the subscriber is dropped as Hyprland drops one whose queue overflowed (its
#             connection closed), and every later echo is answered "ok" and written to whoever subscribed since;
#   slow      the first echo as in alive; later ones are neither written nor answered (a compositor that is busy);
#   unproved  every echo is answered "ok", none is ever written (a Hyprland whose answer says nothing about the event);
#   latelua   as alive, but the `status` request (what tells Quickshell that this Hyprland speaks Lua) is answered only after
#             the shell's first echo came in the classic syntax (`dispatch event gfecho/1 ...`), which is answered with an
#             error as a Hyprland on a Lua configuration answers it: a "classic" line in the log for each.
# The log has one line per echo request ("echo <n>") and one per subscriber ("subscriber <count>").
# With STREAM ("<interval ms>:<count>:<line>[|<line>...]", each line an event as Hyprland writes it, `name>>data`) those lines
# are written together that many times, that far apart, from 6 s after the first subscriber came (a shell that starts on a busy
# machine listens by then), with a "stream" line in the log before the first (tests/shell/window_refresh_wait.sh). Every
# request for the monitors is a "request monitors" line.
#   fakehypr.py INSTANCE_DIR LOG MODE [STREAM]
import json, os, re, socket, sys, threading, time

base, log, mode = sys.argv[1], sys.argv[2], sys.argv[3]
stream = sys.argv[4].split(":", 2) if len(sys.argv) > 4 else None
lock = threading.Lock()
subscribers = []
echoes = [0]
classic_seen = threading.Event()
MON = [{"id": 0, "name": "OFF-1", "description": "Offscreen", "make": "", "model": "", "serial": "", "width": 1920, "height": 1080,
        "refreshRate": 60.0, "x": 0, "y": 0, "activeWorkspace": {"id": 1, "name": "1"}, "specialWorkspace": {"id": 0, "name": ""},
        "reserved": [0, 0, 0, 0], "scale": 1.0, "transform": 0, "focused": True, "dpmsStatus": True, "vrr": False,
        "disabled": False, "availableModes": ["1920x1080@60.00Hz"]}]
WS = [{"id": 1, "name": "1", "monitor": "OFF-1", "monitorID": 0, "windows": 0, "hasfullscreen": False, "lastwindow": "0x0",
       "lastwindowtitle": "", "ispersistent": False}]


def note(what):
    with lock, open(log, "a") as f:
        f.write(what + "\n")


def emit(text):
    with lock:
        for c in list(subscribers):
            try:
                c.sendall((text + "\n").encode())
            except OSError:
                subscribers.remove(c)


def drop_subscribers():
    with lock:
        for c in subscribers:
            try:
                c.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            c.close()
        del subscribers[:]


def echo(payload):
    """What to answer to the echo request, None for no answer at all."""
    echoes[0] += 1
    n = echoes[0]
    note("echo %d" % n)
    if mode == "unproved":
        return "ok"
    if n == 1 or mode in ("alive", "latelua"):
        emit("custom>>" + payload)
        if mode == "deaf":
            # The event has left; the subscriber is dropped a moment later, as a queue that overflows afterwards would do.
            threading.Timer(0.3, drop_subscribers).start()
        return "ok"
    if mode == "slow":
        return None
    emit("custom>>" + payload)
    return "ok"


def answer(req):
    r = req.strip()
    m = re.match(r'^dispatch hl\.dsp\.event\("(gfecho/1 \d+\.\d+)"\)$', r)
    if m:
        return echo(m.group(1))
    if mode == "latelua" and re.match(r"^dispatch event gfecho/1 \d+\.\d+$", r):
        note("classic")
        classic_seen.set()
        return "error: the dispatcher needs the Lua form"
    if "/" in r.split(" ")[0]:
        r = r.split("/", 1)[1]
    cmd = r.split(" ")[0]
    if cmd == "status":
        # What makes Quickshell speak Lua to Hyprland (Hyprland.usingLua), as in the session.
        if mode == "latelua":
            classic_seen.wait(20)
            time.sleep(0.3)
        return json.dumps({"configProvider": "lua"})
    if cmd == "monitors":
        note("request monitors")
        return json.dumps(MON)
    if cmd == "workspaces":
        return json.dumps(WS)
    if cmd == "activeworkspace":
        return json.dumps(WS[0])
    if cmd == "clients":
        return "[]"
    if cmd == "activewindow":
        return "{}"
    if cmd in ("devices", "layers", "binds", "globalshortcuts", "instances", "configerrors"):
        return "[]" if cmd != "devices" else json.dumps({"mice": [], "keyboards": [], "tablets": [], "touch": [], "switches": []})
    if cmd == "getoption":
        return json.dumps({"option": r[10:], "int": 0, "set": False})
    return "ok"


def serve_one(c):
    try:
        c.settimeout(2)
        reply = answer(c.recv(65536).decode(errors="replace"))
        if reply is None:
            # Busy: the request stays unanswered for longer than the shell waits.
            time.sleep(30)
        else:
            c.sendall(reply.encode())
    except OSError:
        pass
    finally:
        c.close()


def serve_requests():
    s = socket.socket(socket.AF_UNIX)
    s.bind(os.path.join(base, ".socket.sock"))
    s.listen(64)
    while True:
        c, _ = s.accept()
        threading.Thread(target=serve_one, args=(c,), daemon=True).start()


def serve_stream():
    time.sleep(6)
    note("stream")
    for _ in range(int(stream[1])):
        emit(stream[2].replace("|", "\n"))
        time.sleep(int(stream[0]) / 1000.0)


def serve_events():
    s = socket.socket(socket.AF_UNIX)
    s.bind(os.path.join(base, ".socket2.sock"))
    s.listen(4)
    count = 0
    while True:
        c, _ = s.accept()
        count += 1
        with lock:
            subscribers.append(c)
        note("subscriber %d" % count)
        if count == 1 and stream:
            threading.Thread(target=serve_stream, daemon=True).start()


threading.Thread(target=serve_events, daemon=True).start()
serve_requests()
