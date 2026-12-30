#!/usr/bin/env python3
"""A pretend phone (tests/integration/phone_camera.sh) for the real grassfield-phone-camera on the loopback: what a good one does, what others try,
and how many pictures a second reach the camera, and how late.

phone.py PROGRAM LOOPBACK.so [--measure SECONDS [FOLDER]]   (FOLDER: JPEGs of 1280 x 720 in place of the plain ones made here)
"""
import json
import mmap
import os
import re
import socket
import ssl
import statistics
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PICTURE = 1280 * 720 * 2
failures = []


def check(what, good, seen=""):
    print(f"  {'PASS' if good else 'FAIL'} {what}" + ("" if good else f": {seen!r}"[:400]), flush=True)
    if not good:
        failures.append(what)


# ---- pictures: a grey JPEG whose first row of blocks says a number, each block one colour ----

def segment(marker, body):
    return bytes([0xFF, marker]) + struct.pack(">H", len(body) + 2) + body


def row(levels):
    """A row of 160 blocks, of these levels (0 to 255): only their mean (DC), as differences."""
    bits, last = [], 0
    for level in levels:
        value = level - 128
        diff, last = value - last, value
        size = abs(diff).bit_length()
        bits.append(f"{size:04b}")
        if size:
            bits.append(f"{diff if diff > 0 else diff + (1 << size) - 1:0{size}b}")
        bits.append("0")
    text = "".join(bits)
    text += "1" * (-len(text) % 8)
    return int(text, 2).to_bytes(len(text) // 8, "big").replace(b"\xff", b"\xff\x00")


def jpeg(number, width=1280, height=720, level=200):
    head = b"\xff\xd8" + segment(0xDB, b"\x00" + bytes([8] * 64)) + segment(0xC0, struct.pack(">BHHBBBB", 8, height, width, 1, 1, 0x11, 0))
    head += segment(0xC4, b"\x00" + bytes([0, 0, 0, 12] + [0] * 12) + bytes(range(12))) + segment(0xC4, b"\x10" + bytes([1] + [0] * 15) + b"\x00")
    blocks = width // 8
    head += segment(0xDD, struct.pack(">H", blocks)) + segment(0xDA, bytes([1, 1, 0, 0, 63, 0]))
    first = row([235 if number >> (i // (blocks // 16)) & 1 else 20 for i in range(blocks)])
    rest = row([level] * blocks)
    out = [first]
    for i in range(height // 8 - 1):
        out += [bytes([0xFF, 0xD0 + i % 8]), rest]
    return head + b"".join(out) + b"\xff\xd9"


def number_of(picture):
    """The number that the first row of a camera's picture says."""
    return sum(1 << i for i in range(16) if picture[(4 * 1280 + 80 * i + 40) * 2] > 128)


# ---- the program ----

class Program:
    def __init__(self, tmp, binary, use, loopback="", shown="", address="127.0.0.1"):
        env = {"PATH": "/usr/bin:/bin", "HOME": str(tmp / "home"), "GRASSFIELD_DEV": "1", "GRASSFIELD_STATE_HOME": str(tmp / "state"), "LANG": "C.UTF-8",
               "XDG_RUNTIME_DIR": str(tmp), "GRASSFIELD_PHONE_CAMERA_PAGE": str(ROOT / "apps/phone-camera/page/index.html"), "GRASSFIELD_PHONE_CAMERA_DEVICES": str(tmp / "sys"),
               "GRASSFIELD_PHONE_CAMERA_ADDRESS": address}
        for name in ("ASAN_OPTIONS", "GRASSFIELD_TEST_PIPEWIRE"):
            if name in os.environ:
                env[name] = os.environ[name]
        if loopback:
            env |= {"LD_PRELOAD": loopback, "GRASSFIELD_TEST_LOOPBACK": shown}
        (tmp / "home/Downloads").mkdir(parents=True, exist_ok=True)
        self.errors = open(tmp / "errors", "ab")
        self.process = subprocess.Popen([binary, use, "Scan", str(tmp / "home/Downloads")], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.errors, env=env)
        self.said = []
        threading.Thread(target=self.read, daemon=True).start()
        first = self.wait(lambda o: o["state"] in ("waiting", "ended"), 20)
        self.codes = first.get("codes", [])
        self.host, port, self.token = re.match(r"https://([0-9.]+):([0-9]+)/(.*)", self.codes[0]["address"]).groups() if self.codes else ("", "0", "")
        self.port = int(port)

    def read(self):
        for line in self.process.stdout:
            self.said.append(json.loads(line))

    def wait(self, what, seconds=5):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            for o in list(self.said):
                if what(o):
                    return o
            time.sleep(0.01)
        return {}

    def end(self):
        self.process.stdin.close()
        try:
            return self.process.wait(5)
        except subprocess.TimeoutExpired:
            self.process.kill()
            return "killed"


class Phone:
    def __init__(self, program, source="127.0.0.1"):
        self.program, self.source, self.session, self.link = program, source, "", None

    def connect(self):
        context = ssl.create_default_context()
        context.check_hostname = False
        context.verify_mode = ssl.CERT_NONE  # as a person who went past the warning
        raw = socket.create_connection((self.program.host, self.program.port), 10, (self.source, 0))
        raw.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.link = context.wrap_socket(raw)

    def raw(self, data):
        """What comes back for `data`, to the end of the connection."""
        self.connect()
        out = b""
        try:
            self.link.sendall(data)
            while part := self.link.recv(65536):
                out += part
        except OSError:
            pass
        self.link.close()
        self.link = None
        return out

    def ask(self, word, body=None, kind="", sequence=None, path=None, get=False):
        """(status, headers, body); (0, {}, b"") when there was no answer."""
        head = [f"{'GET' if get else 'POST'} {path or '/' + self.program.token + ('/' + word if word else '')} HTTP/1.1", f"Host: {self.program.host}:{self.program.port}",
                "User-Agent: Mozilla/5.0 (Linux; Android 15; Pretend)"]
        if not get:
            head.append(f"Content-Length: {len(body or b'')}")
        if self.session:
            head.append(f"X-Session: {self.session}")
        if kind:
            head.append(f"Content-Type: {kind}")
        if sequence is not None:
            head.append(f"X-Sequence: {sequence}")
        try:
            if self.link is None:
                self.connect()
            self.link.sendall("\r\n".join(head).encode() + b"\r\n\r\n" + (body or b""))
            data = b""
            while b"\r\n\r\n" not in data:
                part = self.link.recv(65536)
                if not part:
                    raise OSError("closed")
                data += part
            top, data = data.split(b"\r\n\r\n", 1)
            lines = top.decode().split("\r\n")
            headers = {k.lower(): v for k, v in (line.split(": ", 1) for line in lines[1:])}
            while len(data) < int(headers.get("content-length", 0)):
                data += self.link.recv(65536)
            if headers.get("connection") == "close":
                self.link.close()
                self.link = None
            return int(lines[0].split()[1]), headers, data
        except OSError:
            self.link = None
            return 0, {}, b""

    def join(self):
        status, _, body = self.ask("join")
        if status == 200:
            self.session = json.loads(body)["session"]
        return status


class Shown:
    """What the pretend device got (loopback.c)."""

    def __init__(self, path):
        with open(path, "wb") as f:
            f.truncate(24 + PICTURE)
        self.file = open(path, "r+b")
        self.map = mmap.mmap(self.file.fileno(), 24 + PICTURE)

    def head(self):
        return struct.unpack("QQQ", self.map[:24])

    def picture(self):
        return self.map[24:]

    def wait(self, what, seconds=5):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if what(self.head()):
                return True
            time.sleep(0.005)
        return False


# ---- what is tried ----

def strangers(program, tmp):
    phone = Phone(program)
    check("the address has the code, and the code's picture is square", len(program.token) == 32 and len(program.codes[0]["rows"]) in (0, len(program.codes[0]["rows"][0] if program.codes[0]["rows"] else "")))
    for path in ("/", "/favicon.ico", "/" + "A" * 32, "/" + program.token[:-1], "/" + program.token + "/x"):
        status, headers, body = phone.ask("", path=path, get=True)
        check(f"nothing at a wrong address ({path[:12]}…)", (status, body, headers.get("connection")) == (404, b"", "close"), (status, headers, body))
    check("nothing without a session", [phone.ask(w, b"x", "image/jpeg")[0] for w in ("frame", "page", "finish", "clear", "leave", "rest")] == [404] * 6)
    for what, data in (("another method", b"PUT / HTTP/1.1\r\nHost: x\r\n\r\n"), ("no HTTP", b"\x00\x01\x02\r\n\r\n"), ("a head without end", b"GET /" + b"a" * 9000),
                       ("a body in chunks", f"POST /{program.token}/join HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n".encode())):
        answer = phone.raw(data)
        check(f"refused: {what}", answer.startswith(b"HTTP/1.1 400") and answer.endswith(b"\r\n\r\n"), answer)
    with socket.create_connection((program.host, program.port), 5) as plain:
        plain.sendall(f"GET /{program.token} HTTP/1.1\r\nHost: x\r\n\r\n".encode())
        plain.settimeout(5)
        try:
            answer = plain.recv(4096)
        except OSError:
            answer = b""
        check("no page without encryption", b"HTTP" not in answer, answer)
    # More connections than a phone opens: those over the number are closed, and the program answers again once they went.
    idle = []
    for _ in range(12):
        one = Phone(program)
        try:
            one.connect()
            one.link.settimeout(0.3)
            idle.append(one.link)
        except OSError:
            pass
    alive = 0
    for link in idle:
        try:
            alive += 1 if link.recv(1) else 0
        except TimeoutError:
            alive += 1
        except OSError:
            pass
        link.close()
    check("eight connections at most", 1 <= alive <= 8, alive)
    time.sleep(0.2)
    check("the program still answers", Phone(program).ask("", get=True)[0] == 200)


def crowds(program):
    """Somebody without the code does not keep the phone out, whatever they open and never use."""

    def silent(source):
        return socket.create_connection((program.host, program.port), 5, (source, 0))

    def greeted(source):
        one = Phone(program, source)
        one.connect()
        return one.link

    def let_in(name):
        began = time.monotonic()
        status = Phone(program).ask("", get=True)[0]
        check(f"the phone gets its page: {name}", status == 200 and time.monotonic() - began < 3, (status, time.monotonic() - began))

    # One that says an empty line now and then, and one that says nothing: how long each is kept.
    kept = {}

    def linger(name, link, says):
        began = time.monotonic()
        try:
            link.settimeout(5)
            while time.monotonic() - began < 30:
                if says:
                    link.sendall(says)
                try:
                    if not link.recv(100):
                        break
                except TimeoutError:
                    pass
        except OSError:
            pass
        kept[name] = time.monotonic() - began

    lingering = [threading.Thread(target=linger, args=args) for args in (("silent", silent("127.0.0.9"), b""), ("empty lines", greeted("127.0.0.10"), b"\r\n"))]
    for t in lingering:
        t.start()
    for name, opens, sources in (("ten silent connections of another address", silent, ["127.0.0.2"] * 10), ("ten greeted ones", greeted, ["127.0.0.2"] * 10),
                                 ("ten silent ones of its own address", silent, ["127.0.0.1"] * 10), ("forty of five addresses", silent, [f"127.0.0.{2 + i % 5}" for i in range(40)])):
        held = []
        for source in sources:
            try:
                held.append(opens(source))
            except OSError:
                pass
        time.sleep(0.2)
        let_in(name)
        for link in held:
            link.close()
        time.sleep(0.2)
    stop = threading.Event()

    def more():
        held = []
        while not stop.wait(0.02):
            try:
                held.append(silent("127.0.0.2"))
            except OSError:
                pass
        for link in held:
            link.close()

    flood = threading.Thread(target=more)
    flood.start()
    time.sleep(1)
    for _ in range(3):
        let_in("while another address opens fifty a second")
    stop.set()
    flood.join()
    for t in lingering:
        t.join()
    check("a connection that says nothing is not kept", kept["silent"] < 9, kept)
    check("nor one that says empty lines", kept["empty lines"] < 14, kept)


def page(program):
    status, headers, body = Phone(program).ask("", get=True)
    policy = headers.get("content-security-policy", "")
    nonce = re.search(r"script-src 'nonce-([^']+)'", policy)
    check("the page, with a policy for its own script only", status == 200 and nonce is not None and body.count(b'nonce="%s"' % nonce.group(1).encode()) == 2 and b"NONCE" not in body and policy.startswith("default-src 'none'"), headers)
    check("the page is not kept, nor its address told", headers.get("cache-control") == "no-store" and headers.get("referrer-policy") == "no-referrer", headers)


def camera(program, shown, loopback):
    phone = Phone(program)
    check("the phone joins", phone.join() == 200 and program.wait(lambda o: o["state"] == "joined").get("phone") == "android", program.said)
    other = Phone(program, "127.0.0.2")
    check("another phone is not greeted", other.ask("", get=True)[0] == 0)
    second = Phone(program)
    check("nor another page of the same one", (second.join(), second.ask("frame", jpeg(1), "image/jpeg", 1)[0]) == (409, 404))
    if not loopback:
        return phone
    check("the camera is not there before a picture", shown.head() == (0, 0, 0), shown.head())
    check("a picture reaches the camera", phone.ask("frame", jpeg(0x1234), "image/jpeg", 1)[0] == 204 and shown.wait(lambda h: h[0] == 1 and h[2] == 1) and number_of(shown.picture()) == 0x1234, shown.head())
    live = program.wait(lambda o: o["state"] == "camera")
    check("the shell hears its name", (live.get("camera"), live.get("name"), live.get("everywhere")) == ("live", "Phone Camera", True), live)
    phone.ask("frame", jpeg(7), "image/jpeg", 9)
    phone.ask("frame", jpeg(8), "image/jpeg", 8)
    time.sleep(0.2)
    check("one that comes late is dropped", number_of(shown.picture()) == 7 and shown.head()[0] == 2, shown.head())
    check("what is no picture changes nothing", phone.ask("frame", b"\xff\xd8\xff junk", "image/jpeg", 10)[0] == 204 and phone.ask("frame", jpeg(9, 2048, 1200), "image/jpeg", 11)[0] == 204
          and not shown.wait(lambda h: h[0] > 2, 0.3), shown.head())
    check("too big a picture is not read", phone.ask("frame", b"\xff" * 1700000, "image/jpeg", 12)[0] in (0, 413))
    check("the phone went quiet: black, and the shell is told", program.wait(lambda o: o.get("camera") == "paused", 6) != {} and shown.picture()[:2] == b"\x10\x80", shown.picture()[:4])
    phone.link = None
    phone.ask("frame", jpeg(10), "image/jpeg", 20)
    check("and back", shown.wait(lambda h: number_of(shown.picture()) == 10))
    phone.ask("rest", sequence=21)
    check("stopped on the phone, the camera leaves the apps", program.wait(lambda o: o.get("camera") == "stopped") != {} and shown.head()[2] == 0, shown.head())
    return phone


def documents(program, phone, tmp):
    downloads = tmp / "home/Downloads"
    check("photos are taken", [phone.ask("page", jpeg(i, 800, 1200), "image/jpeg")[0] for i in range(3)] == [200] * 3)
    check("nothing is written before it is asked", list(downloads.iterdir()) == [])
    check("a program is no page", phone.ask("page", b"#!/bin/sh\n", "application/pdf")[0] == 422)
    check("one PDF", phone.ask("finish", b"pdf")[0] == 200, program.said[-2:])
    files = program.wait(lambda o: o["state"] == "written").get("files", [])
    check("in Downloads, under a name of ours, which is all it says", len(files) == 1 and re.fullmatch(r"Scan \d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d\.pdf", files[0]) is not None, files)
    data = (downloads / files[0]).read_bytes() if files else b""
    check("with its three pages", data.startswith(b"%PDF-") and b"/Count 3" in data, data[:40])
    phone.ask("page", jpeg(5, 800, 1200), "image/jpeg")
    phone.ask("page", b"%PDF-1.7 of the phone's scanner", "application/pdf")
    check("as pictures, and the scanner's file as it is", phone.ask("finish", b"pictures")[0] == 200 and sorted(p.suffix for p in downloads.iterdir()) in ([".jpg", ".pdf"], [".jpg", ".pdf", ".pdf"]), list(downloads.iterdir()))


def orphan(tmp, binary):
    """The shell dies without a word, and something else still holds the program's input: the program goes with the shell."""
    read, write = os.pipe()
    out = tmp / "orphan"
    shell = subprocess.Popen([sys.executable, "-I", "-c", "import subprocess, sys, time\np = subprocess.Popen(sys.argv[1:], stdin=0)\nprint(p.pid, file=sys.stderr, flush=True)\ntime.sleep(60)",
                              binary, "camera", "Scan", str(tmp / "home/Downloads")], stdin=read, stdout=open(out, "wb"), stderr=subprocess.PIPE,
                             env={"PATH": "/usr/bin:/bin", "HOME": str(tmp / "home"), "GRASSFIELD_DEV": "1", "GRASSFIELD_STATE_HOME": str(tmp / "state"), "LANG": "C.UTF-8", "XDG_RUNTIME_DIR": str(tmp),
                                  "GRASSFIELD_PHONE_CAMERA_PAGE": str(ROOT / "apps/phone-camera/page/index.html"), "GRASSFIELD_PHONE_CAMERA_DEVICES": str(tmp / "sys")}
                             | ({"ASAN_OPTIONS": os.environ["ASAN_OPTIONS"]} if "ASAN_OPTIONS" in os.environ else {}))
    pid = int(shell.stderr.readline())
    end = time.monotonic() + 20
    while b"waiting" not in out.read_bytes() and time.monotonic() < end:
        time.sleep(0.02)
    began = b"waiting" in out.read_bytes()
    shell.kill()
    shell.wait()
    end = time.monotonic() + 3
    while Path(f"/proc/{pid}/exe").parent.exists() and Path(f"/proc/{pid}/stat").read_text().split(") ")[1][0] != "Z" and time.monotonic() < end:
        time.sleep(0.02)
    gone = not Path(f"/proc/{pid}").exists() or Path(f"/proc/{pid}/stat").read_text().split(") ")[1][0] == "Z"
    check("it goes with the shell", began and gone, (began, gone))
    if not gone:
        os.kill(pid, 9)
    os.close(read)
    os.close(write)


def measure(program, shown, seconds, folder):
    """Pictures as a phone's page sends them: two at most on their way, 30 a second at most."""
    phone = Phone(program)
    phone.join()
    frames = [p.read_bytes() for p in sorted(Path(folder).glob("*.jpg"))] if folder else [jpeg(i) for i in range(512)]
    sent, took, lock, state = {}, [], threading.Lock(), {"next": 0, "at": 0.0}
    end = time.monotonic() + seconds

    def lane():
        one = Phone(program)
        one.session = phone.session
        while True:
            with lock:
                now = time.monotonic()
                if now >= end:
                    return
                state["at"] = max(state["at"] + 1 / 30, now)
                n, at = state["next"], state["at"]
                state["next"] += 1
            time.sleep(max(0, at - time.monotonic()))
            began = time.monotonic_ns()
            sent[n % len(frames)] = began
            one.ask("frame", frames[n % len(frames)], "image/jpeg", n + 1)
            took.append((time.monotonic_ns() - began) / 1e6)

    lanes = [threading.Thread(target=lane) for _ in range(2)]
    for t in lanes:
        t.start()
    late, last, first = [], 0, time.monotonic()
    while any(t.is_alive() for t in lanes):
        count, at, _ = shown.head()
        if count != last:
            last = count
            n = number_of(shown.map[24:24 + 1280 * 2 * 5])
            if n in sent and at > sent[n]:
                late.append((at - sent[n]) / 1e6)
        time.sleep(0.001)
    pace = last / (time.monotonic() - first)
    late.sort()
    size = sum(map(len, frames)) // len(frames) // 1024
    print(f"  {pace:.1f} pictures a second of 1280 x 720 ({size} KB each) in the camera; from the phone's sending to the camera: median {statistics.median(late):.0f} ms, 95 % within {late[int(len(late) * .95)]:.0f} ms;"
          f" a request {statistics.median(took):.0f} ms", flush=True)
    return pace, statistics.median(late)


def main():
    binary, loopback = sys.argv[1:3]
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        (tmp / "sys/video97").mkdir(parents=True)
        (tmp / "sys/video97/name").write_text("Phone Camera\n")
        (tmp / "sys/video97/max_openers").write_text("10\n")
        shown = Shown(tmp / "shown")
        start = lambda use="camera": Program(tmp, binary, use, loopback, str(tmp / "shown"))
        if "--measure" in sys.argv:
            more = sys.argv[sys.argv.index("--measure") + 1:]
            program = start()
            measure(program, shown, float(more[0]), more[1] if len(more) > 1 else "")
            print("  processor time of the program:", " ".join(Path(f"/proc/{program.process.pid}/stat").read_text().split()[13:15]), "ticks", flush=True)
            program.end()
            return
        program = start()
        check("the shell hears the code and the camera's name", program.codes != [] and program.said[0].get("camera") == "Phone Camera" and 1740 <= program.port <= 1764, program.said)
        check("a program of the same person cannot read its memory", not os.access(f"/proc/{program.process.pid}/mem", os.R_OK) or os.geteuid() == 0)
        strangers(program, tmp)
        crowds(program)
        page(program)
        phone = camera(program, shown, loopback)
        documents(program, phone, tmp)
        check("the end, from the phone", phone.ask("leave")[0] == 204 and program.wait(lambda o: o["state"] == "ended").get("why") == "left" and program.process.wait(5) == 0, program.said[-1:])

        key = tmp / "state/phone-camera/127.0.0.1.pem"
        check("the key is the person's alone", oct(key.stat().st_mode & 0o777) == "0o600" and oct(key.parent.stat().st_mode & 0o777) == "0o700")
        again = start("documents")
        check("the same certificate, another code", again.codes[0]["fingerprint"] == program.codes[0]["fingerprint"] and again.token != program.token)
        late = Phone(again)
        late.join()
        began = time.monotonic()
        check("the shell closes its input: it ends at once", again.end() == 0 and time.monotonic() - began < 2 and again.wait(lambda o: o["state"] == "ended").get("why") == "stopped", again.said)
        check("and nothing listens any more", Phone(again).ask("", get=True)[0] == 0)
        orphan(tmp, binary)

        fast = start()
        pace, middle = measure(fast, shown, 4, "")
        # Generous: this runs on machines that do much else. The numbers of the decision are in ADR-0119.
        check("a camera's pace", pace >= 12 and middle < 300, (pace, middle))
        fast.end()
        said = (tmp / "errors").read_text(errors="replace")
        check("nothing on the standard error", said == "", said)
    print("phone_camera:", "ok" if not failures else f"{len(failures)} failed: {failures}")
    sys.exit(1 if failures else 0)


main()
