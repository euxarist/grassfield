#!/usr/bin/python3 -I
"""The person's own memos and messages, for José to look through (shell/jose/Affairs.qml; ADR-0123 D-11, docs/specs/jose.md section 9).

  affairs.py [--memos] [PHONE...]

Read once, when the person asks for it. Prints one JSON object:
  {"memos": [{"time": ms, "text": "…"}],
   "messages": [{"with": "Ana", "lines": [{"from": "Ana" ("" for the person's own), "time": ms, "text": "…"}]}],
   "late": true when a phone did not say all that was asked in time}
the newest first, but for the lines of a conversation. A memo's file is only read, never repaired; the messages are those that grassfield-connect gives for a phone that is paired and
allowed (PHONE is its identifier there). Nothing is written, and no word of them goes to the log or to the arguments of a process.
"""
import html.parser
import json
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime

MAX_FILE = 16 << 20  # as Memos (memostore.h)
MAX_MEMOS, MEMO_CHARS = 300, 20000
MAX_THREADS, MAX_LINES, LINE_CHARS = 12, 40, 2000
ALL_CHARS = 400000
SECONDS, STEP, SETTLED = 6.0, 0.3, 2
CONNECT = ("org.grassfield.Connect1", "/org/grassfield/Connect1", "org.grassfield.Connect1")


class Plain(html.parser.HTMLParser):
    """A memo's rich text as Qt writes it, without its marks."""
    ENDS = {"p", "li", "tr", "div", "h1", "h2", "h3", "h4", "h5", "h6"}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.out, self.skip = [], 0

    def handle_starttag(self, tag, attrs):
        if tag in ("style", "script", "title"):
            self.skip += 1
        elif tag == "br":
            self.out.append("\n")

    def handle_endtag(self, tag):
        if tag in ("style", "script", "title"):
            self.skip = max(0, self.skip - 1)
        elif tag in self.ENDS:
            self.out.append("\n")

    def handle_data(self, data):
        # Between two marks a line break of the file is no line break of the memo.
        if not self.skip:
            self.out.append(data.replace("\n", " ") if data.strip() else "")


def plain(text):
    parser = Plain()
    parser.feed(text)
    parser.close()
    return re.sub(r"[^\S\n]*\n[^\S\n]*", "\n", "".join(parser.out)).strip()


def stamp(value):
    try:
        return int(datetime.fromisoformat(str(value).replace("Z", "+00:00")).timestamp() * 1000)
    except (ValueError, OverflowError):
        return 0


def memos():
    base = os.environ.get("XDG_DATA_HOME", "")
    base = base if os.path.isabs(base) else os.path.expanduser("~/.local/share")
    try:
        fd = os.open(os.path.join(base, "grassfield/memos/memos.json"), os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_CLOEXEC)
        with os.fdopen(fd, "rb") as file:
            data = file.read(MAX_FILE + 1)
        listed = json.loads(data).get("memos") if len(data) <= MAX_FILE else None
    except (OSError, ValueError, AttributeError, RecursionError):
        return []
    found = [m for m in listed if isinstance(m, dict) and isinstance(m.get("html"), str)] if isinstance(listed, list) else []
    found = [(stamp(m.get("modified") or m.get("created")), m["html"]) for m in found]
    out = []
    for when, text in sorted(found, key=lambda m: -m[0])[:MAX_MEMOS]:
        words = plain(text)[:MEMO_CHARS]
        if words:
            out.append({"time": when, "text": words})
    return out


def ask(method, signature, *args):
    """What grassfield-connect answers, None when it does not. It is not started for this."""
    try:
        done = subprocess.run(["busctl", "--user", "--json=short", "--auto-start=no", "--timeout=3", "call", *CONNECT, method, signature, *map(str, args)],
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL, timeout=4, check=True)
        said = json.loads(json.loads(done.stdout)["data"][0])
        return said if isinstance(said, dict) else None
    except (OSError, ValueError, KeyError, IndexError, TypeError, subprocess.SubprocessError):
        return None


