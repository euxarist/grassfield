#!/usr/bin/env bash
# The recent documents as the shell reads them (docs/specs/search.md, S5; stability audit ST-C03): the real Search and the real
# RecentItems, offscreen, on a recently-used.xbel of 16 MiB whose head holds the newest times
# (recent_documents_shell.d/probe.qml).
#   1 neither reads the file itself: recent-documents.py does, bounded to the file's last 4 MiB, so the head is never listed
#     (read whole and parsed on the GUI thread, as before, the head's bookmarks are the list);
#   2 a menu that opens while the list is stale shows the list in memory and does not wait for the file; the new document
#     arrives after it, in the menu and in Search;
#   3 the helper's answer, read by Files.parseRecentAnswer, is Files.parseXbel's for the same text.
# Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for v in $(compgen -e); do
  case $v in GRASSFIELD_* | QS_*) unset "$v" ;; esac
done
cd "$root"
for tool in qs python3; do
  command -v "$tool" >/dev/null || { echo "SKIP: recent_documents_shell: $tool is not installed"; exit 0; }
done
fail=0
check() { if "$@"; then echo "PASS: recent_documents_shell: $desc"; else echo "FAIL: recent_documents_shell: $desc"; fail=1; fi; }
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/recent-documents-shell.XXXXXX")
rt=$(mktemp -d "${TMPDIR:-/tmp}/gf-rt.XXXXXX")
trap 'rm -rf "$tmp" "$rt"' EXIT
mkdir -p "$tmp/cfg/search" "$tmp/home" "$tmp/state" "$tmp/config" "$tmp/files" "$tmp/apps-home/data"
mkdir -m 700 "$tmp/cache"
for entry in shell/* shell/search/*; do
  case $entry in shell/shell.qml | shell/search | shell/search/SearchPanel.qml) ;; *) ln -s "$root/$entry" "$tmp/cfg/${entry#shell/}" ;; esac
done
# The panel needs a layer-shell backend (offscreen has none).
cp tests/shell/search_chips/search/SearchPanel.qml "$tmp/cfg/search/"
cp tests/shell/recent_documents_shell.d/probe.qml "$tmp/cfg/shell.qml"

# The list (a dev session reads <dev>/apps-home/data, never the owner's): its head holds the newest times, its last 4 MiB hold
# older ones. And a small one with every form of bookmark, for the comparison of the two parsers (no two times alike: the
# order of equal times is not defined).
python3 -I -B - "$tmp/apps-home/data/recently-used.xbel" "$tmp/parity.xbel" "$tmp/files" <<'PY'
import sys
big, parity, home = sys.argv[1:4]
pad = "x" * 120
apps = ("<info><metadata owner=\"http://freedesktop.org\"><mime:mime-type type=\"text/plain\"/><bookmark:applications>"
        "<bookmark:application name=\"Text Editor\" exec=\"&apos;gedit %u&apos;\" modified=\"2026-01-02T00:00:00Z\" count=\"1\"/>"
        "</bookmark:applications></metadata></info>")
with open(big, "w", encoding="utf-8") as f:
    f.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\">\n")
    for i in range(500):
        f.write(f"<bookmark href=\"file://{home}/head{i}.txt\" modified=\"2027-01-01T00:00:00Z\">{apps}<!--{pad}--></bookmark>\n")
    for i in range(36000):
        f.write(f"<bookmark href=\"file://{home}/mid{i}.txt\" modified=\"2025-01-01T00:00:00Z\">{apps}<!--{pad}--></bookmark>\n")
    for i in range(300):
        f.write(f"<bookmark href=\"file://{home}/tail{i}.txt\" modified=\"2026-01-01T00:{i // 60:02d}:{i % 60:02d}Z\">{apps}<!--{pad}--></bookmark>\n")
    f.write("</xbel>\n")
forms = [
    ("My%20Doc%20%C3%A9t%C3%A9.txt", "2026-01-02T00:00:00.123456Z", apps),
    ("a/../b%20&amp;%20c.txt", "2026-01-03T01:00:00+01:00", ""),
    ("./d//e.md", "2026-01-04T00:00:00Z", "<info><metadata><mime:mime-type  type=\"text/markdown\"/><bookmark:applications>"
     "<bookmark:application name=\"A &lt;b&gt; &amp; &quot;c&quot;\" exec=\"&quot;/opt/x y/bin/prog&quot; --flag %F\"/>"
     "<bookmark:application exec=\"env FOO=1 /usr/bin/tool %u\" name=\"Tool\"/><bookmark:application name=\"No exec\"/>"
     "<bookmark:application name=\"Empty\" exec=\"\"/></bookmark:applications></metadata></info>"),
    ("f.txt", "2026-01-05T10:11:12Z", "<info>\n  <metadata>\n  </metadata>\n</info>"),
    ("g.txt", "2026-01-06", ""),
    ("h.txt", "2026-01-07T00:00Z", ""),
    ("i%2Fj.txt", "2026-01-08T00:00:00.5Z", ""),
    ("k.txt", "yesterday", ""),
    (".hidden/x.txt", "2026-02-01T00:00:00Z", ""),
    ("visible/.x.txt", "2026-02-02T00:00:00Z", ""),
    ("../outside.txt", "2026-02-03T00:00:00Z", ""),
    ("bad%zz.txt", "2026-02-04T00:00:00Z", ""),
    ("bad%ff.txt", "2026-02-05T00:00:00Z", ""),
    ("nul%00.txt", "2026-02-06T00:00:00Z", ""),
]
with open(parity, "w", encoding="utf-8") as f:
    f.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\">\n")
    for name, when, body in forms:
        f.write(f"  <bookmark href=\"file://{home}/{name}\" added=\"2026-01-01T00:00:00Z\" modified=\"{when}\" visited=\"2026-01-01T00:00:00Z\">{body}</bookmark>\n")
    f.write("  <bookmark href=\"https://example.com/x\" modified=\"2026-03-01T00:00:00Z\"></bookmark>\n")
    f.write("  <bookmark href=\"file://host" + home + "/remote.txt\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n")
    f.write("  <bookmark href=\"file:///etc/passwd\" modified=\"2026-03-03T00:00:00Z\"></bookmark>\n")
    f.write("  <bookmark modified=\"2026-03-04T00:00:00Z\"></bookmark>\n")
    f.write(f"  <bookmark\thref=\"file://{home}/tab.txt\"\tmodified=\"2026-01-09T00:00:00Z\"></bookmark>\n")
    f.write(f"  <bookmark modified=\"2026-01-10T00:00:00Z\" href=\"file://{home}/order.txt\"></bookmark>\n")
    f.write(f"</xbel>\n<bookmark href=\"file://{home}/cut.txt\" modified=\"2026-05-02T00:00:00Z\">")
PY

env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u DBUS_SESSION_BUS_ADDRESS HOME="$tmp/home" TZ=UTC \
  GRASSFIELD_DEV=1 GRASSFIELD_STATE_HOME="$tmp/state" GRASSFIELD_CONFIG_HOME="$tmp/config" GRASSFIELD_LANG=en LC_ALL=C.UTF-8 \
  GRASSFIELD_SEARCH_ROOT="$tmp/files" GRASSFIELD_SEARCH_PLOCATE_DB="$tmp/none.db" PROBE_PARITY="$tmp/parity.xbel" \
  GRASSFIELD_TRANSLATIONS_DIR="$root/.dev/translations" QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}" \
  XDG_RUNTIME_DIR="$rt" XDG_CACHE_HOME="$tmp/cache" QT_QPA_PLATFORM=offscreen timeout 120 qs -p "$tmp/cfg" --no-color >"$tmp/out" 2>&1 || true
desc="the probe: $(grep -o 'recent-documents-shell: .*' "$tmp/out" | head -n 1 || true)"
check grep -q "recent-documents-shell: PASS" "$tmp/out"
grep -q "recent-documents-shell: PASS" "$tmp/out" || grep "not so\|did not end\|recent-documents\|RecentItems\|probe" "$tmp/out" | cut -c1-600 | head -n 40 || true
grep -o "probe: the longest stop .*" "$tmp/out" || true
desc="no warning from the two readers"
check bash -c '! grep -E "RecentItems\.qml|recent items:|recent-documents" "$1" | grep -iE "warn|error" | grep -v "recent-documents-shell:"' _ "$tmp/out"
exit "$fail"
