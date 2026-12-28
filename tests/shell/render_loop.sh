#!/usr/bin/env bash
# The UI process renders with Qt's basic render loop (stability audit 2026-11-30, 4.1 and 4.2; ADR-0060 amendment of
# 2026-12-01): one graphics context for all its windows, and the memory of an unplugged output's windows comes back (with the
# threaded loop it stayed in the jemalloc arenas of the exited render threads). Quickshell applies `//@ pragma Env` lines of the
# ROOT file read before its first import; the packaged stub root carries the root's `//@` lines (ADR-0056 D-3,
# scripts/dev/migrate-qs-imports.py). Static (data layer):
#   - shell/shell.qml sets QSG_RENDER_LOOP=basic by a pragma line in its header, before any import;
#   - the migration's stub root keeps that line (the script's pragma rule, run on a copy of the root);
#   - the security process's root does not set a render loop (its timers and the lock keep Qt's default, ADR-0065).
# Expected: "render_loop: PASS". Exit 0 PASS, 1 FAIL.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
fail=0
header=$(awk '/^import /{exit} {print}' "$root/shell/shell.qml")
if ! grep -qx '//@ pragma Env QSG_RENDER_LOOP=basic' <<<"$header"; then
  echo "FAIL: shell/shell.qml does not set QSG_RENDER_LOOP=basic in its header (a //@ pragma Env line before the first import)"
  fail=1
fi
# The stub keeps every //@ line of the root (the line the script selects them with).
if ! grep -q 'pragmas = \[l for l in lines if l.startswith("//@")\]' "$root/scripts/dev/migrate-qs-imports.py"; then
  echo "FAIL: scripts/dev/migrate-qs-imports.py no longer carries the root's //@ lines into the stub root"
  fail=1
fi
# Qt's own cache of pipelines and shaders is off in both processes: Qt has the disk confirm it on the GUI thread each time a window goes, so a
# menu that closed stopped the shell behind a busy disk (ADR-0060 amendment of 2026-12-28).
for f in shell security; do
  header=$(awk '/^import /{exit} {print}' "$root/shell/$f.qml")
  for v in QSG_RHI_DISABLE_DISK_CACHE QT_DISABLE_SHADER_DISK_CACHE; do
    grep -qx "//@ pragma Env $v=1" <<<"$header" || { echo "FAIL: shell/$f.qml does not set $v=1 in its header"; fail=1; }
  done
done
if grep -q 'QSG_RENDER_LOOP' "$root/shell/security.qml"; then
  echo "FAIL: shell/security.qml sets a render loop"
  fail=1
fi
((fail == 0)) && echo "render_loop: PASS"
exit "$fail"
