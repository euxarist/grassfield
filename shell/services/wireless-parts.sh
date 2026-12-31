#!/bin/sh
# wireless-parts.sh PACKAGE=PROGRAM...: the programs of a wireless display (docs/specs/wireless-display.md WD10a). One line each: "PACKAGE present" (its
# program is there, by its whole path), "PACKAGE offered" (a package repository of this computer has it: Settings can install it) or "PACKAGE none".
# pacman -Sp says what -S would take and takes nothing: no root, no network. A program that another package brought is as present as ours.
for part; do
  if [ -n "${part#*=}" ] && [ -x "${part#*=}" ]; then echo "${part%%=*} present"
  elif timeout 5 pacman -Spdd --noconfirm --print-format %n -- "${part%%=*}" >/dev/null 2>&1 </dev/null; then echo "${part%%=*} offered"
  else echo "${part%%=*} none"; fi
done
