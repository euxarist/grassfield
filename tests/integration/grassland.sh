#!/usr/bin/env bash
# grassland on a real Arch system (docs/specs/grassland.md GL3, GL12 to GL21, GL37; ADR-0108): built from this tree in a throwaway container, with
# the real pacman, the real sudo asking for a password, the real mirrors and small packages of Arch's own; the questions answered in a
# pseudo-terminal. There is no systemd there, so the root program runs in place: its unit is tests/shell/grassland_helper.sh's and
# the owner's machine. The refusals on fixtures: tests/unit/grassland. Flathub: tests/integration/store_flatpak.sh runs the same Store commands.
#   tests/integration/grassland.sh        about four minutes, the build included
# HTTPS_PROXY and the like are passed through, and GRASSFIELD_TEST_CA, when set, is the container's CA bundle. Exit 0: all PASS, or SKIP without
# docker; 1: a FAIL; 2: usage.
set -uo pipefail

IMAGE=archlinux:base@sha256:52dfbd5afb23a220d5ee92dafcb4c788d96c026ed04179890c23adef4c897fa0

if [[ ${1:-} != --inside ]]; then
  (($# == 0)) || { echo "usage: grassland.sh" >&2; exit 2; }
  root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel) || exit 2
  . "$root/tests/integration/container.sh" || exit 2
  gf_have_docker || { echo "SKIP: no docker daemon (this test runs only in a throwaway container)"; exit 0; }
  gf_container_init "$root" || exit 2
  gf_standard auto || exit 2
  gf_container_run "$IMAGE" bash /src/tests/integration/grassland.sh --inside
  exit $?
fi

[[ -f /.dockerenv && $(id -u) == 0 && -f /src/packaging/store/grassland-helper ]] || { echo "refused: runs only as root inside a throwaway container (/src)"; exit 2; }

W=/work
mkdir -p "$W" && chmod 1777 "$W"
fails=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }
say() { printf '\n== %s\n' "$*"; }
quiet() { "$@" >>"$W/log" 2>&1; }
installed() { pacman -Q "$1" >/dev/null 2>&1; }
reason() { LC_ALL=C pacman -Qi "$1" | sed -n 's/^Install Reason *: //p'; }

say "setup: the system up to date, the build, the real root program"
sed -i 's/^#\?DisableSandbox.*//; /^\[options\]/a DisableSandbox' /etc/pacman.conf
grep '^NoExtract' /etc/pacman.conf >"$W/noextract"; sed -i '/^NoExtract/d' /etc/pacman.conf
# A second mirror behind the image's own: some networks reach only one of them.
echo 'Server = https://geo.mirror.pkgbuild.com/$repo/os/$arch' >>/etc/pacman.d/mirrorlist
quiet pacman-key --init
quiet pacman-key --populate archlinux
quiet pacman -Syu --noconfirm || { echo "FAIL: pacman -Syu"; tail -5 "$W/log"; exit 1; }
quiet pacman -S --noconfirm --needed base-devel git python sudo qt6-base qt6-declarative qt6-tools flatpak archlinux-appstream-data bash-completion fish zsh || { echo "FAIL: tools"; tail -5 "$W/log"; exit 1; }
useradd -m alice && echo 'alice:test-only-password' | chpasswd
# sudo asks each time; pacman keeps the proxy of this container (a real system has none, or its own sudoers for it).
printf 'alice ALL=(ALL) ALL\nDefaults:alice timestamp_timeout=0\n' >/etc/sudoers.d/alice
cp -R /src /home/alice/repo && chown -R alice: /home/alice/repo
runuser -u alice -- env HOME=/home/alice bash -c 'cd ~/repo && git config --global safe.directory "*" && apps/store/cli/build-direct.sh' >>"$W/log" 2>&1 ||
  { echo "FAIL: the build"; tail -20 "$W/log"; exit 1; }
install -Dm755 /home/alice/repo/.dev/build/grassland /usr/bin/grassland
install -Dm755 /src/packaging/store/grassland-helper /usr/lib/grassfield/grassland-helper
install -Dm644 -t /usr/share/grassfield/store /src/packaging/store/fedora-names.json
install -d /usr/share/omarchy/install
printf 'chromium\nmpv\n' >/usr/share/omarchy/install/omarchy-base.packages
: >/usr/share/omarchy/install/omarchy-other.packages
if [[ -n ${HTTPS_PROXY:-} ]]; then
  # The root program runs with an empty environment: here alone, pacman finds the proxy by itself.
  mv /usr/bin/pacman /usr/bin/pacman.real
  printf '#!/bin/bash\nexport https_proxy=%q\nexec -a pacman /usr/bin/pacman.real "$@"\n' "$HTTPS_PROXY" >/usr/bin/pacman
  chmod 755 /usr/bin/pacman
fi

