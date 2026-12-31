"""The browser's side and the site's, for tests/integration/passkeys.sh (which makes the buses and the stand-ins). Run with python3 -I."""
import json
import os
import shutil
import signal
import socket
import subprocess
import sys
import threading
import time
import warnings

warnings.simplefilter("ignore", DeprecationWarning)  # of python-fido2 3, about its own names
from fido2.client import ClientError, DefaultClientDataCollector, Fido2Client
from fido2.ctap import CtapError
from fido2.ctap2 import ClientPin, Ctap2
from fido2.hid import ConnectionFailure, CtapHidDevice
from fido2.hid.base import CtapHidConnection, HidDescriptor
from fido2.server import Fido2Server
from fido2.webauthn import (AuthenticatorData, PublicKeyCredentialRpEntity, PublicKeyCredentialUserEntity, ResidentKeyRequirement,
                            UserVerificationRequirement)

# python-fido2 2.3 makes a PIN object even for a key that has no PIN and verifies the person by itself, and gives up there; it never uses it.
ClientPin.__init__ = lambda self, ctap, protocol=None: None

ROOT, BIN, WINDOW, TMP = sys.argv[1:5]
SITE = "example.org"
AAGUID = "5fd49ce5-7179-4655-b655-069a52b43cf2"
failed = False
children = []


def path(name):
    return os.path.join(TMP, name)


def write(name, text):
    with open(path(name + ".new"), "w", encoding="utf-8") as f:
        f.write(text)
    os.rename(path(name + ".new"), path(name))


def lines(name):
    try:
        with open(path(name), encoding="utf-8") as f:
            return f.read().splitlines()
    except FileNotFoundError:
        return []


def check(what, want, got):
    global failed
    if want == got:
        print("PASS passkeys: " + what)
    else:
        failed = True
        print("FAIL passkeys: %s: wanted %r, got %r" % (what, want, got))


def until(condition, seconds=8):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.02)
    return False


def person(proof="yes", active=True, locked=False, window="yes 0"):
    write("person", json.dumps({"proof": proof, "active": active, "locked": locked}))
    write("answer", window)


def start(name, *command, **env):
    # Its own words are kept: the test looks for a key in them.
    with open(path(name + ".err"), "a", encoding="utf-8") as err:
        child = subprocess.Popen(command, stdout=err, stderr=err, env={**os.environ, **env})
    children.append(child)
    return child


def secret_service(*options):
    write("secrets.log", "")
    child = start("secret-service", sys.executable, "-I", ROOT + "/tests/fixtures/fake-secret-service.py", "keychain", "--log", path("secrets.log"),
                  "--store", path("store"), "--delay", "0.05", *options)
    owned("session", "org.freedesktop.secrets")
    return child


