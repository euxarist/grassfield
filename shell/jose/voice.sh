#!/bin/sh
# José's key (Voice.qml; docs/specs/jose.md section 6): `start` opens the microphone of the dictation tool the person installed, `stop` closes it. The tool
# writes what it heard where the keyboard is, which is José's field. `cancel` closes it once that field is gone: Voxtype and Hex then write nothing, another tool is told to stop
# and may write where the keyboard is by then. The one chosen in Omarchy (4.5 and later), else Voxtype: the rule of config/hypr/grassfield/bindings.lua for Ctrl-Super-X.
# Exits 127 when there is none.
case "$1" in start | stop | cancel) ;; *) exit 2 ;; esac
tool=voxtype omarchy=
if command -v omarchy-dictation >/dev/null 2>&1 && chosen=$(omarchy-default-dictation 2>/dev/null) && [ -n "$chosen" ] && command -v "$chosen" >/dev/null 2>&1; then
  tool=$chosen omarchy=1
fi
command -v "$tool" >/dev/null 2>&1 || exit 127
if [ "$1" = cancel ]; then
  case $tool in
    voxtype) voxtype record cancel && exit 0 ;;
    # It gives its words here instead of pasting them (omarchy-dictation-hex), and they are dropped.
    hex) hex dictation stop --print >/dev/null && exit 0 ;;
  esac
  # It has no such order, or an older version refused it: a microphone that closes comes first.
  set -- stop
fi
[ -z "$omarchy" ] || exec omarchy-dictation "$1"
exec voxtype record "$1"