# grassland as a person types it: a terminal of 80 columns, answers given when their question is there. Its words in $said, its code in $code.
cat >"$W/typed.py" <<'PY'
import os, pty, re, select, struct, sys, termios, fcntl, time
answers = [a.split("=>", 1) for a in sys.argv[2:]]
pid, fd = pty.fork()
if pid == 0:
    os.execvp("/bin/bash", ["bash", "-c", sys.argv[1]])
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 40, 80, 0, 0))
out, seen, start = b"", 0, time.time()
while time.time() - start < 90:
    if select.select([fd], [], [], 0.2)[0]:
        try:
            data = os.read(fd, 65536)
        except OSError:
            break
        out += data
    if answers and answers[0][0].encode() in out[seen:]:
        seen = len(out)
        time.sleep(0.3)
        os.write(fd, answers.pop(0)[1].encode().decode("unicode_escape").encode())
else:
    print("(nothing more after 90 s: stopped)")
    os.kill(pid, 9)
code = os.waitstatus_to_exitcode(os.waitpid(pid, 0)[1])
text = re.sub(r"\x1b(\]3008;[^\x1b\x07]*(\x1b\\|\x07)|\[[0-9;?]*[a-zA-Z])", "", out.decode("utf-8", "replace"))
print("\n".join(l for l in re.split(r"[\r\n]+", text) if l.strip()))
sys.exit(code if code >= 0 else 128 - code)
PY
type_it() { # command [text=>keys]...
  said=$(runuser -u alice -- env HOME=/home/alice USER=alice LANG=C.UTF-8 python3 "$W/typed.py" "$@" 2>&1)
  code=$?
}
P='password for alice:=>test-only-password\n'
check() { # what, the expected code, a text it says
  [[ $code == "$2" && $said == *"$3"* ]] && pass "$1" || { fail "$1 (code $code)"; printf '%s\n' "$said" | tail -12 | sed 's/^/    /'; }
}

say "install and remove"
type_it 'grassland install tree' 'Turn it on?=>n\n' 'Continue?=>n\n'
check "Flathub is offered at the first install" 1 "is not offered again"
check "no: nothing is installed" 1 "Nothing was changed."
type_it 'grassland install tree' 'Continue?=>y\n' "$P"
check "tree, with the password asked by sudo" 0 "Installed: tree"
installed tree && [[ $(reason tree) == Explicitly* ]] && pass "… is there, as the person's own" || fail "tree is not installed as asked for"
type_it 'grassland remove tree' 'Continue?=>y\n' 'password=>wrong\n' 'password=>wrong\n' 'password=>wrong\n'
check "a wrong password changes nothing" 1 "Not authorized: nothing was changed."
faillock --user alice --reset # three wrong passwords lock the account for ten minutes on Arch
type_it 'grassland remove tree' 'Continue?=>y\n' "$P"
check "remove" 0 "Removed: tree"
installed tree && fail "tree is still installed" || pass "… it is gone"
type_it 'grassland install fd-find ripgrep' 'Continue?=>y\n' "$P"
check "a name of Fedora's (fd-find)" 0 "Installed: fd"
type_it 'grassland mark dependency ripgrep' "$P"
[[ $(reason ripgrep) == *dependency* ]] && pass "mark dependency" || fail "mark dependency: $(reason ripgrep) ($said)"
type_it 'grassland autoremove' 'Continue?=>y\n' "$P"
installed ripgrep && fail "autoremove left ripgrep" || pass "autoremove takes what nothing needs"

say "what is never done"
type_it 'grassland remove bash'
check "a part of the system" 1 "part of the system"
type_it 'grassland remove pcre2'
check "what a part of the system needs" 1 "nothing was changed"
type_it 'grassland install ./x.rpm'
check "a file" 1 "is a file or an address"
type_it 'grassland install no-such-package-here'
check "an unknown name" 1 "no-such-package-here"
said=$(runuser -u alice -- env HOME=/home/alice grassland install tree </dev/null 2>&1); code=$?
check "nobody to answer" 1 "add -y"
said=$(grassland install tree 2>&1); code=$?
check "as root" 1 "does not run as the administrator"

say "a conflict and a swap"
type_it 'grassland install lsd' 'Continue?=>y\n' "$P"
type_it 'grassland swap lsd tree' 'Continue?=>y\n' "$P"
check "swap of two that can live together" 0 "tree took the place of lsd."
[[ $said == *"nothing else needs them"*libgit2*"Continue?"* ]] && pass "… what leaves too is named first" || fail "swap lsd tree: $said"
installed lsd || installed libgit2 && fail "lsd or libgit2 is still there" || pass "… and has left"
type_it 'grassland install vim' 'Continue?=>y\n' "$P"
type_it 'grassland install gvim'
check "gvim beside vim: said before any download" 1 "grassland swap vim gvim"
type_it 'grassland swap vim gvim' 'Continue?=>y\n' "$P"
check "swap" 0 "gvim took the place of vim."
[[ $(pacman -Qq vim) == gvim ]] && pass "… one for the other" || fail "swap left both, or none"

