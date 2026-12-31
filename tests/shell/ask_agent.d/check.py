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
for name in ("systemd-run", "systemctl", "bwrap"):
    shutil.copy(os.path.join(fakes, name), bin_)
for name in ("claude", "codex"):
    shutil.copy(os.path.join(fakes, "agent"), os.path.join(bin_, name))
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
         "MANAGED": repr({"claude": managed, "codex": managed}), "OMARCHY_ACCOUNT": repr(os.path.join(tmp, "omarchy-agent-account-home"))}
test = variant("ask-test", **tools)
fast = variant("ask-fast", ANSWER_SECONDS="1", GRACE_SECONDS="0.5", **tools)
small = variant("ask-small", MAX_ANSWER="10", **tools)

OPTIONS = ["--restricted", "--tools", "--strict-mcp-config", "--no-session-persistence", "--disable-slash-commands", "--output-format", "--include-partial-messages", "--verbose",
           "--system-prompt"]
INIT = {"type": "system", "subtype": "init", "tools": [], "mcp_servers": []}
DONE = {"type": "result", "subtype": "success", "is_error": False, "result": "The sky is blue."}
GOOD = {"help": "Usage: claude\n  " + "\n  ".join(OPTIONS), "status": json.dumps({"loggedIn": True, "authMethod": "claude.ai", "apiProvider": "firstParty", "email": "a@b.example",
        "subscriptionType": "max"})}


# Codex 0.180.0's words.
OFF = ["apps", "browser_use", "browser_use_external", "code_mode_host", "computer_use", "daemon_auto_start", "external_agent_memory_import", "goals", "hooks", "image_generation", "in_app_browser",
       "multi_agent", "plugins", "remote_plugin", "shell_snapshot", "shell_tool", "skill_mcp_dependency_install", "sleep_tool", "statsig_gates", "tool_suggest", "unbounded_connection_retries",
       "view_image", "workspace_dependencies"]
CODEX_OPTIONS = ["--json", "--ephemeral", "--ignore-user-config", "--ignore-rules", "--skip-git-repo-check", "--sandbox", "--web-search", "--no-subagents", "--no-read-memories", "--disable"]
CODEX = {"help": "Usage: codex exec\n  " + "\n  ".join(CODEX_OPTIONS), "status": "Logged in using ChatGPT",
         "features": "\n".join(["%-40s stable             false" % n for n in OFF] + ["steer                                    under development  true"])}
START = {"type": "turn.started"}
OVER = {"type": "turn.completed", "usage": {}}


def said(text):
    return {"type": "item.completed", "item": {"id": "item_1", "type": "agent_message", "text": text}}


def words(text):
    return {"type": "stream_event", "event": {"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": text}}}


STRAY = {"ANTHROPIC_API_KEY": "stray", "ANTHROPIC_BASE_URL": "http://127.0.0.1:9", "ANTHROPIC_AUTH_TOKEN": "stray", "CLAUDE_CODE_USE_BEDROCK": "1", "HTTPS_PROXY": "http://127.0.0.1:9",
         "NODE_OPTIONS": "--stray", "PATH": "/stray:/usr/bin", "LANG": "fr_FR.UTF-8", "XDG_RUNTIME_DIR": run}


def write(agent, says):
    good = {**GOOD, "events": [INIT, words("The sky "), words("is blue."), DONE], **says} if agent == "claude" else {**CODEX, "events": [START, said("The sky is blue."), OVER], **says}
    told = {"--help": good["help"], "auth status": good["status"]} if agent == "claude" else {"exec --help": good["help"], "login status": good["status"], "features list": good["features"]}
    with open(os.path.join(bin_, "says-" + agent), "w", encoding="utf-8") as f:
        json.dump({**good, "told": told}, f)


