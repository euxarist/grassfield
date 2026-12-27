#!/usr/bin/env bash
# Keyboard input for the NESTED dev compositor only (wraps wtype). Never reaches the owner's session.
# Usage: keys.sh 'text to type'            keys.sh -k Escape            keys.sh -M ctrl -k F3 -m ctrl
# Text goes to wtype; WAYLAND_DISPLAY is always forced to the nested socket. A call made of keys and modifiers alone (-k, -M, -m, -s) goes
# to tests/tools/vkbd, which has the keys where a real keyboard has them: wtype makes a keymap for each call and takes it back at
# once, and Qt looks a shortcut up in the keymap of the moment. An application that is a little late then lost one Ctrl+R in eight.
set -euo pipefail

root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
dev=$root/.dev
# shellcheck source=pidfile.sh
. "$root/scripts/dev/pidfile.sh"
# Only this tree's live nested compositor: a stale socket record may name another worktree's session or be reused.
dev_nested_target "$dev" || exit 1

declare -A mod_keys=([ctrl]=Control_L [shift]=Shift_L [alt]=Alt_L [logo]=Super_L [win]=Super_L)
chord=() a=("$@")
for ((i = 0; i + 1 < ${#a[@]}; i += 2)); do
  v=${a[i + 1]}
  case ${a[i]} in
    -M) [[ -n ${mod_keys[$v]:-} ]] && chord+=(down "${mod_keys[$v]}") && continue ;;
    -m) [[ -n ${mod_keys[$v]:-} ]] && chord+=(up "${mod_keys[$v]}") && continue ;;
    -s) [[ $v =~ ^[0-9]+$ ]] && chord+=(sleep "$v") && continue ;;
    -k)
      # the keys of a us keyboard that need no Shift
      [[ $v =~ ^([a-z0-9]|F[0-9]+|Return|Escape|Tab|space|Left|Right|Up|Down|Home|End|Page_Up|Page_Down|Prior|Next|Delete|Insert|BackSpace|comma|period|minus|equal|slash|grave|semicolon|apostrophe|bracketleft|bracketright|backslash)$ ]] \
        && chord+=(tap "$v") && continue
      ;;
  esac
  chord=()
  break
done
if ((${#chord[@]} > 0 && ${#a[@]} % 2 == 0)); then exec "$root/tests/tools/vkbd/vkbd.sh" "${chord[@]}"; fi
WAYLAND_DISPLAY=$DEV_NESTED_SOCK exec wtype "$@"
