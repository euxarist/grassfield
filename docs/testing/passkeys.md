# Passkeys on a real machine

What no container can try (ADR-0117): `/dev/uhid`, udev, logind, polkit's sheet and the browsers themselves. In a virtual machine with Grassfield installed, or on a computer whose owner agrees. Nothing here needs a real
account: the site is a page of this repository, on the machine itself. About 20 minutes. Write what each step gave; a step that was not done is "not done".

## Before

1. Log in to the Grassfield session. A user with a password; a finger as well if there is a reader.
2. `sudo pacman -S --needed chromium firefox libfido2 python`
3. Copy `tests/fixtures/passkeys-page` to the machine, then, in its parent folder: `python3 -m http.server --bind 127.0.0.1 --directory passkeys-page 8000`

## A. Off

| | Do | Expect |
|---|---|---|
| A1 | `grassfield-passkeys --status` | `"on":false`, `"running":false`, `"device":false` |
| A2 | `systemctl status grassfield-passkeys-broker.socket` | active (listening) |
| A3 | `systemctl list-units 'grassfield-passkeys-broker@*'; pgrep -af grassfield-passkeys; ls /sys/bus/hid/devices; lsmod \| grep uhid` | no unit, no process, no device `0006:0000:0000`; the module only if something else loaded it |

## B. The device

| | Do | Expect |
|---|---|---|
| B1 | `grassfield-passkeys --on`, then `--status` | on, running, and within a second `"device":true` |
| B2 | `journalctl -b -u 'grassfield-passkeys-broker@*' --no-pager`; `journalctl --user -u grassfield-passkeys --no-pager` | no error |
| B3 | `for h in /sys/class/hidraw/*; do cat $h/device/uevent; done` | one `HID_NAME=Grassfield Passkeys` |
| B4 | for its node: `udevadm info /dev/hidrawN; getfacl /dev/hidrawN` | `ID_SECURITY_TOKEN=1` or `ID_FIDO_TOKEN=1`, tag `uaccess`; an entry `user:NAME:rw-` for the person logged in, nothing for others |
| B5 | `ls -l /sys/bus/hid/devices/0006:*/` and `ls /dev/input` before and after | no input device came with it |
| B6 | `systemd-analyze security 'grassfield-passkeys-broker@…service'` (its name from `systemctl list-units`) | under 1 |
| B7 | `P=$(pgrep -f passkeys-broker); sudo grep -E 'Cap\|Seccomp\|NoNewPrivs' /proc/$P/status; sudo ls -l /proc/$P/fd; sudo nsenter -t $P -n ip addr` | no capability, Seccomp 2; the socket, `/dev/uhid`, logind's watch, the journal; `lo` only |
| B8 | `fido2-token -L` | nothing (it looks on USB only) |

## C. Chromium, then D. Firefox: the same steps

Open `http://localhost:8000` (not 127.0.0.1). When the browser offers several ways, choose the security key; it may ask nothing.

| | Do | Expect |
|---|---|---|
| C1 | button 1 | our alert: "Create a Passkey for This Site?", `localhost`, the account; Create; then the session's sheet; the password; the page: all "ok", "created" |
| C2 | button 3 | "Sign In with Your Passkey?"; the sheet; the page: "the signature" ok, "signed in as" |
| C3 | button 4 | the same |
| C4 | another account in the field, button 1; then button 3 | the alert lets one choose; the page says the chosen one |
| C5 | button 2 | "You Already Have a Passkey for This Site"; OK; the page: `InvalidStateError` |
| C6 | button 1 with the first account again | "Replace Your Passkey for This Site?"; after it, button 3 works, and `--list` has one item for the account |
| C7 | button 5 | no window of ours; the browser waits and offers what else it has; give it up |
| C8 | button 6, and touch nothing | the alert goes by itself after 3 s |
| C9 | button 3, Cancel in the alert | the page: `NotAllowedError`; **no second alert comes by itself** (Firefox asks a key again: watch for 30 s) |
| C10 | button 3, Sign In, then Esc in the sheet | the same as C9 |
| C11 | button 3, Sign In, a wrong password, then the right one | the sheet says it was wrong; then signed in |
| C12 | button 3, and lock the screen (Super+Ctrl+Q) while the alert is there; unlock; press Sign In | the sheet; signed in. Then: Sign In, and lock while the sheet is there: nothing is signed |
| C13 | with a real security key plugged in, button 1 | the browser asks which one; ours says "Use a Passkey of This Computer?" |
| C14 | was a window for a code (PIN) ever shown? | never |

Then, with both browsers open: a passkey made in one signs in from the other.

**A sign-in asked while the session is locked (C15).** A browser behind the lock may refuse by itself, as its window has no focus, so a program asks the key directly (`sudo pacman -S --needed python-fido2`). Close the browsers, run this in a
terminal with a passkey of C1 still there, lock the screen within ten seconds, wait ten more, unlock and read:

