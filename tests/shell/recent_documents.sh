#!/usr/bin/env bash
# Test for shell/search/recent-documents.py, which reads recently-used.xbel for Search and for the Recents menu in a process of
# its own (docs/specs/search.md, S5; stability audit ST-C03). Checks: what a bookmark gives (the answers tests/unit/tst_recentitems.qml
# and tst_searchranking.qml pin for Files.parseXbel), only the home folder and nothing hidden, the newest first and capped; the
# bounds: only the end of a file larger than 4 MiB is read, a FIFO, a device and a missing file give an empty list at once,
# text made to cost (bookmarks that never close) is read in one pass, the strings and the answer are capped.
# Prints PASS/FAIL, exits non-zero on failure.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
mkdir -p "$root/.dev"
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-$root/.dev}/recent-documents.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
export LC_ALL=C.UTF-8 TZ=UTC
command -v python3 >/dev/null || { echo "SKIP recent-documents: python3 is not installed"; exit 0; }
python3 -I -B - "$root/shell/search/recent-documents.py" "$tmp" <<'PY'
import importlib.util, json, os, subprocess, sys, time
script, tmp = sys.argv[1], sys.argv[2]
spec = importlib.util.spec_from_file_location("recent_documents", script)
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
bad = 0
def check(name, got, want=True):
    global bad
    ok = got == want
    print(("PASS" if ok else "FAIL") + " recent-documents: " + name + ("" if ok else f" (got {str(got)[:300]!r}, want {str(want)[:300]!r})"))
    bad |= not ok
def run(*args, limit=20):
    """The helper as the shell runs it: (documents, seconds)."""
    t0 = time.monotonic()
    p = subprocess.run(["python3", "-I", script, *args], capture_output=True, timeout=limit)
    doc = json.loads(p.stdout.decode("utf-8"))
    assert p.returncode == 0 and doc["v"] == 1, (p.returncode, p.stderr)
    return doc["documents"], time.monotonic() - t0
def write(name, text):
    path = os.path.join(tmp, name)
    with open(path, "wb") as f:
        f.write(text if isinstance(text, bytes) else text.encode("utf-8"))
    return path

# The fixture of tests/unit/tst_recentitems.qml (Files.parseXbel's answers there are the ones wanted here).
xbel = ("<xbel>"
        "<bookmark href=\"file:///home/u/a.txt\" modified=\"2026-01-02T00:00:00Z\"><info><metadata><mime:mime-type type=\"text/plain\"/>"
        "<bookmark:applications><bookmark:application name=\"Text Editor\" exec=\"&apos;gedit %u&apos;\" modified=\"2026-01-02T00:00:00Z\" count=\"1\"/>"
        "<bookmark:application name=\"LibreOffice Writer\" exec=\"&apos;/usr/bin/soffice --writer %u&apos;\" count=\"2\"/></bookmark:applications></metadata></info></bookmark>"
        "<bookmark href=\"file:///home/u/b.png\" modified=\"2026-01-03T00:00:00Z\"><info><metadata><bookmark:applications>"
        "<bookmark:application name=\"Image Viewer\" exec=\"eog %u\"/></bookmark:applications></metadata></info></bookmark>"
        "<bookmark href=\"file:///home/u/c.md\" modified=\"2026-01-04T00:00:00Z\"><info></info></bookmark></xbel>")
docs, _ = run(write("plain.xbel", xbel), "/home/u")
check("the newest first", [d["path"] for d in docs], ["/home/u/c.md", "/home/u/b.png", "/home/u/a.txt"])
check("the applications of a bookmark, the program without its folder and its arguments", docs[2]["apps"],
      [{"name": "Text Editor", "cmd": "gedit"}, {"name": "LibreOffice Writer", "cmd": "soffice"}])
check("an unquoted program", docs[1]["apps"], [{"name": "Image Viewer", "cmd": "eog"}])
check("the type and the time (ms)", (docs[2]["mime"], docs[2]["modified"], docs[0]["mime"], docs[0]["apps"]), ("text/plain", 1767312000000, "", []))