def number(value):
    return value if type(value) is int and 0 < value < 1 << 63 else 0


def names(people):
    said = [str(p.get("name") or p.get("number") or "") for p in people if isinstance(p, dict)] if isinstance(people, list) else []
    return ", ".join(s for s in said if s)[:120]


def ends(phone, threads, until):
    """The end of each of these conversations, and whether some did not come in time. A phone sends them little by little after it is asked: all are asked, then read again."""
    said, still, waiting, failed = {}, {}, list(threads), False
    with ThreadPoolExecutor(4) as pool:
        while waiting:
            answers = list(pool.map(lambda t: ask("Conversation", "sxi", phone, t, MAX_LINES), waiting))
            left = []
            for thread, answer in zip(waiting, answers):
                lines = answer.get("messages") if answer else None
                if not isinstance(lines, list):
                    failed = failed or answer is None
                    continue
                before = said.get(thread)
                still[thread] = still.get(thread, 0) + 1 if before is not None and len(before) == len(lines) else 0
                said[thread] = lines
                # One that has less than was asked, and says no more for a while, has no more.
                if len(lines) < MAX_LINES and answer.get("more") is not False and still[thread] < (4 if len(lines) > 1 else 8):
                    left.append(thread)
            waiting = left
            if waiting and time.monotonic() + STEP > until:
                return said, True
            if waiting:
                time.sleep(STEP)
    return said, failed


def newest(phone, until):
    """The phone's conversations, the newest first, and whether some may not have come in time. It says them one after the other once it is asked, and is "ready" at the first: they are
    read again until no more come."""
    before, still = [], 0
    while True:
        said = ask("Conversations", "s", phone)
        # It did not answer this time: what it said before stands.
        if said is None and before:
            return before[:MAX_THREADS], True
        state = said.get("state") if said else "off"
        if state not in ("waiting", "ready"):
            return [], False
        if state == "ready":
            listed = said.get("threads")
            threads = [t for t in listed if isinstance(t, dict) and number(t.get("thread"))] if isinstance(listed, list) else []
            still = still + 1 if len(threads) == len(before) else 0
            before = threads
            if still == SETTLED:
                return before[:MAX_THREADS], False
        if time.monotonic() + STEP > until:
            return before[:MAX_THREADS], True
        time.sleep(STEP)


def messages(phone, until):
    threads, slow = newest(phone, until)
    known, late = ends(phone, [t["thread"] for t in threads], until)
    out = []
    for thread in threads:
        who = names(thread.get("people"))
        lines = []
        for m in known.get(thread["thread"]) or [thread]:
            text = str(m.get("text") or "").strip()[:LINE_CHARS] if isinstance(m, dict) else ""
            if text:
                lines.append({"from": str(m.get("from") or who)[:120] if m.get("state") == "received" else "", "time": number(m.get("date")), "text": text})
        if lines:
            out.append({"with": who, "lines": lines[-MAX_LINES:]})
    return out, slow or late


def within(items, size):
    """As many of them as `ALL_CHARS` holds."""
    out, total = [], 0
    for item in items:
        total += size(item)
        if total > ALL_CHARS:
            break
        out.append(item)
    return out


def main(args):
    until = time.monotonic() + SECONDS
    talks, late = [], False
    for phone in [a for a in args if a != "--memos"][:4]:
        if re.fullmatch(r"[0-9A-Za-z_:][0-9A-Za-z_:-]{0,63}", phone):
            more, slow = messages(phone, until)
            talks, late = talks + more, late or slow
    talks.sort(key=lambda t: -t["lines"][-1]["time"])
    json.dump({"memos": within(memos() if "--memos" in args else [], lambda m: len(m["text"])),
               "messages": within(talks, lambda t: sum(len(x["text"]) for x in t["lines"])), "late": late}, sys.stdout, ensure_ascii=False)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    main(sys.argv[1:])
