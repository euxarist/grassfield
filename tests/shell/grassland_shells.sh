#!/usr/bin/env bash
# What `grassland` puts in a person's shell (docs/specs/grassland.md GL40 to GL42; packaging/store/shell/), against a stand-in for the
# command: the words of Tab reach the line as words, never as code; the help for a missing command, and what `dnf` answers; a handler the
# person wrote stays. bash always; fish and zsh where they are installed. The real command in a terminal: tests/integration/grassland.sh.
#   tests/shell/grassland_shells.sh
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel) || exit 1
src=$root/packaging/store/shell
fails=0
ok() { echo "PASS: $*"; }
bad() { echo "FAIL: $*"; fails=$((fails + 1)); }
same() { [[ $2 == "$3" ]] && ok "$1" || bad "$1: «$2», expected «$3»"; }
work=$(mktemp -d "${TMPDIR:-/tmp}/grassland-shells.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT
export HOME=$work/home GRASSFIELD_SESSION=1 LC_ALL=C.UTF-8 TERM=dumb
unset XDG_CONFIG_HOME XDG_DATA_HOME BASH_ENV ENV ZDOTDIR
mkdir -p "$HOME/.config/fish/functions" "$work/bin"
cat >"$work/bin/grassland" <<'EOF'
#!/bin/sh
case $1 in
  --complete) shift; for last in "$@"; do :; done
    printf '%s\n' 'Google Meet' 'Mail$(touch PWNED)' "It's;x" plain | while IFS= read -r w; do case $w in "$last"*) printf '%s\n' "$w" ;; esac; done ;;
  --missing-command) echo "missing: $2" >&2; exit 127 ;;
  --as-dnf) shift; echo "dnf said: $# $*"; exit 7 ;;
esac
EOF
chmod +x "$work/bin/grassland"
for f in grassland.bash missing-command.bash missing-command.fish grassland.zsh _grassland grassland-completions.fish; do
  sed "s#/usr/bin/grassland#$work/bin/grassland#g" "$src/$f" >"$work/$f"
done
export PATH=$work/bin:$PATH
cd "$work" || exit 1

tab() { # the words typed, as bash holds them -> the candidates, one a line
  bash --norc -c '. ./grassland.bash; COMP_WORDS=(grassland "$@"); COMP_CWORD=$#; _grassland; ((${#COMPREPLY[@]})) && printf "%s\n" "${COMPREPLY[@]}"' _ "$@" 2>&1
}
same "bash: a name of two words is one word" "$(tab remove Goo)" 'Google\ Meet'
same "bash: … typed with its backslash too" "$(tab remove 'Google\ M')" 'Google\ Meet'
same "bash: … and with an opening quote" "$(tab remove '"Google M')" 'Google\ Meet'
same "bash: an ordinary name is left as it is" "$(tab remove pl)" plain
eval "set -- $(tab remove Mai)" # what the shell does with the line
same "bash: a name that is code stays a name" "$#:$1" '1:Mail$(touch PWNED)'
eval "set -- $(tab remove It)"
same "bash: … with a quote and a semicolon" "$#:$1" "1:It's;x"
[[ ! -e PWNED ]] && ok "bash: and nothing ran" || bad "bash: a completed name ran a command"

run() { bash --norc -ic "$1" 2>&1 </dev/null | grep -v 'job control\|ioctl'; }
same "bash: a missing command" "$(run '. ./missing-command.bash; gl-none; echo $?')" $'missing: gl-none\n127'
same "bash: dnf, its words and its code" "$(run '. ./missing-command.bash; hash -r; PATH=./bin:/nowhere; /bin/true; dnf install "a b"; echo $?')" $'dnf said: 2 install a b\n7'
same "bash: a handler that is there stays" "$(run 'command_not_found_handle() { echo mine; }; . ./missing-command.bash; gl-none')" mine
[[ -z $(bash --norc -c '. ./missing-command.bash; declare -F command_not_found_handle') ]] && ok "bash: nothing in a script" || bad "bash: the help is there in a script"
[[ ! -e $root/packaging/session-bin/dnf ]] && ok "no program is named dnf: a script that looks for it finds none" ||
  bad "packaging/session-bin/dnf: scripts would take this system for Fedora"

if command -v fish >/dev/null; then
  # A session that is not Grassfield's until the test says so: an installed grassland's own file does nothing. fish shows where in the
  # command a missing one is: not looked at.
  run() { GRASSFIELD_SESSION='' fish -ic "set -gx GRASSFIELD_SESSION 1; $1" 2>&1 </dev/null | sed '/^fish: *$/,/\^~*\^/d'; }
  same "fish: a missing command" "$(run 'source ./missing-command.fish; gl-none; echo $status')" $'missing: gl-none\n127'
  same "fish: dnf and its words" "$(run 'source ./missing-command.fish; set PATH ./bin /usr/bin; dnf install "a b"')" 'dnf said: 2 install a b'
  same "fish: a handler written in this shell stays" "$(run 'function fish_command_not_found; echo mine; end; source ./missing-command.fish; gl-none')" mine
  same "fish: a name that is code stays a name" "$(run 'source ./grassland-completions.fish; complete --escape -C "grassland remove Mai"')" 'Mail\$\(touch\ PWNED\)'
  printf 'function fish_command_not_found\n  echo of the person\nend\n' >"$HOME/.config/fish/functions/fish_command_not_found.fish"
  same "fish: … and one in the person's folder" "$(run 'source ./missing-command.fish; gl-none')" 'of the person'
else
  echo "SKIP: fish is not installed"
fi
if command -v zsh >/dev/null; then
  run() { zsh -fic "$1" 2>&1 </dev/null; }
  same "zsh: a missing command" "$(run '. ./grassland.zsh; gl-none; echo $?')" $'missing: gl-none\n127'
  same "zsh: dnf, its words and its code" "$(run '. ./grassland.zsh; dnf install "a b"; echo $?')" $'dnf said: 2 install a b\n7'
  same "zsh: a handler that is there stays" "$(run 'command_not_found_handler() { echo mine; }; . ./grassland.zsh; gl-none')" mine
else
  echo "SKIP: zsh is not installed"
fi
[[ ! -e PWNED ]] || bad "a completed name ran a command"
((fails == 0)) && echo "all passed" || { echo "$fails failed"; exit 1; }