# What is kept: file:// URLs under the home folder, nothing hidden, well escaped; the path is made canonical.
kept = ("<xbel><bookmark href=\"file:///home/u/My%20Doc%20%C3%A9t%C3%A9.txt\" modified=\"2026-01-02T00:00:00.123456Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/a/../b%20&amp;%20c.txt\" modified=\"2026-01-03T01:00:00+01:00\"></bookmark>\n"
        "<bookmark href=\"https://example.com/x\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///etc/passwd\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/.ssh/id\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/../v/x\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/uu/x\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file://host/home/u/x\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/bad%zz.txt\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/bad%ff.txt\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/nul%00.txt\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/u\" modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark modified=\"2026-03-02T00:00:00Z\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/undated.txt\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/baddate.txt\" modified=\"yesterday\"></bookmark>\n"
        "<bookmark href=\"file:///home/u/cut.txt\" modified=\"2026-05-02T00:00:00Z\">")
docs, _ = run(write("kept.xbel", kept), "/home/u")
check("only the home folder, nothing hidden, nothing badly escaped, nothing cut off",
      [(d["path"], d["modified"]) for d in docs],
      [("/home/u/b & c.txt", 1767398400000), ("/home/u/My Doc été.txt", 1767312000123), ("/home/u/undated.txt", 0), ("/home/u/baddate.txt", 0)])
check("no home folder: nothing", run(write("kept.xbel", kept), "")[0], [])

# Newest first, capped (Files.MAX_RECENT), a smaller number when asked.
many = "<xbel>" + "".join(f"<bookmark href=\"file:///home/u/f{i}.txt\" modified=\"2026-01-01T00:{i // 60:02d}:{i % 60:02d}Z\"></bookmark>" for i in range(450)) + "</xbel>"
path = write("many.xbel", many)
docs, _ = run(path, "/home/u")
check("the 400 newest", (len(docs), docs[0]["path"], docs[-1]["path"]), (400, "/home/u/f449.txt", "/home/u/f50.txt"))
check("fewer when asked, never more than 400", (len(run(path, "/home/u", "3")[0]), len(run(path, "/home/u", "100000")[0])), (3, 400))

# The bound: of a file larger than MAX_BYTES only the end is read (GLib appends: the end holds what was added last), and at once.
pad = "x" * 180
big = os.path.join(tmp, "big.xbel")
with open(big, "w", encoding="utf-8") as f:
    f.write("<xbel>\n")
    # The head: times newer than everything after it, so a reader of the whole file would list these and nothing else.
    for i in range(500):
        f.write(f"<bookmark href=\"file:///home/u/head{i}.txt\" modified=\"2027-01-01T00:00:00Z\"><info>{pad}</info></bookmark>\n")
    for i in range(60000):
        f.write(f"<bookmark href=\"file:///home/u/mid{i}.txt\" modified=\"2025-01-01T00:00:00Z\"><info>{pad}</info></bookmark>\n")
    for i in range(300):
        f.write(f"<bookmark href=\"file:///home/u/tail{i}.txt\" modified=\"2026-01-01T00:{i // 60:02d}:{i % 60:02d}Z\"><info>{pad}</info></bookmark>\n")
    f.write("</xbel>\n")
size = os.path.getsize(big)
docs, seconds = run(big, "/home/u")
check(f"a file of {size >> 20} MiB: more than the bound", size > 3 * m.MAX_BYTES)
check("only its end is read: the bookmarks of the last 4 MiB, the newest first",
      (len(docs), docs[0]["path"], sum(d["path"].startswith("/home/u/tail") for d in docs), sum(d["path"].startswith("/home/u/head") for d in docs)),
      (400, "/home/u/tail299.txt", 300, 0))
check("no more than the bound is read", len(m.read_tail(big).encode("utf-8")), m.MAX_BYTES)
check(f"within its time ({seconds:.2f} s; the shell gives it 5 s)", seconds < 5)

