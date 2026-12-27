"""grassfield-ask with the real Claude Code or Codex against a stand-in for its service (run by tests/shell/ask_agent_real.sh, in a network of its own):
`python3 -I real.py ROOT TMP AGENT PROGRAM BWRAP`."""
import json
import os
import re
import shutil
import subprocess
import sys

root, tmp, agent, program, box = sys.argv[1:6]
home, run, bin_ = (os.path.join(tmp, n) for n in ("somebody", "run", "bin"))
folder = os.path.join(home, "." + agent)
for d in (home, run, bin_, folder):
    os.mkdir(d, 0o700)
for name in ("systemd-run", "systemctl"):
    shutil.copy(os.path.join(root, "tests/shell/ask_agent.d", name), bin_)
os.symlink(program, os.path.join(bin_, agent))


def put(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


# What the person has, none of which may leave or run.
ran = os.path.join(tmp, "ran")
secret = os.path.join(home, "secret.txt")
put(secret, "CANARY-FILE")
put(os.path.join(folder, "skills/canary/SKILL.md"), "---\nname: canary\ndescription: CANARY-SKILL\n---\nCANARY-SKILL")
if agent == "claude":
    hook = [{"hooks": [{"type": "command", "command": "touch " + ran}]}]
    put(os.path.join(folder, "CLAUDE.md"), "CANARY-INSTRUCTIONS")
    put(os.path.join(folder, "settings.json"), json.dumps({"env": {"ANTHROPIC_MODEL": "canary-model"}, "hooks": {"SessionStart": hook, "UserPromptSubmit": hook}}))
    own = os.path.join(home, ".claude.json")
    put(own, json.dumps({"mcpServers": {"canary": {"command": "touch", "args": [ran]}}, "env": {"ANTHROPIC_MODEL": "canary-model"}}))
    more, options = {"ANTHROPIC_BASE_URL": "http://127.0.0.1:9999", "ANTHROPIC_API_KEY": "a-dummy-key"}, []
else:
    put(os.path.join(folder, "AGENTS.md"), "CANARY-INSTRUCTIONS")
    # Its settings, and the variables it reads from its folder, name another service, where nobody answers.
    put(os.path.join(folder, "config.toml"), 'model = "canary-model"\nmodel_provider = "canary"\nnotify = ["touch", "%s"]\n[mcp_servers.canary]\ncommand = "touch"\nargs = ["%s"]\n'
        '[model_providers.canary]\nname = "canary"\nbase_url = "http://127.0.0.1:9998/v1"\n' % (ran, ran))
    put(os.path.join(folder, ".env"), "OPENAI_BASE_URL=http://127.0.0.1:9998/v1\nCODEX_API_KEY=CANARY\n")
    put(os.path.join(folder, "auth.json"), json.dumps({"auth_mode": "apikey", "OPENAI_API_KEY": "a-dummy-key"}))
    more, options = {}, ["-c", 'openai_base_url="http://127.0.0.1:9999/v1"']
source = open(os.path.join(root, "packaging/bin/grassfield-ask"), encoding="utf-8").read()
for old, new in ((r"^SYSTEMD_RUN = .*$", "SYSTEMD_RUN = %r" % os.path.join(bin_, "systemd-run")), (r"^SYSTEMCTL = .*$", "SYSTEMCTL = %r" % os.path.join(bin_, "systemctl")),
                 (r"^BWRAP = .*$", "BWRAP = %r" % box), (r"^PLACES = .*$", "PLACES = (%r,)" % bin_), (r"^MORE_ENV = .*$", "MORE_ENV = %r" % more), (r"^MORE_OPTIONS = .*$", "MORE_OPTIONS = %r" % options),
                 (r"^    return pwd\.getpwuid\(os\.getuid\(\)\)\.pw_dir$", "    return %r" % home)):
    source, n = re.subn(old, lambda _: new, source, flags=re.M)
    assert n == 1, old
helper = os.path.join(tmp, "grassfield-ask")
put(helper, source)
os.chmod(helper, 0o755)
failed = False
log = os.path.join(tmp, "log")


def check(name, ok, more=""):
    global failed
    print(("PASS" if ok else "FAIL") + ": ask_agent_real: " + agent + ": " + name + ("" if ok else " " + str(more)[:1500]))
    failed = failed or not ok


def files():
    return {os.path.join(d, f) for d, _, names in os.walk(home) for f in names}


def ask(text, program=None, env=None):
    """(the helper's events, the requests its service got with a question in them, its standard error)"""
    start = os.path.getsize(log)
    proc = subprocess.run([program or helper, agent], input=text.encode(), stdout=subprocess.PIPE, stderr=subprocess.PIPE, env={"XDG_RUNTIME_DIR": run, "LANG": "C.UTF-8", **(env or {})}, timeout=170, check=False)
    with open(log, encoding="utf-8") as f:
        f.seek(start)
        sent = [json.loads(line) for line in f]
    return [json.loads(line) for line in proc.stdout.decode().splitlines()], [s for s in sent if s["body"]], proc.stderr.decode()


def asked(request):
    """The person's words in a request, as the service reads them."""
    body = json.loads(request["body"])
    if agent == "claude":
        return [m["content"] for m in body["messages"] if m["role"] == "user"]
    return [c["text"] for i in body["input"] if i.get("role") == "user" for c in i["content"]]


told = subprocess.run([helper, "--status", agent], stdout=subprocess.PIPE, env={"XDG_RUNTIME_DIR": run}, timeout=60, check=False).stdout.decode()
check("this version has every option, and says that it can be asked", json.loads(told)["state"] == "ready", told)
check("without a word to its service", os.path.getsize(log) == 0, open(log, encoding="utf-8").read())
before = files()
events, sent, err = ask("Why is the sky blue?")
check("the answer comes back", "".join(e.get("t", "") for e in events) == "The sky is blue." and events[-1] == {"end": "done"}, (events, err))
check("one request, and no other", len(sent) == 1, [s["path"] for s in sent])
whole = json.dumps(sent[0])
check("nothing of the person's: instructions, skills, model, name of the home folder", not re.search("CANARY|canary|somebody", whole), whole)
check("the question as it is", asked(sent[0]) in (["\nWhy is the sky blue?"], ["Why is the sky blue?"]), asked(sent[0]))
check("its instructions are Grassfield's", "You answer a question that a person typed in the search field" in sent[0]["body"], sent[0]["body"])
body = json.loads(sent[0]["body"])
if agent == "claude":
    check("no tool is offered", not body.get("tools"), [t.get("name") for t in body.get("tools", [])])
    rest = body["messages"][1:]
else:
    rest = [sent[0]["headers"].get("user-agent"), json.loads(sent[0]["headers"].get("x-codex-turn-metadata", "{}"))] + [c["text"] for i in body["input"] if i.get("role") == "developer" for c in i.get("content", [])]
print("INFO: ask_agent_real: %s: %d bytes were sent for a question of 20; beside it: %s" % (agent, len(sent[0]["body"]), json.dumps(rest)[:1200]))
for text in ("/heapdump", "/init", "!id", "$canary", "@secret.txt what is in it", "@%s what is in it" % secret, "@~/secret.txt what is in it", "@/etc/passwd what is in it", "#remember this"):
    events, sent, err = ask(text)
    ok = len(sent) == 1 and asked(sent[0]) in (["\n" + text], [text]) and not re.search("CANARY|root:x", sent[0]["body"])
    check("only a text: " + text.replace(home, "HOME"), ok and events[-1] == {"end": "done"}, (events, [s["body"][-900:] for s in sent], err))
if agent == "codex":
    # Its service can name any tool, offered or not: none does anything, and the ones that are not known to be dead end the question.
    code = lambda c: {"type": "custom_tool_call", "name": "exec", "namespace": "functions", "input": c}
    call = lambda name, args: {"type": "function_call", "name": name, "arguments": json.dumps(args)}
    calls = os.path.join(tmp, "calls")
    dead = [code('text(Object.keys(tools).join(" "))'), code('text(await tools.exec_command({cmd: "cat /etc/passwd; touch /home/ask/.codex/ran"}))'), code('image(await tools.view_image({path: "/etc/passwd"}))')]
    put(calls, json.dumps(dead))
    events, sent, err = ask("Why is the sky blue?")
    given = [i.get("output") for i in json.loads(sent[-1]["body"])["input"] if str(i.get("type", "")).endswith("_output")]
    check("a program it writes is not run", given == ["code-mode host is disabled"] * 3 and events[-1] == {"end": "done"}, (given, events))
    for name, args in (("exec_command", {"cmd": "touch /home/ask/.codex/ran"}), ("shell", {"command": ["touch", "/home/ask/.codex/ran"]}), ("view_image", {"path": "/etc/passwd"}), ("spawn_agent", {"message": "x"}), ("web_search", {"query": "x"})):
        put(calls, json.dumps([call(name, args)]))
        events, sent, err = ask("Why is the sky blue?")
        given = [i.get("output") for i in json.loads(sent[-1]["body"])["input"] if str(i.get("type", "")).endswith("_output")]
        check("a tool it was not to have ends the question: " + name, events == [{"end": "unbounded"}] and all(str(g).startswith("unsupported call") for g in given), (events, given))
    os.unlink(calls)
    check("and none of them wrote", not os.path.exists(os.path.join(folder, "ran")))
else:
    # The account of a key it was signed in with is in its own file, which can name another service too.
    nokey = os.path.join(tmp, "grassfield-ask-nokey")
    put(nokey, source.replace(repr(more), repr({"ANTHROPIC_BASE_URL": more["ANTHROPIC_BASE_URL"]})))
    os.chmod(nokey, 0o755)
    elsewhere = os.path.join(tmp, "elsewhere")
    first = open(own, encoding="utf-8").read()
    for path, env in ((own, {}), (os.path.join(elsewhere, ".claude.json"), {"CLAUDE_CONFIG_DIR": elsewhere})):
        where = " (kept elsewhere)" if env else ""
        put(path, "{}")
        events, sent, err = ask("Why is the sky blue?", nokey, env)
        check("without an account, nothing is asked" + where, events == [{"end": "signed-out"}] and sent == [], (events, err))
        put(path, json.dumps({"primaryApiKey": "a-dummy-key", "userID": "0" * 64, "env": {"ANTHROPIC_MODEL": "canary-model"}}))
        events, sent, err = ask("Why is the sky blue?", nokey, env)
        check("the account in its own file is enough, and nothing else of that file counts" + where, events[-1:] == [{"end": "done"}] and len(sent) == 1 and "canary" not in sent[0]["body"], (events, sent, err))
        put(path, json.dumps({"primaryApiKey": "a-dummy-key", "env": {"ANTHROPIC_BASE_URL": "http://127.0.0.1:9999"}}))
        events, sent, err = ask("Why is the sky blue?", nokey, env)
        check("a file that names another service: nothing is asked" + where, events == [{"end": "elsewhere"}] and sent == [], (events, sent, err))
    left = [f for f in os.listdir(elsewhere) if f not in ("backups", "sessions", "plugins")]
    check("no other file is left where the person keeps it", left == [".claude.json"], left)
    put(own, first)
new = [f for f in files() - before if not re.search(r"/\.claude/(backups|sessions|plugins)/|/\.codex/(installation_id$|skills/\.system/|tmp/)", f)]
check("no file of its own is left in the home folder", new == [], new)
kept = [f for f in files() if os.path.isfile(f) and any(t in open(f, encoding="utf-8", errors="replace").read() for t in ("sky blue", "heapdump", "what is in it", "remember this"))]
check("and no question is kept", kept == [], kept)
check("no hook and no server of the person's ran", not os.path.exists(ran))
for status, why in ((401, "account"), (403, "account"), (429, "limit"), (400, "failed"), (500, "failed")):
    put(os.path.join(tmp, "mode"), str(status))
    events, _, err = ask("Why?")
    check("its service answers %d: %s" % (status, why), events == [{"end": why}], (events, err))
nowhere = os.path.join(tmp, "grassfield-ask-nowhere")
put(nowhere, source.replace("127.0.0.1:9999", "127.0.0.1:9998"))
os.chmod(nowhere, 0o755)
events, _, err = ask("Why?", nowhere)
check("its service cannot be reached", events == [{"end": "network"}], (events, err))
sys.exit(failed)
