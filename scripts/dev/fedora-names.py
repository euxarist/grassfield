#!/usr/bin/env python3
"""Checks packaging/store/fedora-names.json against Arch's repositories and writes its `commands` (docs/specs/grassland.md GL38, GL40).

  scripts/dev/fedora-names.py --check [--files FOLDER]   every name of the table is a package or a group's member: exit 1 when one is not
  scripts/dev/fedora-names.py --write --files FOLDER     writes `commands` again: what the packages of COMMANDS_OF put in /usr/bin

It needs Arch's pacman and its lists; FOLDER is a pacman database folder with the lists of files (sync/*.files: `pacman -Fy`). Run it on
Arch, or in the container of tests/integration/. A name that Arch dropped is corrected by hand: the table is read by people.
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

TABLE = Path(__file__).resolve().parents[2] / "packaging/store/fedora-names.json"
# The packages whose commands are worth a line at "command not found": common, and with commands that are not named after them. A command
# named as its package needs no line; a library's helpers and a suite's hundred tools are not worth one.
COMMANDS_OF = """
7zip android-tools apache aria2 arp-scan aws-cli-v2 bat bind binutils bluez-utils btrfs-progs cdrtools clang colordiff
containerd cpupower cronie cups curl ddrescue debootstrap diffutils dmidecode dnsmasq docker docker-buildx docker-compose dosfstools
e2fsprogs exfatprogs expect fd ffmpeg file findutils firewalld fuse2 gcc gdb ghostscript git git-delta git-lfs github-cli glab gnupg
go gptfdisk graphicsmagick graphviz helix httpie hugo hyperfine imagemagick inetutils inotify-tools iperf3 iproute2 iptables
iputils iw jdk-openjdk jq kitty kubectl less libnotify libva-utils libvirt lm_sensors lshw lsof lua lynx man-db mariadb-clients
mediainfo mesa-utils moreutils mpv mtr mupdf-tools neovim net-tools nfs-utils nmap nodejs npm ntfs-3g openbsd-netcat openssh openssl
pandoc-cli parallel parted pavucontrol perl perl-image-exiftool php plocate pnpm podman poppler postgresql procps-ng psmisc python
python-pip python-pipx qpdf qemu-img ripgrep rsync ruby rust rustup samba screen shellcheck smartmontools smbclient socat sqlite squashfs-tools
strace subversion sysstat tcpdump texlive-basic texlive-latex tigervnc tk tldr tmux traceroute transmission-cli tree-sitter-cli unzip usbutils uv
v4l-utils valgrind valkey vim virt-install virt-viewer vlc vulkan-tools w3m wget whois wireguard-tools wireless_tools wireshark-cli wl-clipboard
xclip xdg-utils xdg-user-dirs xorg-xauth xorg-xev xorg-xhost xorg-xrandr xorg-xset xorg-xinput xorg-xprop xorg-xkill xorg-xeyes xsel yarn yt-dlp zip
""".split()
COMMAND = re.compile(r"[A-Za-z0-9][A-Za-z0-9._+-]{1,40}\Z")
# The owner of a command that several packages of the list hold: the one a person means.
CHOSEN = {"nc": "openbsd-netcat", "telnet": "inetutils", "ftp": "inetutils", "cargo": "rust", "rustc": "rust", "psql": "postgresql-libs", "mysql": "mariadb-clients",
          "java": "jre-openjdk", "javac": "jdk-openjdk", "exiftool": "perl-image-exiftool"}


def pacman(*args):
    r = subprocess.run(["pacman", *args], capture_output=True, text=True, env={"LC_ALL": "C", "PATH": "/usr/bin"}, check=False)
    return r.stdout


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    what = p.add_mutually_exclusive_group(required=True)
    what.add_argument("--check", action="store_true")
    what.add_argument("--write", action="store_true")
    p.add_argument("--files", help="a pacman database folder with sync/*.files")
    a = p.parse_args()
    table = json.loads(TABLE.read_text(encoding="utf-8"))
    known = set(pacman("-Slq").split())
    if not known:
        sys.exit("fedora-names: pacman lists nothing")
    if a.write:
        if not a.files:
            p.error("--write needs --files")
        missing = [n for n in COMMANDS_OF if n not in known]
        owners = {}
        out = pacman("-Fl", "--dbpath", a.files, "--", *[n for n in COMMANDS_OF if n in known])
        for line in out.splitlines():
            package, _, path = line.partition(" ")
            folder, _, name = path.rpartition("/")
            if folder == "usr/bin" and name != package and COMMAND.match(name):
                owners.setdefault(name, package)
        owners.update({c: o for c, o in CHOSEN.items() if o in known})
        # A command whose own name is a package is found without the table.
        table["commands"] = {c: owners[c] for c in sorted(owners) if c not in known}
        text = json.dumps(table, ensure_ascii=False, indent=1)
        text = re.sub(r"\[\n\s+((?:\"[^\"]*\",?\s*)+)\]", lambda m: "[" + " ".join(m.group(1).split()) + "]", text)
        TABLE.write_text(text + "\n", encoding="utf-8")
        print(f"fedora-names: {len(table['commands'])} commands; not packages any more: {' '.join(missing) or 'none'}")
        return
    wrong = []
    for name, to in table["names"].items():
        for n in [to] if isinstance(to, str) else to:
            if n not in known:
                wrong.append(f"names: {name} -> {n}")
    for name, group in table["groups"].items():
        wrong += [f"groups: {name} -> {n}" for n in group["packages"] if n not in known]
    wrong += [f"commands: {c} -> {n}" for c, n in table["commands"].items() if n not in known]
    print("\n".join(wrong) if wrong else f"fedora-names: {len(table['names'])} names, {len(table['groups'])} groups and {len(table['commands'])} commands, all of them on Arch")
    sys.exit(1 if wrong else 0)


if __name__ == "__main__":
    main()
