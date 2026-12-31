#!/usr/bin/python3 -I
"""A pretend cast-helper (protocol 9: one JSON object a line, both ways) for tests/shell/wireless_display.sh. What a receiver does is in its id.
CAST_LOG gets one line for its start ("run PID"), for each request, and for its end ("end"); a crash writes none."""
import json
import os
import signal
import sys
import threading
import time

LOG = os.environ["CAST_LOG"]
DEVICES = [
    {"id": "good", "name": "Living Room", "model": "Chromecast", "protocol": "chromecast", "protocols": ["chromecast"]},
    {"id": "twin-0a1b", "name": "Twin", "model": "TV", "protocol": "chromecast"},
    {"id": "twin-9c8d", "name": "Twin", "model": "TV", "protocol": "chromecast"},
    {"id": "sonos", "name": "Kitchen", "model": "One", "protocol": "sonos", "protocols": ["sonos"]},
] + [{"id": i, "name": n, "model": "TV", "protocol": "chromecast"} for i, n in (
    ("refuses", "Refuses"), ("unshared", "Unshared"), ("vanishes", "Vanishes"), ("ends", "Ends"), ("crashes", "Crashes"), ("silent", "Silent"),
    ("stuck", "Stuck"), ("needs", "Needs"), ("floods", "Floods"), ("endless", "Endless"))] + [
    {"id": "far", "name": "Far", "model": "Apple TV", "protocol": "airplay"},
    {"id": "asks", "name": "Bedroom <b>TV</b>", "model": "Apple TV", "protocol": "airplay", "protocols": ["airplay"]},
]
lock = threading.RLock()
found, session, tries, ignoring = [], None, 0, False


def log(line):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(line + "\n")


def say(o):
    with lock:
        sys.stdout.write(json.dumps(o) + "\n")
        sys.stdout.flush()


def state():
    say({"event": "state", "protocol": 9, "devices": found, "session": session, "client": "", "clients": 1})


def phase(p, **more):
    global session
    session = None if p is None else dict({"phase": p, "device": "x"}, **more)
    state()


def end(*_):
    if not ignoring:
        log("end")
        os._exit(0)


def run(device):
    global ignoring
    if device == "silent":
        return
    phase("starting")
    time.sleep(0.05)
    if device == "needs":
        say({"event": "error", "code": "missingDependency", "message": "x", "missing": ["gst-plugin-va"]})
        phase(None)
    elif device == "refuses":
        say({"event": "error", "code": "launchRefused", "message": "the receiver said no"})
        phase(None)
    elif device == "far":
        say({"event": "error", "code": "airplayFailed", "message": "x"})
        phase(None)
    elif device == "unshared":
        phase("authorizing")
        phase(None)
        say({"event": "error", "code": "portalDenied", "message": "x"})
    elif device == "asks":
        phase("pairing", credential="pin")
    else:
        phase("authorizing")
        time.sleep(0.05)
        phase("casting")
        if device == "vanishes":
            time.sleep(0.3)
            say({"event": "error", "code": "deviceLost", "message": "x"})
            phase(None)
        elif device == "ends":
            time.sleep(0.3)
            phase(None)
        elif device == "crashes":
            time.sleep(0.3)
            os._exit(1)
        elif device == "stuck":
            ignoring = True
        elif device == "floods":
            ignoring = True
            with lock:
                while True:
                    sys.stdout.write('{"event": "state", "devices": []}\n' * 500)
                    sys.stdout.flush()
        elif device == "endless":
            ignoring = True
            with lock:
                while True:
                    sys.stdout.write("x" * 1000)
                    sys.stdout.flush()
                    time.sleep(0.001)


signal.signal(signal.SIGTERM, end)
log("run %d" % os.getpid())
state()
for line in sys.stdin:
    m = json.loads(line)
    log(line.strip())
    if m["cmd"] == "discover":
        found = DEVICES if m["on"] else []
        state()
    elif m["cmd"] == "start":
        threading.Thread(target=run, args=(m["device"],), daemon=True).start()
    elif m["cmd"] == "pair":
        if m["pin"] == "1234":
            phase("starting")
            say({"event": "warning", "code": "airplaySound", "message": "x"})
            phase("casting", protocol="airplay")
        else:
            phase("starting")
            phase("pairing", credential="pin")
    elif m["cmd"] == "stop" and not ignoring:
        time.sleep(0.05)
        phase(None)
while ignoring:
    time.sleep(1)
end()
