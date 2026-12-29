#!/usr/bin/env bash
# The finish matrix of docs/design-system.md section 16.2, step 1, as CANDIDATE captures for the owner (UI audit of 2026-12-12,
# D5 and group B). A driver of tests/visual/run.sh, no checks of its own: run as a BARE command on the reference machine, never
# against a real session (run.sh starts and stops its own nested session).
#
#   tests/visual/matrix.sh                       every combination below, every scenario, en and fr
#   tests/visual/matrix.sh --only menubar,dock   some scenarios only (run.sh's names)
#   tests/visual/matrix.sh --scales 1.25 --appearances dark --transparency normal
#
# Combinations: scale 1, 1.25 and 2 (nested-up.sh --ref-scale through GRASSFIELD_REF_SCALE) x light and dark (VISUAL_APPEARANCE)
# x Reduce Transparency off and on (VISUAL_REDUCE_TRANSPARENCY) x English and French (run.sh --lang both). Reduce Motion is
# always on (run.sh's determinism contract). Each combination's candidates land in .dev/visual/matrix/<scale>-<appearance>-<rt>/,
# never in the repository: the owner reviews them side by side with the previous version (section 16.2, step 3) and copies the
# accepted ones to tests/visual/baselines/ (step 4).
# Not covered here (owner steps, docs/testing/visual.md "The finish matrix"): Increase Contrast and the 1366 x 768 output (the
# nested reference output is 1920 x 1080 and the shell has no IPC for Increase Contrast), and the motions as frames.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
scales="1 1.25 2"
appearances="light dark"
transparencies="normal reduced"
only=""
while [[ $# -gt 0 ]]; do
  case $1 in
    --scales) scales=${2:?--scales needs a list}; shift ;;
    --appearances) appearances=${2:?--appearances needs a list}; shift ;;
    --transparency) transparencies=${2:?--transparency needs normal, reduced or both}; [[ $transparencies == both ]] && transparencies="normal reduced"; shift ;;
    --only) only=${2:?--only needs a comma list}; shift ;;
    -h|--help) sed -n 2,19p "$0"; exit 0 ;;
    *) echo "matrix: unknown option $1" >&2; exit 2 ;;
  esac
  shift
done
out=$root/.dev/visual/matrix
mkdir -p "$out"
status=0
for scale in $scales; do
  for appearance in $appearances; do
    for rt in $transparencies; do
      name="$scale-$appearance-$rt"
      echo "matrix: $name"
      args=(--update --lang both)
      [[ -n $only ]] && args+=(--only "$only")
      # Only this combination's candidates: run.sh writes them even when a scenario showed nothing (its FAIL line names it).
      rm -rf "$root/.dev/visual/candidates" "${out:?}/$name"
      if GRASSFIELD_REF_SCALE=$scale VISUAL_APPEARANCE=$appearance VISUAL_REDUCE_TRANSPARENCY=$([[ $rt == reduced ]] && echo 1 || echo 0) \
          "$here/run.sh" "${args[@]}"; then
        whole="every scenario"
      else
        whole="INCOMPLETE: the scenarios named FAIL above are not verified"
        status=1
      fi
      [[ ! -d $root/.dev/visual/candidates ]] || cp -r "$root/.dev/visual/candidates" "$out/$name"
      echo "matrix: $name -> .dev/visual/matrix/$name ($(find "$out/$name" -name '*.png' 2>/dev/null | wc -l) captures; $whole)"
    done
  done
done
exit $status