```
python3 - <<'E'
import base64, json, os, subprocess, time
from fido2.ctap import CtapError
from fido2.ctap2 import Ctap2
from fido2.hid import CtapHidDevice
kept = json.loads(subprocess.check_output(["grassfield-passkeys", "--list"]))["passkeys"]
here = base64.urlsafe_b64decode(next(p["id"] for p in kept if p["site"] == "localhost") + "=")
key = Ctap2(next(d for d in CtapHidDevice.list_devices() if d.product_name == "Grassfield Passkeys"))
time.sleep(10)
for site, one in (("localhost", here), ("nothing.example", bytes(32))):
    for asks in (True, False):
        start = time.monotonic()
        try:
            answer = key.get_assertion(site, os.urandom(32), [{"type": "public-key", "id": one}], options={"up": asks})
        except CtapError as error:
            answer = error.code
        print(site, asks, repr(answer), "%.1f s" % (time.monotonic() - start))
E
```

Expect: no window and no sheet, neither then nor after the unlock; for both sites the same two answers, `OPERATION_DENIED` then `NO_CREDENTIALS`, each within a second. Run it again without locking: the alert comes for `localhost` (Cancel), then its probe says yes; `nothing.example`
waits (Ctrl+C ends it).

## E. The session

| | Do | Expect |
|---|---|---|
| E1 | the alert open, `systemctl --user stop grassfield-passkeys` | the alert goes; the page ends or waits; the device goes (`ls /dev/hidraw*`) |
| E2 | `systemctl --user start grassfield-passkeys` | the device is back; button 3 works without a restart of the browser |
| E3 | Change User (another account logs in), then `ls -l /dev/hidraw*` and `loginctl` there | the first person's device is gone; back in the first session, it comes within a few seconds |
| E4 | in the second person's session: `grassfield-passkeys --on` | a device of their own; `--list` is empty |
| E5 | suspend and resume; button 3 | works |
| E6 | `systemctl --user stop gnome-keyring-daemon.socket gnome-keyring-daemon.service` or a locked Vault, button 3 | the Vault asks to be unlocked; refused, the page waits as when nothing is here, until its own time is over; no crash |
| E7 | log out and in | on again, by itself |
| E8 | the Omarchy session | no process, no device |
| E9 | the alert open, then `sudo systemctl stop 'grassfield-passkeys-broker@*.service'` (what an upgrade of the package does) | the alert goes; the device is back within a few seconds, from a broker of a new number; button 3 works |

## F. What a program may try

| | Do | Expect |
|---|---|---|
| F1 | (each person has one connection) `python3 -c "import socket; s=socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET); s.connect('/run/grassfield-passkeys/broker.sock'); s.settimeout(3); print(s.recv(64))"` while passkeys are on | the end of the connection: one at a time |
| F2 | F1 with passkeys off, then `s.send(bytes(65))` | `b'\x01'` (a device), then the end: 65 bytes are no report |
| F3 | the same as another user (`sudo -u nobody`), and as root, while the person on the screen uses passkeys | the end at once, no device; the person's device stays, and button 3 works |
| F4 | F3 in a loop for 10 s, then `grassfield-passkeys --off` and `--on` | the socket still listens; the device comes |
| F5 | button 3 refused four times within a minute | the fourth alert comes after 10 s |
| F6 | passkeys off, a file `f6.py` with the lines under this table, then `python3 f6.py` | `b'\x01'`, then `refused: Operation not permitted`, then the device is there until Enter |
| F7 | F6 again without Enter; Change User, and log in as a **second account**; there: `ls /sys/bus/hid/devices; systemctl list-units 'grassfield-passkeys-broker@*'` | no device `0006:*` and no broker of the first person any more, at once |
| F8 | still there: `grassfield-passkeys --on`, then C1 and C2; then back to the first account | a device within a few seconds, and passkeys of their own; back in the first session, `--on` gives it its device again |
| F9 | in the first account, on a keyring that has a password: `secret-tool lock`, button 3, Cancel in the Vault's prompt, reload the page; four times without a pause | the page waits each time, with no refusal of ours; the fourth prompt comes 10 s after the page was reloaded; never two prompts |

```
import socket
s = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
s.connect("/run/grassfield-passkeys/broker.sock")
print(s.recv(64))
try:
    socket.send_fds(s, [bytes(64)], [0])
    print("taken")
except PermissionError as error:
    print("refused:", error.strerror)
input()
```

## G. Off again

`grassfield-passkeys --list` (names, no key), `--rename ID` with a name typed, `--forget ID`, then `--off`: the table of A. Then remove the package: no socket, no broker, no file under `/run/grassfield-passkeys`.
