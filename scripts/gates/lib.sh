# Shared helpers of the gate scripts (scripts/gates/*.sh; sourced, not run). Read-only: /proc and the journal only.
# Verdict lines always carry the numbers, the sample counts and the threshold. Exit codes of every gate script:
#   0 PASS   1 FAIL   2 INCONCLUSIVE or usage/environment error (no valid evidence, never a pass)

gate_root() { git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel; }

# utime + stime of a process (clock ticks, whole process), read from /proc/<pid>/stat. The command name (field 2) may
# hold spaces and parentheses: fields are counted after its closing parenthesis.
gate_ticks() { # <pid>
  local stat rest
  local -a f
  stat=$(cat "/proc/$1/stat" 2>/dev/null) || return 1
  rest=${stat##*) }
  read -ra f <<<"$rest"
  [[ -n ${f[12]:-} ]] || return 1
  echo $((f[11] + f[12]))
}

# Start time (ticks since boot, field 22): a pid whose start time changed is another process.
gate_start() { # <pid>
  local stat rest
  local -a f
  stat=$(cat "/proc/$1/stat" 2>/dev/null) || return 1
  rest=${stat##*) }
  read -ra f <<<"$rest"
  [[ -n ${f[19]:-} ]] || return 1
  echo "${f[19]}"
}

gate_comm() { cat "/proc/$1/comm" 2>/dev/null || echo "?"; }

# Resident set size in kB.
gate_rss_kb() { # <pid>
  awk '/^VmRSS:/ {print $2}' "/proc/$1/status" 2>/dev/null
}

# CPU of a process over an interval, in percent of one core.
gate_cpu_pct() { # <ticks delta> <elapsed seconds> <clock ticks per second>
  awk -v d="$1" -v s="$2" -v hz="$3" 'BEGIN { if (s <= 0 || hz <= 0) { print "nan"; exit } printf "%.3f", d / hz / s * 100 }'
}

# True when <a> <= <b> (decimal numbers).
gate_le() { awk -v a="$1" -v b="$2" 'BEGIN { exit !(a <= b) }'; }

# The owner's real Grassfield session: appends its processes to pids[] and labels[] (declared by the caller; read only, nothing is
# signalled). The shell is started by path since GF-115 (`qs -n -c grassfield` matches nothing any more), and the security process
# counts with it (ADR-0041 S2): the units' MainPID, else the exact command lines; then the menu bridge. <gate name>: for its messages.
gate_real_session() {
  local rec p
  for rec in grassfield-shell:/usr/share/grassfield/shell grassfield-security:/usr/share/grassfield/shell/security.qml; do
    p=$(systemctl --user show -p MainPID --value "${rec%%:*}.service" 2>/dev/null)
    [[ $p =~ ^[1-9][0-9]*$ ]] || p=$(gate_find "^/usr/bin/qs -n -p ${rec#*:}\$" | head -n 1)
    if [[ $p =~ ^[1-9][0-9]*$ ]]; then pids+=("$p"); labels+=("${rec%%:*} (real session)"); else echo "$1: no ${rec%%:*} found in this user's processes" >&2; fi
  done
  while read -r p; do [[ -n $p ]] && { pids+=("$p"); labels+=("grassfield-menu-bridge (real session)"); }; done < <(pgrep -u "$(id -u)" -x grassfield-menu-bridge 2>/dev/null)
  [[ " ${labels[*]:-} " == *"grassfield-shell (real session)"* && " ${labels[*]} " == *"grassfield-security (real session)"* ]] ||
    { echo "$1: the shell and the security process are both needed (ADR-0041 S2; run as a bare command, in the session): INCONCLUSIVE" >&2; return 1; }
}
# Prints "<pid> <label>" for every live pid of a name, read-only (pgrep). Never signals anything.
gate_find() { # <pgrep -f pattern>
  command -v pgrep >/dev/null || return 1
  pgrep -u "$(id -u)" -f -- "$1" 2>/dev/null
}
