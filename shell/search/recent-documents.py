#!/usr/bin/env python3
# recent-documents.py: the recent documents of recently-used.xbel, for Search and for the Recents menu (docs/specs/search.md, S5;
# stability audit ST-C03). Run as `python3 -I recent-documents.py <file> <home> [<max>]` by Search.qml and RecentItems.qml, never
# by the GUI thread: the file is not capped by the applications that write it, and reading and parsing it whole there stopped
# every surface for as long as it took (4 s for 40 MB). It reads, it never writes: other applications share the file.
#
# Prints ONE JSON document {"v": 1, "documents": [{"path", "mime", "modified" (ms), "apps": [{"name", "cmd"}]}]}: the newest
# first, at most <max> (400), each a file:// bookmark whose path lies under <home> with no hidden segment. This is
# Files.parseXbel (shell/search/Files.js), which stays the reference for what a bookmark means; tests/shell/recent_documents.sh
# holds the two to the same answers.
#
# Bounds: only a regular file is read (a FIFO or a link to a device named here cannot hang or fill the read), and at most its
# last MAX_BYTES (GLib appends a new bookmark at the end of the file, so the end holds what was added last); one scan over
# the text, no expression that can go back over it; every string is capped, and so is the answer.
import datetime
import json
import os
import re
import stat
import sys
import urllib.parse

MAX_BYTES = 4 * 1024 * 1024
MAX_DOCUMENTS = 400        # Files.MAX_RECENT
MAX_PATH = 4096
MAX_FIELD = 256            # a MIME type, an application's name, its program
MAX_APPS = 16              # the applications kept for one document
MAX_ANSWER = 1024 * 1024   # characters of JSON; Files.MAX_RECENT_ANSWER refuses more

ENTITIES = {"lt": "<", "gt": ">", "quot": '"', "apos": "'", "amp": "&"}
EPOCH = datetime.datetime(1970, 1, 1, tzinfo=datetime.timezone.utc)


def read_tail(path, limit=MAX_BYTES):
    """The last `limit` bytes of a regular file as text; "" for anything else."""
    try:
        # O_NONBLOCK: a FIFO opens at once (and is refused below) instead of waiting for a writer.
        fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOCTTY | os.O_CLOEXEC)
    except OSError:
        return ""
    try:
        st = os.fstat(fd)
        if not stat.S_ISREG(st.st_mode):
            return ""
        if st.st_size > limit:
            os.lseek(fd, st.st_size - limit, os.SEEK_SET)
        chunks = []
        left = limit
        while left > 0:
            chunk = os.read(fd, min(left, 1 << 20))
            if not chunk:
                break
            chunks.append(chunk)
            left -= len(chunk)
        return b"".join(chunks).decode("utf-8", "replace")
    except OSError:
        return ""
    finally:
        os.close(fd)


def unescape_xml(s):
    return re.sub(r"&(lt|gt|quot|apos|amp);", lambda m: ENTITIES[m.group(1)], s)


def file_url_to_path(url):
    """Files.fileUrlToPath: the path of a file:// URL, "" for any other URL, a badly escaped one or one with a NUL."""
    if not url.startswith("file://"):
        return ""
    rest = url[7:]
    if re.search(r"%(?![0-9A-Fa-f]{2})", rest):
        return ""
    try:
        path = urllib.parse.unquote(rest, encoding="utf-8", errors="strict")
    except (UnicodeDecodeError, ValueError):
        return ""
    return path if path.startswith("/") and "\0" not in path else ""


def canonical(path):
    """Files.canonical: "//", "." and ".." collapsed, nothing read from the disk."""
    out = []
    for seg in path.split("/"):
        if seg in ("", "."):
            continue
        if seg == "..":
            if out:
                out.pop()
        else:
            out.append(seg)
    return "/" + "/".join(out)


def home_path(path, home):
    """Files.homePath: the canonical path when it lies strictly under home and has no hidden segment, else ""."""
    if not home or not path.startswith("/"):
        return ""
    c = canonical(path)
    h = canonical(home)
    if not c.startswith(h + "/"):
        return ""
    if any(seg.startswith(".") for seg in c[len(h) + 1:].split("/")):
        return ""
    return c


