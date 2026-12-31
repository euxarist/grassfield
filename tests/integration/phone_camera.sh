#!/usr/bin/env bash
# grassfield-phone-camera (ADR-0119; docs/specs/phone-camera.md, "Tests") with a pretend phone (phone_camera.d/phone.py) and a pretend device of
# v4l2loopback (phone_camera.d/loopback.c): who gets in, what a stranger gets, the camera, the documents, its end, and its pace. Nothing real is
# touched: a development process on 127.0.0.1 with folders of its own (ADR-0019), no module of the kernel, no camera.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 1
[[ -n ${GRASSFIELD_PHONE_CAMERA_BIN:-} ]] || apps/phone-camera/build-direct.sh >/dev/null || { echo "FAIL phone_camera: build"; exit 1; }
bin=${GRASSFIELD_PHONE_CAMERA_BIN:-$root/.dev/build/grassfield-phone-camera}
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
gcc -shared -fPIC -O1 -Wall -o "$t/loopback.so" tests/integration/phone_camera.d/loopback.c -ldl || { echo "FAIL phone_camera: the pretend device"; exit 1; }
python3 -I tests/integration/phone_camera.d/phone.py "$bin" "$t/loopback.so" "$@"