def owned(bus, name):
    import gi
    gi.require_version("Gio", "2.0")
    from gi.repository import Gio, GLib
    connection = Gio.DBusConnection.new_for_address_sync(
        "unix:path=" + path(bus), Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
    ask = lambda: connection.call_sync("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "NameHasOwner", GLib.Variant("(s)", (name,)), None, 0, -1,
                                       None).unpack()[0]
    if not until(ask):
        sys.exit("FAIL passkeys: nobody owns %s" % name)
    connection.close_sync(None)


def lock_keyring():
    import gi
    gi.require_version("Gio", "2.0")
    from gi.repository import Gio, GLib
    connection = Gio.DBusConnection.new_for_address_sync(
        "unix:path=" + path("session"), Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
    connection.call_sync("org.freedesktop.secrets", "/org/freedesktop/secrets", "org.freedesktop.Secret.Service", "Lock",
                         GLib.Variant("(ao)", (["/org/freedesktop/secrets/collection/login"],)), None, 0, 5000, None)
    connection.close_sync(None)


class Broker:
    """The broker's end of the socket: the reports, and what it says of the device."""

    def __init__(self):
        self.listener = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        self.listener.bind(path("broker"))
        self.listener.listen(4)
        self.listener.settimeout(20)
        self.peer = None

    def serve(self):
        self.peer, _ = self.listener.accept()
        self.peer.settimeout(20)
        self.peer.send(b"\x01")

    def closed(self):
        self.peer.send(b"\x03")

    def end(self):
        self.peer.shutdown(socket.SHUT_RDWR)  # a thread may still read it: close alone would not end it
        self.peer.close()


class Wire(CtapHidConnection):
    def __init__(self, broker):
        self.broker = broker

    def write_packet(self, data):
        assert len(data) == 64, len(data)
        self.broker.peer.send(data)

    def read_packet(self):
        data = self.broker.peer.recv(4096)
        if not data:
            raise OSError("the link ended")
        assert len(data) == 64, len(data)
        return data

    def close(self):
        pass


def device(broker):
    return CtapHidDevice(HidDescriptor("pretend", 0, 0, 64, 64, "Grassfield Passkeys", None), Wire(broker))


def command(*arguments, text=None, **env):
    done = subprocess.run([BIN, *arguments], input=text, capture_output=True, text=True, timeout=20, env={**os.environ, **env})
    out = done.stdout.splitlines()
    return done.returncode, json.loads(out[0]) if len(out) == 1 else out


def unreadable(file):
    try:
        with open(file, "rb") as f:
            f.read(1)
    except PermissionError:
        return True
    return False


def questions():
    return [json.loads(q) for q in lines("questions")]


def polkit():
    return [json.loads(q) for q in lines("person.log") if "owned" not in q]


def error_of(call):
    try:
        call()
    except ClientError as e:
        return getattr(e.cause, "code", e.code)
    except CtapError as e:
        return e.code
    return None


class Site:
    """A site with python-fido2's server: it checks the origin, the challenge, the flags and the signature."""

    def __init__(self, site, key):
        self.server = Fido2Server(PublicKeyCredentialRpEntity(id=site, name=site))
        self.client = Fido2Client(key, DefaultClientDataCollector("https://" + site))
        self.credentials = {}

    def register(self, user, name, exclude=(), event=None):
        options, state = self.server.register_begin(PublicKeyCredentialUserEntity(id=user, name=name, display_name=name.split("@")[0].title()),
                                                    list(exclude), resident_key_requirement=ResidentKeyRequirement.REQUIRED,
                                                    user_verification=UserVerificationRequirement.REQUIRED)
        result = self.client.make_credential({**options["publicKey"], "timeout": 15000}, event=event)
        data = self.server.register_complete(state, result)
        self.credentials[user] = data.credential_data
        return data

    def sign_in(self, allowed=None, event=None):
        options, state = self.server.authenticate_begin(allowed, user_verification=UserVerificationRequirement.REQUIRED)
        results = self.client.get_assertion({**options["publicKey"], "timeout": 15000}, event=event)
        response = results.get_response(0)
        self.server.authenticate_complete(state, list(self.credentials.values()), response)
        return results, response


def soon(event, condition):
    def run():
        if not until(condition):
            print("FAIL passkeys: what the test waited for did not come")
        event.set()
    threading.Thread(target=run, daemon=True).start()
    return event


def main():
    person()
    start("person", sys.executable, "-I", ROOT + "/tests/fixtures/fake-person.py", "--log", path("person.log"), "--state", path("person"))
    owned("system", "org.freedesktop.login1")
    service = secret_service()
    broker = Broker()
    run = {"GRASSFIELD_PASSKEYS_BROKER": path("broker"), "GRASSFIELD_PASSKEYS_WINDOW": path("window")}
    daemon = start("daemon", BIN, "--daemon", **run)
    broker.serve()
    key = device(broker)

    # What it says it is.
    info = Ctap2(key).info
    check("a key of CTAP 2.0", ["FIDO_2_0"], info.versions)
    check("that verifies the person by itself and has no PIN", {"rk": True, "up": True, "uv": True}, dict(info.options))
    check("of Grassfield's own kind", AAGUID, str(info.aaguid))

    # A passkey, then a sign-in with it.
    site = Site(SITE, key)
    data = site.register(b"\x01", "ewa@example.org")
    flags = AuthenticatorData.FLAG
    check("the passkey says: present, verified, may be copied, is copied", True,
          all(data.flags & f for f in (flags.UP, flags.UV, flags.BE, flags.BS, flags.AT)) and data.counter == 0)
    check("the window named the site and the account", {"kind": "create", "site": SITE, "accounts": ["ewa@example.org (Ewa)"]}, questions()[-1])
    calls = polkit()
    check("polkit was asked for our action, of the program itself, without words of ours, and only then let it ask",
          [("org.grassfield.passkeys.use", "system-bus-name", True, {}, 0), ("org.grassfield.passkeys.use", "system-bus-name", True, {}, 1)],
          [(c["action"], c["subject"], c["self"], c["details"], c["flags"]) for c in calls])
    stored = json.loads(lines("store")[-1])
    check("the Vault's item is named after the site and the account", "example.org (ewa@example.org (Ewa))", stored["label"])
    check("its attributes only find it", {"xdg:schema", "rpId", "credential", "user"}, set(stored["attributes"]))
    private = stored["value"].split("\n")[0]
    check("the key is in the secret, and only there", (True, False), (len(private) > 100, private in json.dumps(stored["attributes"]) + stored["label"]))

    results, response = site.sign_in()
    check("the site knows who signed in without having asked", b"\x01", response.response.user_handle)
    check("the counter stays 0", 0, response.response.authenticator_data.counter)
    site.sign_in(list(site.credentials.values()))
    check("a sign-in by the list of the site", "signin", questions()[-1]["kind"])

    # Several accounts, another site, a passkey that is there already.
    time.sleep(1.1)  # the date of a passkey is in seconds, and the newest one comes first
    site.register(b"\x02", "jan@example.org")
    person(window="yes 1")
    _, response = site.sign_in()
    check("the account chosen in the window signs", b"\x01", response.response.user_handle)
    check("the newest account is first", ["jan@example.org (Jan)", "ewa@example.org (Ewa)"], questions()[-1]["accounts"])
    person()
    before = len(questions())
    check("a passkey that is here already", CtapError.ERR.CREDENTIAL_EXCLUDED, error_of(lambda: site.register(b"\x01", "ewa@example.org", [site.credentials[b"\x01"]])))
    check("the person read it first", ["exists"], [q["kind"] for q in questions()[before:]])
    other = Site("example.com", key)
    before = len(questions())
    check("another site gets nothing", CtapError.ERR.KEEPALIVE_CANCEL,
          error_of(lambda: other.sign_in(event=soon(threading.Event(), lambda: time.sleep(0.4) or True))))
    check("and nobody is asked", before, len(questions()))

    # Every way to say no.
    for what, state in (("refused in the window", {"window": "no"}), ("a window that says nonsense", {"window": "yes 9"}), ("no proof", {"proof": "no"}),
                        ("a system that asks for no proof", {"proof": "granted"}), ("a locked session", {"locked": True}),
                        ("a session that is not on the screen", {"active": False})):
        person(**state)
        check(what + ": nothing is signed", CtapError.ERR.OPERATION_DENIED, error_of(site.sign_in))
        # A real sign-in in between: refusals one after the other make the next window wait.
        person()
        site.sign_in()
    person()

    # The browser gives up.
    person(window="wait")
    check("the browser gives up while the window is there", CtapError.ERR.KEEPALIVE_CANCEL,
          error_of(lambda: site.sign_in(event=soon(threading.Event(), lambda: lines("window.pid")))))
    window = int(lines("window.pid")[0])
    check("the window goes", True, until(lambda: not os.path.exists("/proc/%d" % window)))
    person(proof="wait")
    before = len(polkit())
    check("the browser gives up during the proof", CtapError.ERR.KEEPALIVE_CANCEL,
          error_of(lambda: site.sign_in(event=soon(threading.Event(), lambda: len(polkit()) == before + 2))))
    check("the question of polkit is taken back", True, until(lambda: "cancel" in polkit()[-1]))
    person()
    site.sign_in()
    os.unlink(path("window.pid"))
    person(window="wait")

    def left():
        try:
            Ctap2(device(broker)).get_assertion(SITE, b"\x05" * 32)
        except (OSError, CtapError, ConnectionFailure):  # the link ends under it
            pass
    threading.Thread(target=left, daemon=True).start()
    until(lambda: lines("window.pid"))
    window = int(lines("window.pid")[0])
    broker.closed()
    check("the browser closed: the window goes", True, until(lambda: not os.path.exists("/proc/%d" % window)))

    # The link ends, and comes back: as when an update of the package stops the broker, the second time in the middle of a request.
    broker.end()
    broker.serve()
    os.unlink(path("window.pid"))
    kept = len(lines("store"))
    threading.Thread(target=left, daemon=True).start()
    check("the broker came back", True, until(lambda: lines("window.pid")))
    window = int(lines("window.pid")[0])
    broker.end()
    check("the broker is gone: the window goes", True, until(lambda: not os.path.exists("/proc/%d" % window)))
    check("and nothing came of it", kept, len(lines("store")))
    person()
    broker.serve()
    key = device(broker)
    for s in (site, other):
        s.client = Fido2Client(key, DefaultClientDataCollector("https://" + (SITE if s is site else "example.com")))
    site.sign_in()
    print("PASS passkeys: the broker came back, and so did the passkeys")

    # The commands of the Passwords app.
    code, listed = command("--list")
    check("the list", (0, "done", ["jan@example.org (Jan)", "ewa@example.org (Ewa)"]), (code, listed["state"], [p["account"] for p in listed["passkeys"]]))
    check("each passkey of it", {"id", "site", "account", "name", "created"}, set(listed["passkeys"][0]))
    ewa = listed["passkeys"][1]["id"]
    check("a name of the person's own", (0, {"state": "done"}), command("--rename", ewa, text="  Work\naccount "))
    check("is in the list", [("", "jan@example.org (Jan)"), ("Work account", "Work account")], [(p["name"], p["account"]) for p in command("--list")[1]["passkeys"]])
    check("and the site still gets its own", "ewa@example.org", site_name(site, "yes 1"))
    check("the window has the person's", ["jan@example.org (Jan)", "Work account"], questions()[-1]["accounts"])
    command("--rename", ewa, text="")
    check("without a name, the site's again", "ewa@example.org (Ewa)", command("--list")[1]["passkeys"][1]["account"])
    waits = subprocess.Popen([BIN, "--rename", ewa], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL)  # for the name, on its standard input
    check("a program that renames has no core file", True,
          until(lambda: "Max core file size 0 0 bytes" in " ".join(open("/proc/%d/limits" % waits.pid, encoding="utf-8").read().split())))
    check("and no other program of the person reads its memory", True, unreadable("/proc/%d/environ" % waits.pid))
    waits.kill()
    waits.wait()
    check("one is forgotten", (0, {"state": "done"}), command("--forget", ewa))
    check("only that one", ["jan@example.org (Jan)"], [p["account"] for p in command("--list")[1]["passkeys"]])
    check("forgetting it twice", (4, {"state": "not-found"}), command("--forget", ewa))
    check("renaming what is gone", (4, {"state": "not-found"}), command("--rename", ewa, text="x"))
    check("an identifier that is none", (2, {"state": "usage"}), command("--forget", "../../etc"))

    # The Vault.
    before = len(lines("store"))
    site.register(b"\x02", "jan@new.example")
    check("a new passkey for an account that has one", "replace", questions()[-1]["kind"])
    check("takes its place", True, until(lambda: [p["account"] for p in command("--list")[1]["passkeys"]] == ["jan@new.example (Jan)"]))
    service.terminate()
    service.wait()
    check("without a Vault, the list says so", (1, "failed"), (lambda r: (r[0], r[1]["state"]))(command("--list")))
    service = secret_service("--locked")
    _, listed = command("--list")
    check("a locked Vault is not asked to open for a list", (True, 0), (listed["state"] in ("done", "locked"), sum("Prompt" in l for l in lines("secrets.log"))))
    fresh = Site("example.net", key)
    fresh.register(b"\x07", "ewa@example.net")
    check("a passkey is made once the person opened it", 1, sum('"Prompt"' in l for l in lines("secrets.log")))
    fresh.sign_in()
    service.terminate()
    service.wait()
    service = secret_service("--locked", "--answer", "dismiss")
    check("a Vault that stays closed keeps no passkey", CtapError.ERR.OPERATION_DENIED, error_of(lambda: Site("example.edu", key).register(b"\x08", "x@example.edu")))
    service.terminate()
    service.wait()
    # A sign-in whose Vault is closed. The prompt refused, the site hears no more than when nothing is here.
    prompts = lambda: sum('"Prompt"' in l for l in lines("secrets.log"))
    waited = lambda number: soon(threading.Event(), lambda: prompts() == number and time.sleep(1) is None)
    closed = Site("example.edu", key)

    def kept_and_locked(*options):
        child = secret_service(*options)
        closed.register(b"\x09", "ewa@example.edu")
        lock_keyring()
        return child, len(questions())

    service, before = kept_and_locked("--answer", "dismiss")
    check("a sign-in whose Vault stays closed", CtapError.ERR.KEEPALIVE_CANCEL, error_of(lambda: closed.sign_in(event=waited(1))))
    service.terminate()
    service.wait()
    # Nobody answers the prompt: it stays after the browser gave up, and the next sign-in brings no other.
    service, before = kept_and_locked("--delay", "60")
    for which in ("a prompt that nobody answers", "and the next sign-in, which waits for it"):
        check(which, (CtapError.ERR.KEEPALIVE_CANCEL, 1, before), (error_of(lambda: closed.sign_in(event=waited(1))), prompts(), len(questions())))
    service.terminate()
    service.wait()
    # The prompt went with its service.
    service, before = kept_and_locked()
    closed.sign_in()
    check("opened, the sign-in goes on", (1, before + 1), (prompts(), len(questions())))
    service.terminate()
    service.wait()
    # A refusal in words that libsecret cannot read: its call never ends (0.21.8), and the browser's own delay does.
    service = secret_service("--locked", "--answer", "nonsense")
    prompted = threading.Event()
    check("a Vault that never answers neither", CtapError.ERR.KEEPALIVE_CANCEL, error_of(lambda: Site("example.edu", key).register(
        b"\x08", "x@example.edu", event=soon(prompted, lambda: any('"Prompt"' in l for l in lines("secrets.log")) and time.sleep(0.5) is None))))
    service.terminate()
    service.wait()
    service = secret_service()
    Site("example.edu", key).register(b"\x08", "x@example.edu")
    print("PASS passkeys: and the next one is served")

    # The real keyring of the session, where it is installed: what the pretend one takes for granted.
    keyring = shutil.which("gnome-keyring-daemon")
    if keyring:
        service.terminate()
        service.wait()
        env = {**os.environ, "HOME": path("keyring"), "XDG_DATA_HOME": path("keyring/data")}
        os.makedirs(path("keyring/data"))
        with open(path("keyring.err"), "w", encoding="utf-8") as err:
            service = subprocess.Popen([keyring, "--foreground", "--unlock", "--components=secrets", "--control-directory=" + path("keyring/control")],
                                       stdin=subprocess.PIPE, stdout=err, stderr=err, env=env)
        children.append(service)
        service.stdin.write(b"test")
        service.stdin.close()
        owned("session", "org.freedesktop.secrets")
        real = Site("example.org", key)
        real.register(b"\x0a", "ewa@example.org")
        time.sleep(1.1)
        real.register(b"\x0b", "jan@example.org")
        real.sign_in()
        first = questions()[-1]["accounts"]
        real.register(b"\x0a", "ewa@new.example")
        check("the real keyring: the kinds of questions", ["create", "create", "signin", "replace"], [q["kind"] for q in questions()[-4:]])
        check("the accounts it gives", ["jan@example.org (Jan)", "ewa@example.org (Ewa)"], first)
        check("one takes the place of another", True, until(lambda: len(command("--list")[1]["passkeys"]) == 2))
        jan = next(p for p in command("--list")[1]["passkeys"] if p["account"].startswith("jan"))
        check("one gets a name, in its own place", ((0, {"state": "done"}), 2), (command("--rename", jan["id"], text="Work"), len(command("--list")[1]["passkeys"])))
        check("and is still that one", "Work", next(p["account"] for p in command("--list")[1]["passkeys"] if p["id"] == jan["id"]))
        check("one is forgotten there", ((0, {"state": "done"}), ["ewa@new.example (Ewa)"]),
              (command("--forget", jan["id"]), [p["account"] for p in command("--list")[1]["passkeys"]]))
        real.sign_in()
        check("the last one signs", "signin", questions()[-1]["kind"])
        # Locked: nothing here can ask for the password, so it stays closed.
        lock_keyring()
        check("a list does not ask it to open", (5, "locked"), (lambda r: (r[0], r[1]["state"]))(command("--list")))
        check("its file has no key that can be read", False, any(b"example.org" in open(os.path.join(d, f), "rb").read()
                                                                 for d, _, files in os.walk(path("keyring/data")) for f in files))
    else:
        print("SKIP passkeys: the real keyring is not installed")

    # Turned on and off, with a stand-in for systemctl.
    unit = {"GRASSFIELD_PASSKEYS_SYSTEMCTL": path("systemctl"), "GRASSFIELD_PASSKEYS_SYSTEMCTL_MS": "800"}
    off, on = ({"on": False, "running": False, "device": False}, {"on": True, "running": True, "device": True})
    write("unit.file", "disabled\n")
    write("unit.active", "inactive\n")
    check("off", (0, {"state": "done", **off}), command("--status", **unit))
    check("on", (0, {"state": "done", **on}), command("--on", **unit))
    check("off again", (0, {"state": "done", **off}), command("--off", **unit))
    write("systemd", "slow")
    check("on, on a computer where systemd is slow", (0, {"state": "done", **on}), command("--on", **unit))
    check("off, there too", (0, {"state": "done", **off}), command("--off", **unit))
    write("systemd", "stuck")
    check("on, and the service does not come up: said as it is", (1, {"state": "failed", **off, "on": True}), command("--on", **unit))
    write("systemd", "broken")
    command("--off", **unit)
    check("it could not be turned off: said too", (1, {"state": "failed", **off, "on": True}), command("--off", **unit))
    write("unit.file", "disabled\n")
    check("it could not be turned on, so nothing is started", (1, {"state": "failed", **off}), command("--on", **unit))
    write("systemd", "mute")
    check("systemd says nothing: neither on nor off is claimed", (1, {"state": "failed"}), command("--status", **unit))
    write("systemd", "")
    check("what systemd was told", ["--user enable", "--user start", "--user disable", "--user stop"],
          [" ".join(l.split()[:2]) for l in lines("systemctl.log") if "show" not in l][:4])
    check("a development session turns nothing on", (3, {"state": "refused"}), command("--on"))
    check("nor off", (3, {"state": "refused"}), command("--off"))
    check("and says that it is off", False, command("--status")[1]["on"])
    refused = lambda **env: subprocess.run([BIN, "--daemon"], capture_output=True, timeout=20, env={**os.environ, **env}).returncode
    check("nor reaches the system's broker", 3, refused())
    check("nor a bus that is not the test's", 3, refused(**run, DBUS_SYSTEM_BUS_ADDRESS="unix:path=/run/dbus/system_bus_socket"))
    check("nor the person's own session bus", 3, refused(**run, DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/1000/bus"))

    # The real window, drawn offscreen, answering by itself.
    if os.path.exists(WINDOW):
        env = {**os.environ, "QT_QPA_PLATFORM": "offscreen", "QT_QUICK_BACKEND": "software", "QML_IMPORT_PATH": ROOT + "/ui"}
        ask = json.dumps({"kind": "signin", "site": SITE, "accounts": ["one", ""]})
        for word, want in (("accept", (0, "yes 0\n")), ("cancel", (1, ""))):
            done = subprocess.run([WINDOW], input=ask, capture_output=True, text=True, timeout=40, env={**env, "GRASSFIELD_PASSKEYS_TEST_ANSWER": word})
            check("the real window: " + word, want, (done.returncode, done.stdout))
        check("the real window without a question", 2, subprocess.run([WINDOW], input="", capture_output=True, text=True, timeout=40, env=env).returncode)

    # Nothing of a key anywhere but in the Vault.
    check("the service still runs", None, daemon.poll())
    keys = [json.loads(l)["value"].split("\n")[0] for l in lines("store")]
    said = "".join("\n".join(lines(n)) for n in ("daemon.err", "questions", "person.log", "systemctl.log")) + json.dumps(listed)
    check("no key was ever said", (True, []), (len(keys) > 4, [k for k in keys if k in said]))
    daemon.send_signal(signal.SIGTERM)
    check("it stops when it is told", True, until(lambda: daemon.poll() is not None))


def site_name(site, window):
    person(window=window)
    results, _ = site.sign_in()
    person()
    return results.get_assertions()[0].user["name"]


try:
    main()
finally:
    for child in children:
        if child.poll() is None:
            child.kill()
            child.wait()
sys.exit(1 if failed else 0)
