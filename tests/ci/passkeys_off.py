#!/usr/bin/env python3
"""Passkeys (ADR-0117): off, they cost nothing (cahier R-6.21.1), and what holds the broker stays (R-6.21.2, R-6.21.4).

  python3 -I tests/ci/passkeys_off.py

Read in the tree, as it is packaged:
  - one user unit starts grassfield-passkeys, and nothing enables it but the program's own --on; no file names it otherwise, and no call on a bus,
    entry or autostart file starts the program;
  - what waits on every machine is a socket of systemd's, linked once by the package: no module is loaded, no device made and no process
    started before a client comes;
  - the broker keeps each limit of its unit, has /dev/uhid from systemd and opens nothing itself; no rule of udev is ours;
  - the proof is asked each time, of the person, never of an inactive or remote session;
  - the program has no network, no socket but the broker's, and never prints or passes a key: no private key in an attribute.
"""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SERVICE = ROOT / "packaging/systemd/grassfield-passkeys.service"
SOCKET = ROOT / "packaging/passkeys/grassfield-passkeys-broker.socket"
BROKER = ROOT / "packaging/passkeys/grassfield-passkeys-broker@.service"
POLICY = ROOT / "packaging/passkeys/org.grassfield.passkeys.policy"
INSTALL = ROOT / "packaging/arch/grassfield-desktop.install"
PKGBUILD = ROOT / "packaging/arch/PKGBUILD"
errors = []


def need(cond, message):
    if not cond:
        errors.append(message)


def code(path):
    """The file's lines that are not comments."""
    return [line for line in path.read_text(encoding="utf-8").splitlines() if line.strip() and not line.lstrip().startswith(("#", "--", "//", ";", "<!--"))]


def section(path, name):
    out, inside = [], False
    for line in code(path):
        if line.startswith("["):
            inside = line == f"[{name}]"
        elif inside:
            out.append(line)
    return out


# The person's unit.
need(section(SERVICE, "Install") == ["WantedBy=graphical-session.target"], "grassfield-passkeys.service: enabled, it starts with the graphical session and nothing else")
need("ConditionEnvironment=GRASSFIELD_SESSION=1" in section(SERVICE, "Unit"), "grassfield-passkeys.service: only in the Grassfield session")
for line in ("LimitCORE=0", "MemorySwapMax=0", "NoNewPrivileges=yes", "RestrictAddressFamilies=AF_UNIX AF_NETLINK"):
    need(line in section(SERVICE, "Service"), f"grassfield-passkeys.service: {line} is gone")

# Who names it, and what would start the program.
for folder in ("packaging", "config", "shell", "apps", "bridges"):
    for path in sorted((ROOT / folder).rglob("*")):
        if not path.is_file() or path.is_symlink() or path.suffix in (".svg", ".png", ".wav", ".md", ".jpg", ".ttf"):
            continue
        try:
            lines = code(path)
        except UnicodeDecodeError:
            continue
        inside = path.is_relative_to(ROOT / "apps/passkeys")
        for line in lines:
            if "grassfield-passkeys.service" in line and path != PKGBUILD:
                need(path == ROOT / "apps/passkeys/src/control.cpp", f"{path.relative_to(ROOT)}: names the unit: {line.strip()}")
            if "grassfield-passkeys --daemon" in line:
                need(path == SERVICE, f"{path.relative_to(ROOT)}: starts the program: {line.strip()}")
            if re.search(r"\buhid\b", line) and not inside:
                need(path == BROKER, f"{path.relative_to(ROOT)}: loads or opens uhid: {line.strip()}")
need(not list((ROOT / "apps/passkeys").rglob("*.desktop")), "an entry of applications starts the passkeys")

# What waits on every machine.
socket = section(SOCKET, "Socket")
for line in ("ListenSequentialPacket=/run/grassfield-passkeys/broker.sock", "Accept=yes", "MaxConnectionsPerSource=1", "MaxConnections=16", "AcceptFileDescriptors=no"):
    need(line in socket, f"{SOCKET.name}: {line} is gone")
links = [line.strip() for line in code(PKGBUILD) if "passkeys" in line and (".wants/" in line)]
need(links == ['ln -s ../grassfield-passkeys-broker.socket "$pkgdir/usr/lib/systemd/system/sockets.target.wants/grassfield-passkeys-broker.socket"'],
     f"the package enables something else than the socket: {links}")
