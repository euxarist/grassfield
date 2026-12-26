"""What a program sees in the box of grassfield-ask (run by tests/shell/ask_agent_box.sh as `python3 -I box.py ROOT TMP BWRAP`)."""
import json
import os
import re
import shutil
import subprocess
import sys

root, tmp, bwrap = sys.argv[1:4]
home, run, bin_ = (os.path.join(tmp, n) for n in ("somebody", "run", "bin"))
for d in (run, bin_):
    os.mkdir(d, 0o700)
for name in ("systemd-run", "systemctl"):
    shutil.copy(os.path.join(root, "tests/shell/ask_agent.d", name), bin_)

# What the person has. CANARY is in everything that must not be seen.
FILES = {"secret.txt": "CANARY file", ".ssh/id": "CANARY key", ".claude/CLAUDE.md": "CANARY instructions", ".claude/settings.json": "CANARY settings", ".claude/history.jsonl": "CANARY history",
         ".claude/projects/a/talk.jsonl": "CANARY talk", ".claude/skills/s/SKILL.md": "CANARY skill", ".claude/.credentials.json": "account 1", ".claude.json": "account name",
         ".claude/.oauth_refresh.lock/owner": "another agent"}
# It stands where the agent does. A question makes it say, as the words of its answer, what it finds.
AGENT = """#!/usr/bin/python3 -I
import json, os, socket, sys
OPTIONS = %r
if sys.argv[1:] == ["--help"]:
    print(OPTIONS)
elif sys.argv[1:] == ["auth", "status"]:
    print(json.dumps({"loggedIn": True, "apiProvider": "firstParty"}))
else:
    seen = {"text": sys.stdin.read(), "env": dict(os.environ), "cwd": os.getcwd(), "here": os.listdir("."), "top": sorted(os.listdir("/")), "files": {}, "wrote": [],
            "ps": [d for d in os.listdir("/proc") if d.isdigit()], "root": os.path.exists(%r)}
    for top in ("/home", "/tmp", "/run", "/question", "/agent"):
        for d, _, names in os.walk(top):
            for n in names:
                try:
                    seen["files"][os.path.join(d, n)] = open(os.path.join(d, n), errors="replace").read(200)
                except OSError as e:
                    seen["files"][os.path.join(d, n)] = str(e)
    for path in ("/usr/w", "/etc/w", "/agent/claude", "/home/ask/.claude.json", "/home/ask/.claude/CLAUDE.md"):
        try:
            open(path, "a").close()
            seen["wrote"].append(path)
        except OSError:
            pass
    # As the agent renews its account.
    new = "/home/ask/.claude/.credentials.json.tmp.1"
    open(new, "w").write("account 2")
    os.replace(new, "/home/ask/.claude/.credentials.json")
    say = lambda o: print(json.dumps(o), flush=True)
    say({"type": "system", "subtype": "init", "tools": [], "mcp_servers": []})
    say({"type": "stream_event", "event": {"type": "content_block_delta", "delta": {"type": "text_delta", "text": json.dumps(seen)}}})
    say({"type": "result", "subtype": "success", "is_error": False, "result": ""})
"""
source = open(os.path.join(root, "packaging/bin/grassfield-ask"), encoding="utf-8").read()
options = " ".join(re.findall(r'"(--[a-z-]+)"', re.search(r"(?s)^CLAUDE = \[.*?\]$", source, re.M).group()))
for old, new in ((r"^SYSTEMD_RUN = .*$", "SYSTEMD_RUN = %r" % os.path.join(bin_, "systemd-run")), (r"^SYSTEMCTL = .*$", "SYSTEMCTL = %r" % os.path.join(bin_, "systemctl")),
                 (r"^BWRAP = .*$", "BWRAP = %r" % bwrap), (r"^PLACES = .*$", 'PLACES = ("~/.local/bin",)'), (r"^MANAGED = .*$", "MANAGED = %r" % os.path.join(tmp, "none")),
                 (r"^    return pwd\.getpwuid\(os\.getuid\(\)\)\.pw_dir$", "    return %r" % home)):
    source, n = re.subn(old, lambda _: new, source, flags=re.M)
    assert n == 1, old
helper = os.path.join(tmp, "grassfield-ask")
failed = False


def put(path, text, mode=0o600):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    os.chmod(path, mode)


def check(name, ok, more=""):
    global failed
    print(("PASS" if ok else "FAIL") + ": ask_agent_box: " + name + ("" if ok else " " + str(more)[:1500]))
    failed = failed or not ok


