#!/usr/bin/env python3
"""The passwords between devices (ADR-0120): off, nothing of it runs (cahier R-6.20.7), and what holds the short run stays.

  python3 -I tests/ci/passwords_sync_off.py

Read in the tree, as it is packaged:
  - the package installs the three user units and enables none: only the app names them, when the person turns this on or off;
  - the short run is one process that ends, in the Grassfield session only, with no network, no core file, nothing in the swap and no way to
    ask for the Vault to be opened;
  - turning it on and off is a question of its own, asked each time, never of an inactive or remote session;
  - the app has no network code.
"""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
UNITS = ROOT / "packaging/systemd"
NAME = "grassfield-passwords-sync"
APP = ROOT / "apps/passwords"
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


service, timer, path_unit = (UNITS / f"{NAME}.{kind}" for kind in ("service", "timer", "path"))
for unit in (service, timer, path_unit):
    for line in ("PartOf=graphical-session.target", "Requisite=graphical-session.target", "ConditionEnvironment=GRASSFIELD_SESSION=1"):
        need(line in section(unit, "Unit"), f"{unit.name}: {line} is gone")
need(not section(service, "Install"), f"{service.name}: only the timer and the path unit start it")
for unit in (timer, path_unit):
    need(section(unit, "Install") == ["WantedBy=graphical-session.target"], f"{unit.name}: enabled, it starts with the graphical session and nothing else")
for line in ("Type=oneshot", "ExecStart=/usr/bin/grassfield-passwords --sync", "LimitCORE=0", "MemorySwapMax=0", "NoNewPrivileges=yes", "RestrictAddressFamilies=AF_UNIX AF_NETLINK", "UMask=0077"):
    need(line in section(service, "Service"), f"{service.name}: {line} is gone")
need(any(line.startswith("TimeoutStartSec=") for line in section(service, "Service")), f"{service.name}: a run has an end")

# Who names the units.
for folder in ("packaging", "config", "shell", "apps", "bridges", "scripts"):
    for path in sorted((ROOT / folder).rglob("*")):
        if not path.is_file() or path.is_symlink() or path.suffix in (".svg", ".png", ".wav", ".md", ".jpg", ".ttf") or path in (service, timer, path_unit):
            continue
        try:
            lines = code(path)
        except UnicodeDecodeError:
            continue
        for line in lines:
            if NAME not in line:
                continue
            where = path.relative_to(ROOT).as_posix()
            need(where in ("apps/passwords/src/devices.cpp", "packaging/arch/PKGBUILD"), f"{where} names {NAME}: only the app turns it on")
            if where == "packaging/arch/PKGBUILD":
                need("wants" not in line and "enable" not in line, f"{where}: the package enables {NAME}")

# The question.
actions = {action.get("id"): action.find("defaults") for action in ET.parse(ROOT / "packaging/passwords/org.grassfield.passwords.policy").getroot().iter("action")}
for name, active in (("reveal", "auth_self_keep"), ("export", "auth_self"), ("devices", "auth_self"), ("setup-key", "auth_self")):
    defaults = actions.get(f"org.grassfield.passwords.{name}")
    if defaults is None:
        errors.append(f"org.grassfield.passwords.{name} is gone")
        continue
    need((defaults.findtext("allow_any"), defaults.findtext("allow_inactive"), defaults.findtext("allow_active")) == ("no", "no", active), f"org.grassfield.passwords.{name}: {active} for the active session, never otherwise")

# No network, and the short run never asks for the Vault.
sources = {path: "\n".join(code(path)) for path in sorted((APP / "src").iterdir())}
for path, text in sources.items():
    need(not re.search(r"Qt6?Network|QNetwork|QTcp|QUdp|QSsl|QWebSocket|<sys/socket\.h>|<curl/|openssl/ssl\.h", text), f"{path.name}: network code")
need("Network" not in "\n".join(code(APP / "CMakeLists.txt")), "apps/passwords/CMakeLists.txt links the network")
for name in ("sync.cpp", "synconce.cpp", "syncplan.cpp"):
    need(not re.search(r"[vV]ault\s*(?:->|\.)\s*unlock", sources[APP / "src" / name]), f"{name} asks for the Vault to be opened")

if errors:
    print("\n".join(f"passwords_sync_off: {error}" for error in errors))
    sys.exit(1)
print("passwords_sync_off: off, nothing of the synchronisation runs")
