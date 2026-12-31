#!/usr/bin/env bash
# Grassfield Sans and Grassfield Mono from their sources (ADR-0121).
#
#   branding/type/build.sh OUT        writes the twelve files that ui/Grassfield/Ui/fonts/ holds; OUT is a new folder
#
# Needs Python with fonttools, brotli, numpy, scipy, Pillow and hyperglot (branding/type/requirements.txt), and four cores for about
# ten minutes. Nothing of the build is part of the package: the files are committed, and tests/ci/type_files.py holds them.
set -euo pipefail
src=$(cd "$(dirname "$0")/source" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
python=${PYTHON:-python3}
work=$(mktemp -d "${TMPDIR:-/tmp}/grassfield-type.XXXXXX")
trap 'rm -rf "$work"' EXIT
export PYTHONPATH=$src PYTHONDONTWRITEBYTECODE=1
cd "$work"
step() { echo "== $*"; env "${@:1:$#-1}" "$python" "$src/${!#}" >>build.log 2>&1 || { tail -n 20 build.log >&2; exit 1; }; }
step IT= make.py
step IT=1 make.py
step IT= heb/heb.py
step IT= arab/font.py
step IT= mono/mono.py
step IT=1 mono/mono.py
"$python" "$src/finish.py" "$work" "$out"