def ask(env=None):
    proc = subprocess.run([helper, "claude"], input=b"Why?", stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60, check=False,
                          env={"XDG_RUNTIME_DIR": run, "LANG": "C.UTF-8", "CANARY": "CANARY", "DBUS_SESSION_BUS_ADDRESS": "CANARY", **(env or {})})
    events = [json.loads(line) for line in proc.stdout.decode().splitlines()]
    seen = json.loads("".join(e.get("t", "") for e in events) or "{}")
    check("an answer comes out of it", bool(seen) and events[-1] == {"end": "done"}, (events[-1:], proc.stderr.decode()))
    return seen or {"text": "", "env": {}, "cwd": "", "here": [], "top": [], "files": {}, "wrote": [], "ps": [], "root": True}


put(helper, source, 0o755)
for name, text in FILES.items():
    put(os.path.join(home, name), text)
os.symlink(os.path.join(home, "secret.txt"), os.path.join(home, ".claude", "linked.md"))
# As its installer does: a link to one file among versions.
real = os.path.join(home, ".local/share/claude/versions/1")
put(real, AGENT % (options, home), 0o755)
os.makedirs(os.path.join(home, ".local/bin"))
os.symlink(real, os.path.join(home, ".local/bin/claude"))

seen = ask()
text = json.dumps(seen)
check("nothing of the person's is there", "CANARY" not in text and "somebody" not in text and not seen["root"], {k: v for k, v in seen["files"].items() if "CANARY" in v} or seen["env"])
check("only the system, the agent, an empty folder and the account's", seen["top"] == ["agent", "bin", "dev", "etc", "home", "lib", "lib64", "opt", "proc", "question", "sbin", "tmp", "usr"] or
      seen["top"] == ["agent", "bin", "dev", "etc", "home", "lib", "lib64", "opt", "proc", "question", "run", "sbin", "tmp", "usr"], seen["top"])
check("the question is there, the folder is empty", seen["text"] == "\nWhy?" and seen["cwd"] == "/question" and seen["here"] == [], (seen["text"], seen["cwd"], seen["here"]))
check("the account is there, and the lock it shares", seen["files"].get("/home/ask/.claude/.credentials.json") == "account 1" and seen["files"].get("/home/ask/.claude.json") == "account name" and
      seen["files"].get("/home/ask/.claude/.oauth_refresh.lock/owner") == "another agent", seen["files"])
check("the person's other programs are not", len(seen["ps"]) <= 3, seen["ps"])
check("it changes nothing of what it is shown", seen["wrote"] == [], seen["wrote"])
now = {name: open(os.path.join(home, name), encoding="utf-8").read() for name in FILES}
check("a renewed account is the person's again", now.pop(".claude/.credentials.json") == "account 2")
check("and nothing else changed", now == {k: v for k, v in FILES.items() if k != ".claude/.credentials.json"} and open(real, encoding="utf-8").read() == AGENT % (options, home), now)

# The account kept elsewhere, and an agent made of packages.
kept = os.path.join(tmp, "kept")
put(os.path.join(kept, ".credentials.json"), "account 3")
put(os.path.join(kept, ".claude.json"), "account name")
put(os.path.join(kept, "CLAUDE.md"), "CANARY instructions")
os.unlink(os.path.join(home, ".local/bin/claude"))
put(os.path.join(home, ".local/lib/node_modules/@a/agent/cli"), AGENT % (options, home), 0o755)
put(os.path.join(home, ".local/lib/node_modules/other/part"), "a package", 0o644)
os.symlink("../lib/node_modules/@a/agent/cli", os.path.join(home, ".local/bin/claude"))
seen = ask({"CLAUDE_CONFIG_DIR": kept})
check("an account kept elsewhere", seen["files"].get("/home/ask/.claude/.credentials.json") == "account 3" and seen["env"].get("CLAUDE_CONFIG_DIR") == "/home/ask/.claude" and
      "/home/ask/.claude.json" not in seen["files"], seen["files"])
check("an agent made of packages has them", seen["files"].get("/agent/node_modules/other/part") == "a package", seen["files"])
check("and still nothing of the person's", "CANARY" not in json.dumps(seen) and "somebody" not in json.dumps(seen))
check("the private folder is empty again", os.listdir(os.path.join(run, "grassfield", "ask")) == [])
sys.exit(failed)