def ask(says, text="Why is the sky blue?", program=test, args=("claude",), env=None, before=None):
    """Runs the helper: (its events, its status, what the agent got, the units, its standard error). `says`: "help", "status" and "features" change what the
    agent tells of itself, the rest how it answers."""
    for name in ("got", "units", "boxes"):
        open(os.path.join(bin_, name), "w").close()
    write(args[-1], says)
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
same = [[re.sub(r"/ask/[^/]+/(void|rules)$", r"/ask/\1", o) for o in b["options"]] for b in boxes]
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
# The person's own file: another service named there is refused, and the box has of it what says who is asking, nothing else.
elsewhere = os.path.join(tmp, "elsewhere")
os.mkdir(elsewhere)
for folder, env in ((home, {}), (elsewhere, {"CLAUDE_CONFIG_DIR": elsewhere})):
    for name in ("ANTHROPIC_BASE_URL", "ANTHROPIC_VERTEX_BASE_URL", "CLAUDE_CODE_USE_BEDROCK"):
        with open(os.path.join(folder, ".claude.json"), "w", encoding="utf-8") as f:
            json.dump({"env": {name: "http://127.0.0.1:9"}}, f)
        _, got = ends("not asked: the person's own file names another service: %s, %s" % (name, "where the person keeps it" if env else "in the home folder"), "elsewhere", {}, env=env)
        check("and the agent was not started", got == [], got)
    os.unlink(os.path.join(folder, ".claude.json"))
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
write("claude", {"events": [INIT] + [words("The ")] * 20000, "wait": 20})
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
# A version manager's shim is said, never run: in its own folder, or as a link in a place that is looked at. mise's is a link to it, asdf's a script that
# starts it. Each manager here writes that it was started.
started = os.path.join(home, "tools", "started")
os.makedirs(os.path.dirname(started))


def script(path, line):
    with open(path, "w", encoding="utf-8") as f:
        f.write("#!/bin/sh\n" + line + "\n")
    os.chmod(path, 0o755)


def unstarted(name):
    check("and the manager was not started: " + name, not os.path.exists(started), os.path.exists(started) and open(started, encoding="utf-8").read())
    if os.path.exists(started):
        os.unlink(started)


managers = {n: os.path.join(home, "tools", n) for n in ("mise", "asdf")}
for name, manager in managers.items():
    script(manager, 'echo "%s $*" >> "%s"' % (name, started))
folders = {"mise": ".local/share/mise/shims", "asdf": ".asdf/shims"}


def shim_of(name, place):
    path = os.path.join(home, place, "claude")
    if name == "mise":
        os.symlink(managers[name], path)
    else:
        script(path, 'exec "%s" exec claude "$@"' % managers[name])
    return path


