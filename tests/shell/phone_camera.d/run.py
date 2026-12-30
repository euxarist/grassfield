#!/usr/bin/env python3
"""The phone as a camera in the shell (tests/shell/phone_camera.sh): this process stands for the person, the phone, and grassfield-connect.

The shell is its own code, with shell.qml replaced by stage.qml. What it shows comes back as "SEEN {json}" lines. With SHOTS=folder it leaves
pictures of the panel there (GRASSFIELD_LANG for the language, APPEARANCE light or dark, WALL for a firewall's answer).
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "connect_link.d"))
from run import LAPTOP, Service, check, device, failures  # noqa: E402

PHONE = "c" * 32
TOKEN = "Abc-_012" * 4


def rows():
    """A code as qrencode draws one, or a square like it."""
    try:
        text = subprocess.run(["qrencode", "-t", "ASCII", "-m", "4", "-l", "L", "-o", "-"], input=f"https://192.168.1.20:1764/{TOKEN}", capture_output=True, text=True).stdout
        return ["".join("1" if line[i] == "#" else "0" for i in range(0, len(line), 2)) for line in text.splitlines()]
    except FileNotFoundError:
        return ["".join("1" if 4 <= x < 33 and 4 <= y < 33 and (x * y) % 3 else "0" for x in range(37)) for y in range(37)]


def main():
    work = ROOT / ".dev"
    work.mkdir(exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="phone-camera-", dir=work))
    shots = os.environ.get("SHOTS", "")
    qs = None
    try:
        for name in ("runtime", "home", "state", "config", "cfg", "fake"):
            (tmp / name).mkdir(mode=0o700)
        for entry in (ROOT / "shell").iterdir():
            if entry.name != "shell.qml":
                (tmp / "cfg" / entry.name).symlink_to(entry)
        shutil.copy(HERE / "stage.qml", tmp / "cfg/shell.qml")
        fake = tmp / "fake"
        for name in ("do", "say", "program"):
            (fake / name).touch()
        (tmp / "screens.json").write_text(json.dumps({"screens": [{"name": "OFF-1", "x": 0, "y": 0, "width": 1366, "height": 768, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}]}))
        folder = tmp / "runtime/connect"
        wall = os.environ.get("WALL", "")
        env = {"PATH": os.environ["PATH"], "HOME": str(tmp / "home"), "XDG_RUNTIME_DIR": str(tmp / "runtime"), "GRASSFIELD_DEV": "1",
               "XDG_DATA_HOME": str(tmp / "home/.local/share"), "XDG_DATA_DIRS": "/usr/share", "QS_NO_RELOAD_POPUP": "1",
               "GRASSFIELD_STATE_HOME": str(tmp / "state"), "GRASSFIELD_CONFIG_HOME": str(tmp / "config"),
               "GRASSFIELD_CONNECT_SOCKET": str(folder / "connect.sock"), "PHONE_FAKE": str(fake), "GRASSFIELD_PHONE_CAMERA": str(HERE / "program.py"),
               "GRASSFIELD_PHONE_CAMERA_WALL": wall, "GRASSFIELD_OPEN_POLICY": str(HERE / "opens.py"),
               "QT_QPA_PLATFORM": f"offscreen:configfile={tmp}/screens.json", "QML_IMPORT_PATH": f"{ROOT}/ui:{ROOT}/.dev/build/qml",
               "GRASSFIELD_TRANSLATIONS_DIR": os.environ.get("GRASSFIELD_TRANSLATIONS_DIR", f"{ROOT}/.dev/translations"), "GRASSFIELD_LANG": os.environ.get("GRASSFIELD_LANG", "en")}
        qs = subprocess.Popen(["qs", "-p", str(tmp / "cfg"), "--no-color"], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        log, states = [], []

        def follow():
            for line in qs.stdout:
                log.append(line)
                if "SEEN " in line:
                    states.append(json.loads(line.split("SEEN ", 1)[1]))

        threading.Thread(target=follow, daemon=True).start()

        def seen(name, wanted, seconds=10):
            end = time.monotonic() + seconds
            while time.monotonic() < end:
                if states and wanted(states[-1]):
                    check(name, True)
                    return states[-1]
                time.sleep(0.02)
            check(name, False, states[-1] if states else "".join(log[-20:]))
            return states[-1] if states else {}

        def do(*what):
            with open(fake / "do", "a") as out:
                out.write(json.dumps(what) + "\n")

        def say(**line):
            with open(fake / "say", "a") as out:
                out.write(json.dumps(line) + "\n")

        def program():
            return (fake / "program").read_text().split("\n")[:-1]

        def shot(name):
            if shots:
                time.sleep(0.5)
                do("shot", f"{shots}/{name}.png", 1)
                time.sleep(0.5)

        def waiting(**more):
            say(**{"state": "waiting", "port": 1764, "camera": "Phone Camera", "seconds": 300,
                   "codes": [{"address": f"https://192.168.1.20:1764/{TOKEN}", "wireless": True, "fingerprint": "3F:A2:5C:01", "rows": rows()}]} | more)

        english = env["GRASSFIELD_LANG"] == "en"
        disconnect, done = ("Disconnect", "Done") if english else ("Déconnecter", "Terminé")
        seen("the shell starts, and no program with it", lambda s: s["phase"] == "" and not s["running"], 30)
        check("nothing was started", program() == [], program())
        if os.environ.get("APPEARANCE"):
            do("dark", os.environ["APPEARANCE"] == "dark")
        if wall:
            do("open", "camera")
            seen("the firewall is closed: said, with nothing started", lambda s: s["phase"] == "closed" and s["panel"])
            shot("closed")
            check("no program", program() == [], program())
            return
        end = time.monotonic() + 10
        while not folder.is_dir() and time.monotonic() < end:
            time.sleep(0.02)
        time.sleep(0.5)
        service = Service(folder)
        service.start()
        service.asked()  # hello
        service.asked()  # lock
        service.state(device(LAPTOP, "Study", "desktop", can=["files"]), device(PHONE, "Pixel 9", can=["files"]))
        seen("the devices", lambda s: s["devices"] == 2)

        do("open", "camera")
        seen("the panel, while the program starts", lambda s: s["phase"] == "starting" and s["panel"] and s["running"])
        waiting()
        now = seen("the code", lambda s: s["phase"] == "waiting" and len(s["words"]) > 5)
        if english:
            check("the warning is said before it comes", any("does not know this computer" in w and "iPhone" in w and "Android" in w for w in now["words"]), now["words"])
            check("what the apps will see", any("“Phone Camera”" in w for w in now["words"]), now["words"])
            check("only the phone is offered, not the computer", [b for b in now["buttons"] if "Open on" in b] == ["Open on “Pixel 9”"], now["buttons"])
        check("it fits a 768 display", now["height"] <= 700, now["height"])
        check("not in the menu bar while its panel is there", now["entry"] is None, now["entry"])
        shot("camera")
        do("key", 0x01000000)  # Esc
        seen("closed before a phone came: it ends", lambda s: not s["panel"] and s["phase"] == "" and not s["running"])
        check("asked to by its input", program()[-1] == "end", program())

        do("open", "camera")
        seen("again", lambda s: s["phase"] == "starting" and s["running"])
        waiting(camera="", setup="another command",
                codes=[{"address": f"https://{host}:1764/{TOKEN}", "wireless": wifi, "fingerprint": mark, "rows": rows()} for host, wifi, mark in (("192.168.1.20", True, "3F:A2:5C:01"), ("10.0.0.4", False, "77:00:10:0F"))])
        now = seen("without the module: the command, the shell's own", lambda s: any(re.fullmatch(r"sudo pacman -S --needed [a-z0-9 -]+ && sudo cp -r /usr/share/grassfield/phone-camera/etc / && sudo modprobe v4l2loopback", w) for w in s["words"]))
        check("nothing of what the program says is a command", not any("another command" in w for w in now["words"]), now["words"])
        check("the certificate of this address", any("3F:A2:5C:01" in w for w in now["words"]) and not any("77:00:10:0F" in w for w in now["words"]), now["words"])
        check("it still fits", now["height"] <= 700, now["height"])
        shot("camera-setup")
        do("click", next((b for b in now["buttons"] if "Pixel 9" in b), ""))
        ask = service.asked()
        check("the page goes to the paired phone", ask is not None and ask["type"] == "page" and ask["device"] == PHONE and ask["url"].endswith(TOKEN), ask)
        do("key", 0x01000000)
        seen("sent: it waits without its panel, and In Progress says so", lambda s: not s["panel"] and s["phase"] == "waiting" and s["entry"] is not None and s["entry"][0] == "camera")
        say(state="joined", phone="android")
        say(state="camera", camera="live", name="Phone Camera", everywhere=True)
        now = seen("the camera is on", lambda s: s["live"] == "live" and s["entry"] is not None and s["entry"][2] == "Phone Camera")
        check("one entry", now["entries"] == 1, now["entries"])
        do("open", "camera")
        seen("asked again, it goes on: the panel comes back", lambda s: s["panel"] and s["live"] == "live" and disconnect in s["buttons"])
        shot("live")
        do("click", done)
        seen("Done leaves it on", lambda s: not s["panel"] and s["live"] == "live")
        do("stop")
        seen("Stop in the menu bar ends it", lambda s: s["phase"] == "" and not s["running"] and s["entry"] is None and s["entries"] == 0)

        do("open", "documents")
        seen("documents", lambda s: s["phase"] == "starting" and s["running"])
        check("the program knows it, and the folder", program()[-1].startswith("start documents ") and program()[-1].endswith(f" {tmp}/home/Downloads"), program())
        waiting()
        seen("its code", lambda s: s["phase"] == "waiting")
        shot("documents")
        say(state="joined", phone="iphone")
        say(state="pages", pages=2)
        seen("the pages", lambda s: any(re.search(r"^2 ", w) for w in s["words"]))
        say(state="written", files=["/etc/passwd", "../Scan 2026-12-30 09.05.07.pdf"])
        say(state="written", files=["Scan 2026-12-30 09.05.07.pdf"])
        say(state="pages", pages=0)
        seen("the file, told once", lambda s: [t[1:] for t in s["told"]] == [["Scan 2026-12-30 09.05.07.pdf", 1]] and any("Scan 2026-12-30 09.05.07.pdf" in w for w in s["words"]))
        shot("saved")
        # "Open" on its notice: the document, and not where a link by its name leads.
        document, opened = tmp / "home/Downloads/Scan 2026-12-30 09.05.07.pdf", fake / "opened"
        document.parent.mkdir(parents=True, exist_ok=True)
        document.symlink_to("/etc/passwd")
        do("notice", states[-1]["told"][0][0])
        time.sleep(1)
        check("not through a link", not opened.exists(), opened.read_text() if opened.exists() else "")
        document.unlink()
        document.write_bytes(b"%PDF-")
        do("notice", states[-1]["told"][0][0])
        end = time.monotonic() + 5
        while not opened.exists() and time.monotonic() < end:
            time.sleep(0.02)
        check("the document is opened", opened.exists() and opened.read_text() == f"{document}\n", opened.read_text() if opened.exists() else "")
        say(state="ended", why="left")
        seen("the phone left; the panel still says where the file is", lambda s: s["phase"] == "ended" and any(".pdf" in w for w in s["words"]) and not s["running"])

        do("key", 0x01000000)
        do("open", "camera")
        seen("a new start", lambda s: s["phase"] == "starting" and s["running"])
        waiting()
        say(state="joined", phone="android")
        say(state="camera", camera="live", name="Phone Camera", everywhere=True)
        seen("live again", lambda s: s["live"] == "live")
        do("key", 0x01000000)
        seen("the panel closes, the camera goes on", lambda s: not s["panel"] and s["live"] == "live")
        say(state="ended", why="silent")
        seen("lost while nobody looks: told", lambda s: len(s["told"]) == 2 and s["phase"] == "ended" and s["entry"] is None)
        do("notice", next(t[0] for t in states[-1]["told"] if t[2] == 0))
        seen("a click on that notice starts again", lambda s: s["phase"] == "starting" and s["running"])
        waiting()
        say(state="joined", phone="android")
        say(state="camera", camera="live", name="Phone Camera", everywhere=True)
        seen("live", lambda s: s["live"] == "live")
        do("lock", True)
        seen("the lock ends it", lambda s: s["locked"] and s["phase"] == "" and not s["running"] and s["entry"] is None)
        count = len(program())
        do("open", "camera")
        time.sleep(1)
        check("and nothing starts while it is locked", len(program()) == count and not states[-1]["panel"], (program(), states[-1]))
        do("lock", False)
        do("open", "camera")
        seen("one that says it ends, and stays", lambda s: s["phase"] == "starting" and s["running"])
        say(state="ended", why="broken", stays=True)
        seen("is made to go", lambda s: s["phase"] == "ended" and not s["running"], 6)
        do("quit")
        warnings = [line for line in log if re.search(r"PhoneCamera\w*\.(qml|js)", line) and "SEEN" not in line]
        check("no warning of its files", warnings == [], warnings[:5])
        service.stop()
    finally:
        if qs is not None:
            qs.terminate()
            qs.wait(10)
        shutil.rmtree(tmp, ignore_errors=True)
        for failure in failures:
            print("FAIL", failure[:1500])
        print("phone_camera:", "ok" if not failures else f"{len(failures)} failed")
    sys.exit(1 if failures else 0)


main()
