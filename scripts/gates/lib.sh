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

# The clock ticks of the programs a process started and that have ended (cutime + cstime, fields 16 and 17): not in gate_ticks.
gate_child_ticks() { # <pid>
  local stat rest
  local -a f
  stat=$(cat "/proc/$1/stat" 2>/dev/null) || return 1
  rest=${stat##*) }
  read -ra f <<<"$rest"
  [[ -n ${f[14]:-} ]] || return 1
  echo $((f[13] + f[14]))
}

# How long a process has run, in whole seconds.
gate_age() { # <pid>
  local began up hz
  began=$(gate_start "$1") || return 1
  read -r up _ </proc/uptime || return 1
  hz=$(getconf CLK_TCK)
  awk -v u="$up" -v b="$began" -v h="$hz" 'BEGIN { s = u - b / h; printf "%d", s < 0 ? 0 : s }'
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

# The main process of a unit of this user's session; else, for a session started another way, the oldest process whose whole
# command line is the unit's. Never a process name: the kernel keeps 15 characters of it, and `pgrep -x` finds nothing with more
# (GF-RQ-201: the menu bridge was looked for that way, and never found).
gate_unit_pid() { # <unit name without .service> <command line, exact>
  local p re
  p=$(systemctl --user show -p MainPID --value "$1.service" 2>/dev/null)
  if [[ ! $p =~ ^[1-9][0-9]*$ ]]; then
    re=$(sed 's/[][\\.^$*+?(){}|]/\\&/g' <<<"$2")
    p=$(gate_find "^$re\$" | head -n 1)
  fi
  [[ $p =~ ^[1-9][0-9]*$ ]] && echo "$p"
}

# The owner's real Grassfield session: appends its processes to pids[] and labels[] (declared by the caller; read only, nothing is
# signalled). The shell is started by path since GF-115 (`qs -n -c grassfield` matches nothing any more), and the security process
# counts with it (ADR-0041 S2): both are needed. The menu bridge is added when it runs; a caller that needs it says so with
# "bridge". <gate name>: for its messages.
gate_real_session() { # <gate name> [bridge]
  local rec name p missing=""
  for rec in "grassfield-shell:/usr/bin/qs -n -p /usr/share/grassfield/shell" \
    "grassfield-security:/usr/bin/qs -n -p /usr/share/grassfield/shell/security.qml" \
    "grassfield-menu-bridge:/usr/bin/grassfield-menu-bridge"; do
    name=${rec%%:*}
    if p=$(gate_unit_pid "$name" "${rec#*:}"); then
      pids+=("$p"); labels+=("$name (real session)")
    else
      echo "$1: no ${name} found: ${name}.service has no main process" >&2
      [[ $name == grassfield-menu-bridge && ${2:-} != bridge ]] || missing+=" $name"
    fi
  done
  [[ -z $missing ]] || { echo "$1: needed and not found:${missing} (run it as a bare command, in the session): INCONCLUSIVE" >&2; return 1; }
}

# Prints "<pid> <label>" for every live pid of a name, read-only (pgrep). Never signals anything.
gate_find() { # <pgrep -f pattern>
  command -v pgrep >/dev/null || return 1
  pgrep -u "$(id -u)" -f -- "$1" 2>/dev/null
}

# --- the power a measurement ran on -------------------------------------------------------------------------------------------
# P1, P3 and P5 are measured twice (owner decision Q-164, ADR-0006): on mains with the Balanced profile, and on battery in Low
# Power Mode (the power-saver profile). gate_power prints "<source> <profile>": mains, battery or unknown, then what
# powerprofilesctl says or "unknown". A computer without a battery is on mains. The kernel's own files, read as
# packaging/bin/grassfield-battery-watch reads them: a mouse's or a headset's battery (scope Device) is not the computer's.
# Test hook: GRASSFIELD_POWER_SUPPLY, as there.
gate_power() {
  local dir=${GRASSFIELD_POWER_SUPPLY:-/sys/class/power_supply} s type line=0 battery=0 discharging=0 source=mains profile
  for s in "$dir"/*/; do
    [[ -r $s/type && $(cat "$s/scope" 2>/dev/null) != Device && $(cat "$s/present" 2>/dev/null) != 0 ]] || continue
    type=$(<"$s/type")
    if [[ $type == Battery ]]; then
      battery=1
      [[ $(cat "$s/status" 2>/dev/null) == Discharging ]] && discharging=1
    elif [[ $(cat "$s/online" 2>/dev/null) == 1 ]]; then
      line=1
    fi
  done
  # A weak charger can be online while the battery still discharges: the computer then runs on both, which is neither condition.
  if ((battery && discharging && line)); then source=unknown
  elif ((battery && discharging)); then source=battery
  elif ((battery && !line)); then source=unknown; fi
  profile=$(powerprofilesctl get 2>/dev/null)
  echo "$source ${profile:-unknown}"
}

# Which of the two measurements a "<source> <profile>" is: "mains", "battery", or "none" (neither: no verdict).
gate_condition() { # <gate_power's line>
  case $1 in
    "mains balanced") echo mains ;;
    "battery power-saver") echo battery ;;
    *) echo none ;;
  esac
}

gate_power_text() { # <gate_power's line>
  local source=${1%% *} profile=${1#* }
  case $source in mains) source="on mains" ;; battery) source="on battery" ;; *) source="mains or battery unclear" ;; esac
  case $profile in balanced) profile="Balanced profile" ;; power-saver) profile="Low Power Mode (power-saver)" ;; unknown) profile="profile unknown (powerprofilesctl)" ;; *) profile="$profile profile" ;; esac
  echo "$source, $profile"
}

# Why a measurement on the owner's session has no verdict because of its power, or nothing when it can have one. The thresholds are
# those of mains; the owner has not set those of battery yet. The power is read at the start and at the end: a charger plugged in
# between makes two halves of nothing.
gate_no_verdict() { # <power at the start> <power at the end>
  if [[ $1 != "$2" ]]; then
    echo "the power changed during the measurement: $(gate_power_text "$1"), then $(gate_power_text "$2")"
    return
  fi
  case $(gate_condition "$1") in
    mains) ;;
    battery) echo "$(gate_power_text "$1"): the owner has not set the thresholds on battery yet (Q-164)" ;;
    *) echo "$(gate_power_text "$1"): the gate is measured on mains in Balanced, and on battery in Low Power Mode" ;;
  esac
}