def stamp(text):
    """Milliseconds since the epoch of an ISO 8601 time (what the bookmark format asks for), 0 when it is not one."""
    try:
        t = datetime.datetime.fromisoformat(text)
    except ValueError:
        return 0
    if t.tzinfo is None:
        # As Date.parse: a date alone is UTC, a date and a time without a zone are local time.
        t = t.replace(tzinfo=datetime.timezone.utc) if "T" not in text and " " not in text else t.astimezone()
    try:
        return (t - EPOCH) // datetime.timedelta(milliseconds=1)
    except OverflowError:
        return 0


def attribute(name, attrs):
    m = re.search(r'\s' + name + r'="([^"]*)"', " " + attrs)
    return m.group(1) if m else None


def applications(body):
    """Files.xbelApps: the applications that registered the bookmark, [{name, cmd}]."""
    out = []
    pos = 0
    tag = "<bookmark:application"
    while len(out) < MAX_APPS:
        start = body.find(tag, pos)
        if start < 0:
            break
        pos = start + len(tag)
        close = body.find(">", pos)
        if close < 0:
            # No later tag ends either.
            break
        if not body[pos:pos + 1].isspace():
            continue
        attrs = body[pos:close].lstrip()
        pos = close + 1
        name = attribute("name", attrs)
        line = attribute("exec", attrs)
        cmd = ""
        if line is not None:
            first = re.match(r"""\s*(?:'([^']*)'|"([^"]*)"|(\S+))""", unescape_xml(line))
            word = next((g for g in first.groups() if g is not None), "") if first else ""
            words = word.split()
            cmd = re.sub(r"^.*/", "", words[0]) if words else ""
        out.append({"name": unescape_xml(name)[:MAX_FIELD] if name is not None else "", "cmd": cmd[:MAX_FIELD]})
    return out


def bookmarks(text):
    """(attributes, body) of each <bookmark ...>...</bookmark>, in the file's order, in one pass over the text."""
    pos = 0
    while True:
        start = text.find("<bookmark", pos)
        if start < 0 or start + 9 >= len(text):
            return
        if not text[start + 9].isspace():
            # <bookmark:application ...> and the like.
            pos = start + 9
            continue
        close = text.find(">", start + 10)
        if close < 0:
            return
        end = text.find("</bookmark>", close + 1)
        if end < 0:
            # Cut off: no later bookmark closes either.
            return
        yield text[start + 10:close], text[close + 1:end]
        pos = end + 11


def documents(text, home, limit=MAX_DOCUMENTS):
    out = []
    for attrs, body in bookmarks(text):
        href = attribute("href", attrs)
        if href is None:
            continue
        path = home_path(file_url_to_path(unescape_xml(href)), home)
        if path == "" or len(path) > MAX_PATH:
            continue
        modified = attribute("modified", attrs)
        mime = re.search(r'<mime:mime-type\s+type="([^"]*)"', body)
        out.append({"path": path, "mime": mime.group(1)[:MAX_FIELD] if mime else "",
                    "modified": stamp(modified) if modified is not None else 0, "apps": applications(body)})
    # Stable: bookmarks of the same time keep the file's order.
    out.sort(key=lambda d: -d["modified"])
    return out[:max(0, limit)]


def answer(docs):
    """The JSON document, cut after the last document that fits in MAX_ANSWER."""
    kept = []
    size = 32
    for d in docs:
        size += len(json.dumps(d, ensure_ascii=False, separators=(",", ":"))) + 1
        if size > MAX_ANSWER:
            break
        kept.append(d)
    return json.dumps({"v": 1, "documents": kept}, ensure_ascii=False, separators=(",", ":"))


def main(argv):
    if len(argv) not in (3, 4):
        sys.stderr.write("usage: recent-documents.py <file> <home> [<max>]\n")
        return 2
    limit = MAX_DOCUMENTS
    if len(argv) == 4:
        try:
            limit = min(MAX_DOCUMENTS, max(0, int(argv[3])))
        except ValueError:
            return 2
    # Lone surrogates (a file name that is not UTF-8 came through as an escape) are replaced: the answer is always valid UTF-8.
    out = answer(documents(read_tail(argv[1]), argv[2], limit))
    sys.stdout.buffer.write(out.encode("utf-8", "replace") + b"\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
