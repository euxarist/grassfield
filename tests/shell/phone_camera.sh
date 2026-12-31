#!/usr/bin/env bash
# The phone as a camera in the shell (docs/specs/phone-camera.md; ADR-0119): the REAL PhoneCamera, MenuBridge and panel against
# tests/shell/phone_camera.d/program.py, which stands for grassfield-phone-camera. A dev session under `env -i`, every directory under a
# mktemp -d; nothing listens on the network.
# Plain shell test: prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root"
exec python3 -I tests/shell/phone_camera.d/run.py "$@"
