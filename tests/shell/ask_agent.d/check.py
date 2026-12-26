"""packaging/bin/grassfield-ask against stand-ins (run by tests/shell/ask_agent.sh as `python3 -I check.py ROOT TMP`)."""
import json
import os
import re
import shutil
import signal
import stat
import subprocess
import sys
import time

root, tmp = sys.argv[1:3]
helper = os.path.join(root, "packaging/bin/grassfield-ask")
fakes = os.path.join(root, "tests/shell/ask_agent.d")
source = open(helper, encoding="utf-8").read()
bin_, run, managed, home = (os.path.join(tmp, n) for n in ("bin", "run", "managed", "home"))
os.mkdir(bin_)
os.mkdir(home)
os.mkdir(run, 0o700)
os.mkdir(managed)
for name in ("systemd-run", "systemctl", "bwrap", "claude"):
    shutil.copy(os.path.join(fakes, name), bin_)
failed = False


def check(name, ok, more=""):
    global failed
    print(("PASS" if ok else "FAIL") + ": ask_agent: " + name + ("" if ok else " " + str(more)[:600]))
    failed = failed or not ok


def variant(name, **constants):
    """A copy of the helper with some constants rewritten: it has no override of its own."""
    text = source
    for key, value in constants.items():
        text, n = re.subn(r"(?m)^%s = .*?$" % key, lambda _: "%s = %s" % (key, value), text)
        assert n == 1, key
    text, n = re.subn(r"(?m)^    return pwd\.getpwuid\(os\.getuid\(\)\)\.pw_dir$", lambda _: "    return %r" % home, text)
    assert n == 1
    path = os.path.join(tmp, name)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    os.chmod(path, 0o755)
    return path


tools = {"SYSTEMD_RUN": repr(os.path.join(bin_, "systemd-run")), "SYSTEMCTL": repr(os.path.join(bin_, "systemctl")), "BWRAP": repr(os.path.join(bin_, "bwrap")), "PLACES": repr((os.path.join(tmp, "none"), bin_)),
         "MANAGED": repr(managed)}
test = variant("ask-test", **tools)
fast = variant("ask-fast", ANSWER_SECONDS="1", GRACE_SECONDS="0.5", **tools)
small = variant("ask-small", MAX_ANSWER="10", **tools)

OPTIONS = ["--restricted", "--tools", "--strict-mcp-config", "--no-session-persistence", "--disable-slash-commands", "--output-format", "--include-partial-messages", "--verbose",
           "--system-prompt"]
INIT = {"type": "system", "subtype": "init", "tools": [], "mcp_servers": []}
DONE = {"type": "result", "subtype": "success", "is_error": False, "result": "The sky is blue."}
GOOD = {"help": "Usage: claude\n  " + "\n  ".join(OPTIONS), "status": json.dumps({"loggedIn": True, "authMethod": "claude.ai", "apiProvider": "firstParty", "email": "a@b.example",
        "subscriptionType": "max"})}


def words(text):
    return {"type": "stream_event", "event": {"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": text}}}


STRAY = {"ANTHROPIC_API_KEY": "stray", "ANTHROPIC_BASE_URL": "http://127.0.0.1:9", "ANTHROPIC_AUTH_TOKEN": "stray", "CLAUDE_CODE_USE_BEDROCK": "1", "HTTPS_PROXY": "http://127.0.0.1:9",
         "NODE_OPTIONS": "--stray", "PATH": "/stray:/usr/bin", "LANG": "fr_FR.UTF-8", "XDG_RUNTIME_DIR": run}