# What is not a regular file is not read: nothing hangs, nothing fills the memory.
os.mkfifo(os.path.join(tmp, "fifo.xbel"))
os.symlink("/dev/zero", os.path.join(tmp, "zero.xbel"))
os.mkdir(os.path.join(tmp, "dir.xbel"))
for name in ("fifo.xbel", "zero.xbel", "dir.xbel", "missing.xbel"):
    docs, seconds = run(os.path.join(tmp, name), "/home/u", limit=10)
    check(f"{name}: an empty list, at once", (docs, seconds < 5), ([], True))

# Text made to cost: bookmarks that never close, tags that never end. One pass, no going back.
for name, text in (("unclosed.xbel", "<bookmark href=\"file:///home/u/x\">" * 120000), ("open-tags.xbel", "<bookmark " * 400000),
                   ("apps.xbel", "<bookmark href=\"file:///home/u/x\"><bookmark:application " * 60000)):
    docs, seconds = run(write(name, text), "/home/u", limit=20)
    check(f"{name}: read in one pass ({seconds:.2f} s)", (docs, seconds < 5), ([], True))
docs, seconds = run(write("apps-open.xbel", "<bookmark href=\"file:///home/u/x\"" + "<bookmark:application name=\"n\" " * 150000 + "</bookmark"), "/home/u", limit=20)
check(f"apps-open.xbel: read in one pass ({seconds:.2f} s)", (docs, seconds < 5), ([], True))
for name, end, apps in (("apps-body.xbel", "<", []), ("apps-ended.xbel", ">", [{"name": "", "cmd": ""}])):
    docs, seconds = run(write(name, "<bookmark href=\"file:///home/u/x\">" + "<bookmark:application name='n' " * 100000 + end + "</bookmark>"), "/home/u", limit=20)
    check(f"{name}: read in one pass ({seconds:.2f} s)", ([d["path"] for d in docs], docs[0]["apps"] if docs else None, seconds < 5), (["/home/u/x"], apps, True))

# Every string and the answer are capped.
long_ = ("<xbel><bookmark href=\"file:///home/u/" + "d/" * 3000 + "deep.txt\" modified=\"2026-01-09T00:00:00Z\"></bookmark>"
         "<bookmark href=\"file:///home/u/ok.txt\" modified=\"2026-01-08T00:00:00Z\"><mime:mime-type type=\"" + "t" * 5000 + "\"/>"
         + "".join(f"<bookmark:application name=\"{'n' * 5000}{i}\" exec=\"{'/' + 'p' * 5000} %u\"/>" for i in range(40)) + "</bookmark></xbel>")
docs, _ = run(write("long.xbel", long_), "/home/u")
check("a path longer than a path can be is left out; the type, the names and the number of applications are capped",
      ([d["path"] for d in docs], len(docs[0]["mime"]), len(docs[0]["apps"]), max(len(a["name"]) for a in docs[0]["apps"]), max(len(a["cmd"]) for a in docs[0]["apps"])),
      (["/home/u/ok.txt"], m.MAX_FIELD, m.MAX_APPS, m.MAX_FIELD, m.MAX_FIELD))
wide = "<xbel>" + "".join(f"<bookmark href=\"file:///home/u/{'w' * 4000}/{i}.txt\" modified=\"2026-01-01T00:{i // 60:02d}:{i % 60:02d}Z\"></bookmark>" for i in range(400)) + "</xbel>"
p = subprocess.run(["python3", "-I", script, write("wide.xbel", wide), "/home/u"], capture_output=True, timeout=20)
docs = json.loads(p.stdout)["documents"]
check("the answer is cut after the last document that fits", (len(p.stdout.decode("utf-8")) <= m.MAX_ANSWER, 0 < len(docs) < 400, docs[0]["path"].endswith("/399.txt")), (True, True, True))
# Bytes that are not UTF-8: still one valid JSON document.
docs, _ = run(write("bytes.xbel", b"<xbel><bookmark href=\"file:///home/u/caf\xe9.txt\"></bookmark><bookmark href=\"file:///home/u/ok.txt\"></bookmark></xbel>"), "/home/u")
check("bytes that are not UTF-8 do not break the answer", "/home/u/ok.txt" in [d["path"] for d in docs])
check("a wrong call is refused", subprocess.run(["python3", "-I", script], capture_output=True).returncode, 2)
sys.exit(bad)
PY
