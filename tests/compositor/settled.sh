# shellcheck shell=bash
# Sourced by the nested scenarios: waits for a window, not for a time (a computer without a graphics card needs several seconds where
# another needs a tenth of one). The caller has $root (the repository) and runs in the nested session.
#
#   settled <jq condition on a window of hyprctl clients> [seconds]
#     the window is there, and at the same place, size and workspace three times in a row, 0.2 s apart (20 s at most)
#       settled '.title == "gf-place-small"'       settled ".pid == $pid"
#   gone <jq condition> [seconds]                  no window answers to it any more
settled() {
  local last="" now same=0 n
  for n in $(seq 1 $((${2:-20} * 5))); do
    now=$(timeout 5 "$root/scripts/nestctl" -j clients 2>/dev/null | jq -c "[.[] | select($1) | [.address, .at, .size, .fullscreen, .workspace.name]]" 2>/dev/null)
    if [[ -n $now && $now != "[]" && $now == "$last" ]]; then
      same=$((same + 1))
      ((same >= 2)) && return 0
    else
      same=0
    fi
    last=$now
    sleep 0.2
  done
  return 1
}
gone() {
  local n
  for n in $(seq 1 $((${2:-20} * 5))); do
    [[ $(timeout 5 "$root/scripts/nestctl" -j clients 2>/dev/null | jq "[.[] | select($1)] | length" 2>/dev/null) == 0 ]] && return 0
    sleep 0.2
  done
  return 1
}
