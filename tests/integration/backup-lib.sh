# Sourced by backup.sh, backup_safety.sh and backup_places.sh: a scratch computer (its home, state, runtime directory and Vault), and the checks. The caller
# sets $t (a scratch folder), $bin and $restic.
# shellcheck shell=bash
fails=0
pass() { printf '  PASS %s\n' "$1"; }
fail() { printf '  FAIL %s\n' "$1"; fails=$((fails + 1)); }
is() { if [[ $2 == "$3" ]]; then pass "$1"; else fail "$1: \"$2\", not \"$3\""; fi; }
ok() { if "${@:2}"; then pass "$1"; else fail "$1"; fi; }

# One computer.
computer() {
  c=$t/$1
  home=$c/home
  mkdir -p "$home" "$c/run"
  chmod 700 "$c/run"
  [[ -e $c/machine-id ]] || od -An -N16 -tx1 /dev/urandom | tr -d ' \n' >"$c/machine-id"
}
gb() {
  env -i PATH="$PATH" HOME="$home" XDG_RUNTIME_DIR="$c/run" LANG=C.UTF-8 GRASSFIELD_DEV=1 GRASSFIELD_LANG=en \
    GRASSFIELD_BACKUP_VAULT="$c/vault.json" GRASSFIELD_BACKUP_RESTIC="$restic" GRASSFIELD_POWER_SUPPLY="$c/power" \
    GRASSFIELD_BACKUP_MACHINE_ID="$c/machine-id" GRASSFIELD_BACKUP_METERED="${metered:-}" GRASSFIELD_BACKUP_MOUNTINFO="${mountinfo:-}" GRASSFIELD_BACKUP_RUN_LIMIT="${limit:-}" ${preload:+LD_PRELOAD="$preload" RENAMES="${renames:-}"} "$bin" "$@"
}
json() { jq -r "$1" "$home/.local/state/grassfield/backup.json"; }
mode() { stat -c %a "$1"; }
key() { jq -r --arg i "$1" '.[$i] | fromjson | .key' "$c/vault.json"; }
# edit FILTER: backup.json through jq, as if time had gone or another version had written it.
edit() { jq "$@" "$home/.local/state/grassfield/backup.json" >"$c/edited" && cat "$c/edited" >"$home/.local/state/grassfield/backup.json"; }
# want PLACE SNAPSHOT new|place ITEMS: the restore that the next run-restore does.
want() { gb restore <<<"$(jq -nc --arg d "$1" --arg s "$2" --arg m "$3" --argjson i "$4" '{destination:$d,snapshot:$s,mode:$m,items:$i}')"; }
