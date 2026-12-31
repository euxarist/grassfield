#!/bin/sh
# José's key (Voice.qml; docs/specs/jose.md section 6): `start` opens the microphone of the dictation tool the person installed, `stop` closes it. The tool
# writes what it heard where the keyboard is, which is José's field. The one chosen in Omarchy (4.5 and later), else Voxtype: the rule of
# config/hypr/grassfield/bindings.lua for Ctrl-Super-X. Exits 127 when there is none.
case "$1" in start | stop) ;; *) exit 2 ;; esac
if command -v omarchy-dictation >/dev/null 2>&1 && tool=$(omarchy-default-dictation 2>/dev/null) && [ -n "$tool" ] && command -v "$tool" >/dev/null 2>&1; then
  exec omarchy-dictation "$1"
fi
command -v voxtype >/dev/null 2>&1 || exit 127
exec voxtype record "$1"