subprocess.run([managers["mise"], "--version"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
check("(a manager that is started says so)", os.path.exists(started))
os.unlink(started)
for name, place in folders.items():
    os.makedirs(os.path.join(home, place))
    shim = shim_of(name, place)
    told = ask({}, args=("--find", "claude"))
    check("only a version manager's: " + place, told[0] == [{"state": "shim", "account": ""}] and told[2] == [], told[:3])
    check("nor is its account asked: " + place, ask({}, args=("--status", "claude"))[0::2][:2] == ([{"state": "shim", "account": ""}], []))
    _, got = ends("nor a question: " + place, "shim", {})
    check("and nothing was started: " + place, got == [], got)
    check("the other agent is not concerned: " + place, ask({}, args=("--find", "codex"))[0] == [{"state": "found", "account": ""}])
    unstarted(place)
    # The same shim, by a link in a place that is looked at.
    os.symlink(shim, os.path.join(bin_, "claude"))
    check("a link to a shim: " + place, ask({}, args=("--find", "claude"))[0] == ask({}, args=("--status", "claude"))[0] == [{"state": "shim", "account": ""}])
    _, got = ends("nor is a question sent through it: " + place, "shim", {})
    unstarted("a link to a shim, " + place)
    os.unlink(os.path.join(bin_, "claude"))
    os.unlink(shim)
    # What is left of a manager that was removed.
    os.symlink(os.path.join(home, "tools", "gone"), shim)
    check("a shim that leads nowhere: " + place, ask({}, args=("--find", "claude"))[0] == [{"state": "shim", "account": ""}])
    os.unlink(shim)
os.symlink(managers["mise"], os.path.join(bin_, "claude"))
_, got = ends("a link to the manager in a place that is looked at", "shim", {})
unstarted("a link to it")
os.unlink(os.path.join(bin_, "claude"))
os.rename(os.path.join(bin_, "away"), os.path.join(bin_, "claude"))
shim = shim_of("asdf", folders["asdf"])
check("the program itself comes before a shim", ask({}, args=("--find", "claude"))[0] == [{"state": "found", "account": ""}])
os.unlink(shim)
# tmp/none is looked at before bin_: a manager's link there hides no program that comes after it.
os.mkdir(os.path.join(tmp, "none"))
os.symlink(managers["mise"], os.path.join(tmp, "none", "claude"))
_, got = ends("the program itself, behind a link to the manager", "done", {})
check("and it is the one that answered", got[-1]["name"] == "claude", got)
unstarted("a link before the program")
shutil.rmtree(os.path.join(tmp, "none"))
for args in ((), ("other",), ("--status",), ("--find",), ("claude", "x"), ("--status", "other"), ("claude", "codex"), ("--find", "--status", "codex")):
    check("another use: %r" % (args,), subprocess.run([test, *args], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=STRAY, check=False).returncode == 2)

# ---- Codex -------------------------------------------------------------------------------------------------------------------
codex = {"args": ("codex",)}
events, code, got, units, err = ask({}, "$skill /init @/etc/passwd why?", **codex)
question = got[-1]
check("codex: its answer", events == [{"t": "The sky is blue."}, {"end": "done"}] and code == 0 and err == "", (events, code, err))
check("codex: the question is on standard input, and in no argument", question["text"] == "\n$skill /init @/etc/passwd why?" and "passwd" not in json.dumps([question["args"], units]))
args = question["args"]
pairs = [args[i:i + 2] for i in range(len(args))]
check("codex: the most restricted form", args[:7] == ["exec", "--json", "--ephemeral", "--ignore-user-config", "--ignore-rules", "--skip-git-repo-check", "--sandbox"] and ["--sandbox", "read-only"] in pairs and
      ["--web-search", "disabled"] in pairs and "--no-subagents" in args and "--no-read-memories" in args and all(["--disable", n] in pairs for n in OFF), args)
check("codex: nothing of its own is kept or added", all(["-c", v] in pairs for v in ('approval_policy="never"', 'model_instructions_file="/rules"', "project_doc_max_bytes=0", 'sqlite_home="/tmp"', 'log_dir="/tmp"',
      'history.persistence="none"', "analytics.enabled=false", "feedback.enabled=false", "skills.include_instructions=false", "include_environment_context=false")), args)
check("codex: the environment is chosen", set(question["env"]) - {"LC_CTYPE", "PWD"} == {"HOME", "PATH", "TERM", "LANG"}, question["env"])
check("codex: it is asked for its options, its account and its features first", sorted(" ".join(g["args"][-2:]) for g in got[:-1]) == ["exec --help", "features list", "login status"], got[:-1])
events, code, got, units, err = ask({}, env={"CODEX_HOME": kept}, **codex)
box = units[0]["command"]
check("codex: the account is taken where the person keeps it", got[-1]["env"].get("CODEX_HOME") == "/home/ask/.codex" and ["--bind", kept, "/home/ask/.codex"] in [box[i:i + 3] for i in range(len(box))], box)
# The account chosen in Omarchy: its command says where it is, and only one of its own folders is taken.
omarchy = os.path.join(tmp, "omarchy-agent-account-home")
accounts = os.path.join(tmp, "state", "omarchy", "agents", "accounts", "codex")
work = os.path.join(accounts, "work")
os.makedirs(work, 0o700)
shared = os.path.join(accounts, "shared")
os.mkdir(shared)
os.chmod(shared, 0o777)
os.symlink(kept, os.path.join(accounts, "away"))
state = {"XDG_STATE_HOME": os.path.join(tmp, "state")}


def chosen(line):
    with open(omarchy, "w", encoding="utf-8") as f:
        f.write("#!/bin/sh\n%s\n" % line)
    os.chmod(omarchy, 0o755)


def folder_of(units):
    return next(units[0]["command"][i + 1] for i in range(len(units[0]["command"])) if units[0]["command"][i] == "--bind")


chosen("[ \"$*\" = codex ] && printf '%s\\n' '" + work + "'")
_, _, got, chosen_units, err = ask({}, env=state, **codex)
check("codex: the account chosen in Omarchy is the one asked", folder_of(chosen_units) == work and got[-1]["env"].get("CODEX_HOME") == "/home/ask/.codex", err)
_, _, got, chosen_units, err = ask({}, env={**state, "CODEX_HOME": kept}, **codex)
check("codex: the person's own variable comes first", folder_of(chosen_units) == kept, err)
chosen("true")
_, _, got, chosen_units, err = ask({}, env=state, **codex)
check("codex: Omarchy's first account is the agent's own", "CODEX_HOME" not in got[-1]["env"], err)
for name, line in (("that is not there", "echo '%s/gone'" % accounts), ("outside of Omarchy's folder", "echo '%s'" % kept), ("behind a link", "echo '%s/away'" % accounts),
                   ("others can write in", "echo '%s'" % shared), ("of another agent", "echo '%s'" % os.path.join(os.path.dirname(accounts), "claude")), ("that cannot be told", "exit 1")):
    chosen(line)
    events, code, got, chosen_units, err = ask({}, env=state, **codex)
    check("codex: not asked with an account " + name, events == [{"end": "error"}] and code == 1 and not any("text" in g for g in got), (events, err))
os.remove(omarchy)
for name, state, says in (
        ("signed out", "signed-out", {"status": "Not logged in"}),
        ("a status of another form", "error", {"status": "Hello"}),
        ("a program that says nothing", "error", {"help": ""}),
        ("no features", "old", {"features": ""}),
        *(("no " + o, "old", {"help": CODEX["help"].replace(o, "--other")}) for o in CODEX_OPTIONS),
        *((n + " stays on", "old", {"features": re.sub(r"(?m)^(%s .*)false$" % n, r"\1true", CODEX["features"])}) for n in OFF)):
    _, got = ends("codex: not asked: " + name, state, says, **codex)
    if any("text" in g for g in got):
        check("the question did not leave: " + name, False)
for status, account in (("Logged in using ChatGPT", "ChatGPT"), ("API key configured - ***\nAuthentication is checked when you send a request.", "API")):
    check("codex: ready, with " + account, ask({"status": status}, args=("--status", "codex"))[0] == [{"state": "ready", "account": account}])
with open(os.path.join(root, "packaging/bin/grassfield-ask"), encoding="utf-8") as f:
    check("the system's settings are looked for where each agent has them", 'MANAGED = {"claude": "/etc/claude-code", "codex": "/etc/codex"}\n' in f.read())
with open(os.path.join(managed, "config.toml"), "w", encoding="utf-8") as f:
    f.write('openai_base_url = "https://proxy.example/v1"')
ends("codex: not asked: the system's settings name another server", "elsewhere", {}, **codex)
os.unlink(os.path.join(managed, "config.toml"))
used = lambda kind, **more: {"type": "item.started", "item": {"id": "item_2", "type": kind, **more}}
for name, event in (("a command", used("command_execution", command="ls")), ("a change of files", used("file_change")), ("a search of the web", used("web_search")), ("a tool of a server", used("mcp_tool_call", server="x")),
                    ("a tool it was not to have", used("tool_call", tool="view_image")), ("something new", used("other"))):
    events, _ = ends("codex: %s ends the question" % name, "unbounded", {"events": [START, event, said("x"), OVER]}, **codex)
    check("and nothing is passed on", events == [{"end": "unbounded"}], events)
events, _ = ends("codex: a tool that answers nothing does not", "done", {"events": [START, used("tool_call", tool="exec"), used("error", message="x"), used("reasoning", text="x"), used("agent_message", text="On"), said("One."), said("Two."), OVER]}, **codex)
check("codex: its messages follow each other", events == [{"t": "One."}, {"t": "\n\nTwo."}, {"end": "done"}], events)
fail = lambda text: {"events": [START, {"type": "error", "message": text}, {"type": "turn.failed", "error": {"message": text}}], "code": 1}
for text, why in (("unexpected status 401 Unauthorized: x", "account"), ("unexpected status 403 Forbidden: x", "account"), ("Your access token could not be refreshed. Please sign in again.", "account"),
                  ("You\u2019ve hit your usage limit. Try again later.", "limit"), ("Connection failed: error sending request", "network"), ("We\u2019re currently experiencing high demand", "failed")):
    ends("codex: " + text, why, fail(text), **codex)
ends("codex: an end without an answer", "failed", {"events": [START, OVER]}, **codex)
os.rename(os.path.join(bin_, "codex"), os.path.join(bin_, "away"))
check("codex: absent", ask({}, args=("--find", "codex"))[0] == [{"state": "absent", "account": ""}])
os.rename(os.path.join(bin_, "away"), os.path.join(bin_, "codex"))
check("codex: found without being run", ask({}, args=("--find", "codex"))[0::2][:2] == ([{"state": "found", "account": ""}], []))

os.chmod(ask_dir, 0o777)
ends("a folder others can write is refused", "error", {})
sys.exit(failed)