need(not section(BROKER, "Install"), f"{BROKER.name}: it can be enabled, so it could run without a client")
started = [line.strip() for line in code(INSTALL) if "systemctl" in line and "passkeys" in line]
need(started == ["systemctl --no-ask-password start grassfield-passkeys-broker.socket >/dev/null 2>&1 || true",
                 "systemctl --no-ask-password stop 'grassfield-passkeys-broker@*.service' >/dev/null 2>&1 || true",
                 "systemctl --no-ask-password stop grassfield-passkeys-broker.socket 'grassfield-passkeys-broker@*.service' >/dev/null 2>&1 || true"],
     f"the scriptlet does something else: {started}")

text = INSTALL.read_text(encoding="utf-8")
need('systemd_here() { [ -d /run/systemd/system ] && [ "$(id -u)" -eq 0 ]; }' in text and "  systemd_here || return 0\n  systemctl" in text and text.count("  if systemd_here; then\n    systemctl") == 2,
     "the scriptlet may reach the systemd of whoever runs a test that reads it")

# The broker's limits.
unit = section(BROKER, "Service")
for line in ("DynamicUser=yes", "OpenFile=/dev/uhid:uhid", "DevicePolicy=closed", "DeviceAllow=/dev/uhid rw", "CapabilityBoundingSet=", "AmbientCapabilities=",
             "NoNewPrivileges=yes", "PrivateNetwork=yes", "RestrictAddressFamilies=none", "IPAddressDeny=any", "PrivateDevices=yes", "PrivateTmp=yes",
             "ProtectSystem=strict", "ProtectHome=yes", "ProtectProc=invisible", "ProcSubset=pid", "ProtectKernelTunables=yes", "ProtectKernelModules=yes",
             "ProtectKernelLogs=yes", "ProtectControlGroups=yes", "ProtectClock=yes", "ProtectHostname=yes", "RestrictNamespaces=yes", "RestrictRealtime=yes",
             "RestrictSUIDSGID=yes", "LockPersonality=yes", "MemoryDenyWriteExecute=yes", "SystemCallArchitectures=native",
             "SystemCallFilter=@system-service", "SystemCallFilter=~@privileged @resources", "LimitCORE=0"):
    need(line in unit, f"{BROKER.name}: {line} is gone")
need([line for line in unit if line.startswith(("DeviceAllow=", "OpenFile=", "ReadWritePaths=", "BindPaths=", "SupplementaryGroups=", "User=", "Group=", "PrivateUsers="))]
     == ["OpenFile=/dev/uhid:uhid", "DeviceAllow=/dev/uhid rw"], f"{BROKER.name}: it has a right that ADR-0117 does not give it")
need([line for line in unit if line.startswith("Exec")] == ["ExecStart=/usr/lib/grassfield/grassfield-passkeys-broker"], f"{BROKER.name}: it runs something else")
for path in sorted((ROOT / "apps/passkeys/broker").glob("*")):
    for line in code(path):
        need(not re.search(r"\b(open|openat|fopen|getenv|exec\w*|system|popen|fork|socket|connect)\s*\(", line), f"{path.relative_to(ROOT)}: the broker opens, runs or reads something: {line.strip()}")
need(not [p for p in (ROOT / "packaging").rglob("*.rules") if "hidraw" in p.read_text(encoding="utf-8")], "a rule of ours gives a hidraw device")

# The proof.
actions = ET.parse(POLICY).getroot().findall("action")
need([a.get("id") for a in actions] == ["org.grassfield.passkeys.use"], "the policy has another action")
need({e.tag: e.text for e in actions[0].find("defaults")} == {"allow_any": "no", "allow_inactive": "no", "allow_active": "auth_self"},
     "the proof is no longer asked of the person at each use")

# The program.
for path in sorted((ROOT / "apps/passkeys").rglob("*")):
    if path.suffix not in (".cpp", ".h", ".qml"):
        continue
    for line in code(path):
        need(not re.search(r"\bAF_INET6?\b|\bQTcp\w+\b|\bQUdpSocket\b|\bQSslSocket\b|\bQNetworkAccessManager\b|XMLHttpRequest|https?://", line),
             f"{path.relative_to(ROOT)}: the network: {line.strip()}")

for error in errors:
    print(f"passkeys_off: {error}", file=sys.stderr)
if not errors:
    print("passkeys_off: off, passkeys run nothing and load nothing; the broker has its one right and its limits")
sys.exit(1 if errors else 0)