say "a stop while it downloads, and the lock"
type_it 'grassland install libreoffice-fresh' 'Continue?=>y\n' "$P" 'MB of=>\x03'
check "Ctrl+C: 130 and nothing changed" 130 "Stopped: nothing was changed."
installed libreoffice-fresh && fail "libreoffice-fresh was installed" || pass "… it is not installed"
[[ -e /var/lib/pacman/db.lck ]] && fail "pacman's lock was left" || pass "… and no lock is left"
type_it 'grassland clean' "$P"
check "clean" 0 "Space freed"

say "history, doctor and the lock a cut installation leaves"
type_it 'grassland history'
check "history names what was typed" 0 "installed: gvim"
type_it 'grassland history undo last' 'Continue?=>n\n'
check "undo goes by the ordinary plan" 1 "Nothing was changed."
type_it 'grassland doctor' 'Reinstall them now?=>n\n'
check "doctor sees the files this image came without" 1 "Files are missing from installed packages"
sed -i "/^\[options\]/r $W/noextract" /etc/pacman.conf # as the image was: left out on purpose
type_it 'grassland doctor'
check "doctor on a sound system" 0 "No fault found."
: >/var/lib/pacman/db.lck
type_it 'grassland doctor' 'Remove the lock?=>y\n' "$P"
check "doctor removes a lock that nobody holds" 0 "The lock is gone"
[[ -e /var/lib/pacman/db.lck ]] && fail "the lock is still there" || pass "… it is gone"

say "the shells"
S=/src/packaging/store/shell
install -Dm644 "$S/grassland.bash" /usr/share/bash-completion/completions/grassland
install -Dm644 "$S/_grassland" /usr/share/zsh/site-functions/_grassland
install -Dm644 "$S/grassland-completions.fish" /usr/share/fish/vendor_completions.d/grassland.fish
install -Dm644 "$S/missing-command.bash" /usr/share/bash-completion/startup/grassland.bash
install -Dm644 "$S/missing-command.fish" /usr/share/fish/vendor_conf.d/grassland.fish
install -Dm644 -t /usr/share/grassfield/store "$S/grassland.zsh"
bc='. /usr/share/bash-completion/bash_completion'
missing="convert is not installed. To install it: grassland install imagemagick"
type_it "GRASSFIELD_SESSION=1 bash --norc -ic '$bc; convert; echo code \$?'"
check "bash: a missing command, at a prompt" 0 "$missing"
[[ $said == *"code 127"* ]] && pass "… and its code stays 127" || fail "the code of a missing command: $said"
type_it "bash --norc -ic '$bc; convert'"
[[ $said != *grassland* ]] && pass "bash: nothing outside a Grassfield session" || fail "the help spoke in another session: $said"
type_it "GRASSFIELD_SESSION=1 bash -c convert"
[[ $said != *grassland* ]] && pass "bash: nothing in a script" || fail "the help spoke in a script: $said"
type_it "GRASSFIELD_SESSION=1 bash --norc -ic '$bc; COMP_WORDS=(grassland install ripg); COMP_CWORD=2; _comp_load grassland; _grassland; echo \"tab \${COMPREPLY[*]}\"'"
check "bash: Tab" 0 "tab ripgrep"
type_it "GRASSFIELD_SESSION=1 fish -ic 'convert; complete -C\"grassland rem\"; complete -C\"grassland repo enable \"; complete -C\"grassland \"'"
check "fish: a missing command" 0 "$missing"
[[ $said == *remove*flathub*autoremove* ]] && pass "fish: Tab" || fail "fish: Tab ($said)"
type_it "GRASSFIELD_SESSION=1 zsh -fic '. /usr/share/grassfield/store/grassland.zsh; convert'"
check "zsh: a missing command" 127 "$missing"
type_it "zsh -fic 'autoload -Uz compinit && compinit -D && echo \$_comps[grassland]'"
check "zsh: Tab is found" 0 "_grassland"
type_it "GRASSFIELD_SESSION=1 bash --norc -ic '$bc; dnf info tree'" 'Run it?=>y\n'
check "dnf says the same gesture, and runs it" 0 "grassland info tree"
[[ $said == *"2."* ]] && pass "… and the answer is there" || fail "dnf info: $said"
for shell in "fish -ic" "zsh -fic"; do
  type_it "GRASSFIELD_SESSION=1 $shell '$([[ $shell == zsh* ]] && echo '. /usr/share/grassfield/store/grassland.zsh; ')dnf info tree'" 'Run it?=>n\n'
  [[ $said == *"grassland info tree"*"Run it?"* ]] && pass "${shell%% *}: dnf too" || fail "${shell%% *}: dnf: $said"
done
type_it "GRASSFIELD_SESSION=1 bash -c 'command -v dnf || echo none'"
check "a script that looks for dnf finds none" 0 none

say "the names of Fedora are packages of Arch"
quiet pacman -Fy
out=$(cd /home/alice/repo && python3 scripts/dev/fedora-names.py --check 2>&1) && pass "$out" || fail "$out"

echo
((fails == 0)) && { echo "all passed"; exit 0; }
echo "$fails failure(s)"
exit 1