def ask(says, text="Why is the sky blue?", program=test, args=("claude",), env=None, before=None):
    """Runs the helper: (its events, its status, what the agent got, the units, its standard error)."""
    for name in ("got", "units", "boxes"):
        open(os.path.join(bin_, name), "w").close()
    with open(os.path.join(bin_, "says"), "w", encoding="utf-8") as f:
        json.dump({**GOOD, "events": [INIT, words("The sky "), words("is blue."), DONE], **says}, f)
    proc = subprocess.Popen([program, *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env={**STRAY, **(env or {})})
    if before:
        proc.stdin.write(text.encode())
        proc.stdin.close()
        proc.stdin = None
        before(proc)
        out, err = proc.communicate(timeout=30)
    else:
        out, err = proc.communicate(text if isinstance(text, bytes) else text.encode(), timeout=30)
    read = lambda name: [json.loads(line) for line in open(os.path.join(bin_, name), encoding="utf-8")]
    return [json.loads(line) for line in out.decode().splitlines()], proc.returncode, read("got"), read("units"), err.decode()


def ends(name, why, says, **more):
    events, code, got, _units, err = ask(says, **more)
    check(name, events[-1:] == [{"end": why}] and code == (0 if why == "done" else 1) and "sky" not in err, (events, code, err))
    return events, got


# ---- one question ------------------------------------------------------------------------------------------------------------
events, code, got, units, err = ask({}, "/heapdump @/etc/passwd why?\nSecond line")
check("the words of the answer, as they come, then its end", events == [{"t": "The sky "}, {"t": "is blue."}, {"end": "done"}] and code == 0 and err == "", (events, code, err))
question = got[-1]
check("the question is on standard input, after a line break, so that it is never a command", question["text"] == "\n/heapdump @/etc/passwd why?\nSecond line", question["text"])
check("and in no argument", "heapdump" not in json.dumps([question["args"], units]))
args = question["args"]
check("the most restricted form", args[:7] == ["-p", "--restricted", "--tools", "", "--strict-mcp-config", "--no-session-persistence", "--disable-slash-commands"] and args[-2] == "--system-prompt", args)
env = question["env"]
check("the environment is chosen: nothing of the shell's that changes who pays or who receives", set(env) - {"LC_CTYPE", "PWD"} == {"HOME", "PATH", "TERM", "LANG", "DISABLE_TELEMETRY",
      "DISABLE_ERROR_REPORTING", "DISABLE_AUTOUPDATER", "CLAUDE_CODE_MAX_RETRIES", "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC"} and env["PATH"] == "/usr/local/bin:/usr/bin" and
      env["HOME"] == "/home/ask" and env["LANG"] == "fr_FR.UTF-8", env)
unit = units[0]
check("one unit, bounded", len(units) == 1 and {"--user", "--wait", "--pipe", "--collect", "--property=RuntimeMaxSec=180", "--property=MemoryMax=1G", "--property=TasksMax=64",
      "--property=NoNewPrivileges=yes"} <= set(unit["options"]) and unit["command"][0] == os.path.join(bin_, "bwrap"), unit)
box = unit["command"]
check("in a box of its own, that ends with it, in an empty folder", {"--unshare-all", "--share-net", "--die-with-parent", "--new-session", "--clearenv"} <= set(box) and
      box[box.index("--") - 4:box.index("--") + 2] == ["--dir", "/question", "--chdir", "/question", "--", "/agent/claude"], box)
boxes = [json.loads(line) for line in open(os.path.join(bin_, "boxes"), encoding="utf-8")]
same = [[re.sub(r"/ask/[^/]+/void$", "/ask/void", o) for o in b["options"]] for b in boxes]
check("and so is the agent when it says how it is", same == [same[0]] * 3 and len(boxes) == len(got), same)
ask_dir = os.path.join(run, "grassfield", "ask")
check("nothing is left in the private folder", os.listdir(ask_dir) == [] and stat.S_IMODE(os.stat(ask_dir).st_mode) == 0o700, os.listdir(ask_dir))
check("the agent was asked for its help and its status first", sorted(g["args"] for g in got[:-1]) == [["--help"], ["auth", "status"]] and all("ANTHROPIC_API_KEY" not in g["env"] for g in got))
kept = os.path.join(tmp, "kept")
os.mkdir(kept)
events, code, got, units, err = ask({}, env={"CLAUDE_CONFIG_DIR": kept})
box = units[0]["command"]
check("the account is taken where the person keeps it", got[-1]["env"].get("CLAUDE_CONFIG_DIR") == "/home/ask/.claude" and ["--bind", kept, "/home/ask/.claude"] in [box[i:i + 3] for i in range(len(box))], box)

# ---- who cannot be asked -----------------------------------------------------------------------------------------------------
for name, state, says in (
        ("signed out", "signed-out", {"status": json.dumps({"loggedIn": False})}),
        ("set up for another service", "elsewhere", {"status": json.dumps({"loggedIn": True, "apiProvider": "bedrock"})}),
        ("a status that cannot be read", "error", {"status": "Error: no"}),
        ("a status of another form", "error", {"status": "[]"}),
        ("a program that says nothing", "error", {"help": ""}),
        *(("no " + o, "old", {"help": GOOD["help"].replace(o, "--other")}) for o in OPTIONS)):
    events, got = ends("not asked: " + name, state, says)
    told = ask(says, args=("--status", "claude"))
    check("and its status says so: " + name, told[0] == [{"state": state, "account": ""}] and told[1] == 0, told[:2])
    if any("text" in g for g in got):
        check("the question did not leave: " + name, False)
with open(os.path.join(managed, "managed-settings.json"), "w", encoding="utf-8") as f:
    f.write('{"env": {"ANTHROPIC_BASE_URL": "https://proxy.example"}}')
ends("not asked: an organization's settings that name another server", "elsewhere", {})
os.mkdir(os.path.join(managed, "managed-settings.d"))
os.rename(os.path.join(managed, "managed-settings.json"), os.path.join(managed, "managed-settings.d", "10-a.json"))
ends("not asked: the same in a folder of settings", "elsewhere", {})
shutil.rmtree(os.path.join(managed, "managed-settings.d"))
os.rename(os.path.join(bin_, "bwrap"), os.path.join(bin_, "away"))
_, got = ends("not asked: no box can be made", "error", {})
check("and the agent is not run at all", got == [], got)
os.rename(os.path.join(bin_, "away"), os.path.join(bin_, "bwrap"))
os.chmod(os.path.join(bin_, "claude"), 0o777)
ends("not asked: a program anyone can write", "absent", {})
os.chmod(os.path.join(bin_, "claude"), 0o755)
told = ask({}, args=("--status", "claude"))
check("ready, with the account the agent says", told[0] == [{"state": "ready", "account": "a@b.example · max"}] and told[3] == [], told[:2])
check("the status sends no question", all("text" not in g for g in told[2]))

# ---- how it ends -------------------------------------------------------------------------------------------------------------
ends("a tool in its list ends the question", "unbounded", {"events": [{**INIT, "tools": ["Read"]}, words("x"), DONE]})
ends("so does a server", "unbounded", {"events": [{**INIT, "mcp_servers": [{"name": "x"}]}, words("x"), DONE]})
for name in ("tools", "mcp_servers"):
    ends("a list that is missing is not an empty one: " + name, "unbounded", {"events": [{k: v for k, v in INIT.items() if k != name}, words("x"), DONE]})
events, _ = ends("words before the list", "failed", {"events": [words("x"), DONE]})
check("are not passed on", events == [{"end": "failed"}], events)
error = lambda text, code=None: {"events": [INIT, {"type": "result", "subtype": "success", "is_error": True, "result": text, "api_error_status": code}], "code": 1}
ends("the account is refused", "account", error("API Error: 401", 401))
ends("the account is refused, in words", "account", error("Not logged in · Please run /login"))
ends("the limit of use", "limit", error("You've hit your limit", 429))
ends("no network", "network", error("API Error: Unable to connect to API"))
ends("another error", "failed", error("API Error: 500", 500))
ends("an end without a result", "failed", {"events": [INIT, words("The")], "code": 1})
ends("a result, then a failure", "failed", {"code": 3})
events, _ = ends("lines that are no events are left out", "done", {"events": ["", "warning", "[1]", "{\"type\": 3}", INIT, words("Blue."), {"type": "stream_event"}, DONE]})
check("and the words are there", events == [{"t": "Blue."}, {"end": "done"}], events)
ends("more than an answer holds", "long", {"events": [INIT, words("123456"), words("789012"), DONE], "wait": 20}, program=small)
start = time.monotonic()
ends("too slow", "timeout", {"events": [INIT, words("The")], "wait": 20}, program=fast)
check("in time", time.monotonic() - start < 8, time.monotonic() - start)


def stop(proc):
    line = proc.stdout.readline()
    check("a first word came", line == b'{"t": "The"}\n', line)
    asked.append(time.monotonic())
    proc.send_signal(signal.SIGTERM)


asked = []
ends("stopped", "stopped", {"events": [INIT, words("The")], "wait": 20}, before=stop)
check("at once", time.monotonic() - asked[0] < 2.5, time.monotonic() - asked[0])
time.sleep(0.2)
left = subprocess.run(["pgrep", "-f", os.path.join(bin_, "claude")], stdout=subprocess.PIPE, check=False).stdout.decode()
check("and the agent with it", left == "", left)

start = time.monotonic()
reader = subprocess.Popen([test, "claude"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env=STRAY)
with open(os.path.join(bin_, "says"), "w", encoding="utf-8") as f:
    json.dump({**GOOD, "events": [INIT] + [words("The ")] * 20000, "wait": 20}, f)
reader.stdin.write(b"Why?")
reader.stdin.close()
reader.stdout.readline()
reader.stdout.close()
check("ended when nobody reads any more", reader.wait(timeout=30) == 1 and time.monotonic() - start < 10, time.monotonic() - start)

# ---- what is no question -----------------------------------------------------------------------------------------------------
for name, text in (("nothing", b""), ("spaces", b" \n "), ("not a text", b"\xff\xfe"), ("a zero", b"a\0b"), ("too long", b"a" * 262145)):
    events, got = ends("refused: " + name, "failed", {}, text=text)
    check("and nothing was started: " + name, got == [], got)
_, got = ends("the longest", "done", {}, text=b"a" * 262144)
check("whole", len(got[-1]["text"]) == 262145)
found = ask({}, args=("--find", "claude"))
check("found without being run", found[0] == [{"state": "found", "account": ""}] and found[2] == [], found[:3])
os.rename(os.path.join(bin_, "claude"), os.path.join(bin_, "away"))
check("or absent", ask({}, args=("--find", "claude"))[0] == [{"state": "absent", "account": ""}])
os.rename(os.path.join(bin_, "away"), os.path.join(bin_, "claude"))
for args in ((), ("codex",), ("--status",), ("--find",), ("claude", "x")):
    check("another use: %r" % (args,), subprocess.run([test, *args], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=STRAY, check=False).returncode == 2)
os.chmod(ask_dir, 0o777)
ends("a folder others can write is refused", "error", {})
sys.exit(failed)
