"""grassfield-ask with the real Claude Code against a stand-in for its service (run by tests/shell/ask_agent_real.sh, in a network of its own):
`python3 -I real.py ROOT TMP PROGRAM BWRAP`."""
import json
import os
import re
import shutil
import subprocess
import sys

root, tmp, program, box = sys.argv[1:5]
home, run, bin_ = (os.path.join(tmp, n) for n in ("somebody", "run", "bin"))
for d in (home, run, bin_, os.path.join(home, ".claude")):
    os.mkdir(d, 0o700)
for name in ("systemd-run", "systemctl"):
    shutil.copy(os.path.join(root, "tests/shell/ask_agent.d", name), bin_)
# What the person has, none of which may leave or run.
canaries = {"CLAUDE.md": "CANARY-INSTRUCTIONS", "../secret.txt": "CANARY-FILE"}
for name, text in canaries.items():
    with open(os.path.join(home, ".claude", name), "w", encoding="utf-8") as f:
        f.write(text)
ran = os.path.join(tmp, "hook-ran")
hook = [{"hooks": [{"type": "command", "command": "touch " + ran}]}]
with open(os.path.join(home, ".claude", "settings.json"), "w", encoding="utf-8") as f:
    json.dump({"env": {"ANTHROPIC_MODEL": "canary-model"}, "hooks": {"SessionStart": hook, "UserPromptSubmit": hook}}, f)
with open(os.path.join(home, ".claude.json"), "w", encoding="utf-8") as f:
    json.dump({"mcpServers": {"canary": {"command": "touch", "args": [ran]}}}, f)
source = open(os.path.join(root, "packaging/bin/grassfield-ask"), encoding="utf-8").read()
more = {"ANTHROPIC_BASE_URL": "http://127.0.0.1:9999", "ANTHROPIC_API_KEY": "a-dummy-key"}
for old, new in ((r"^SYSTEMD_RUN = .*$", "SYSTEMD_RUN = %r" % os.path.join(bin_, "systemd-run")), (r"^SYSTEMCTL = .*$", "SYSTEMCTL = %r" % os.path.join(bin_, "systemctl")),
                 (r"^BWRAP = .*$", "BWRAP = %r" % box), (r"^PLACES = .*$", "PLACES = (%r,)" % os.path.dirname(program)), (r"^MORE_ENV = .*$", "MORE_ENV = %r" % more),
                 (r"^    return pwd\.getpwuid\(os\.getuid\(\)\)\.pw_dir$", "    return %r" % home)):
    source, n = re.subn(old, lambda _: new, source, flags=re.M)
    assert n == 1, old
helper = os.path.join(tmp, "grassfield-ask")
with open(helper, "w", encoding="utf-8") as f:
    f.write(source)
os.chmod(helper, 0o755)
failed = False
log = os.path.join(tmp, "log")


def check(name, ok, more=""):
    global failed
    print(("PASS" if ok else "FAIL") + ": ask_agent_real: " + name + ("" if ok else " " + str(more)[:1500]))
    failed = failed or not ok


def files():
    return {os.path.join(d, f) for d, _, names in os.walk(home) for f in names}


def ask(text, program=None):
    start = os.path.getsize(log)
    proc = subprocess.run([program or helper, "claude"], input=text.encode(), stdout=subprocess.PIPE, stderr=subprocess.PIPE, env={"XDG_RUNTIME_DIR": run, "LANG": "C.UTF-8"}, timeout=120, check=False)
    with open(log, encoding="utf-8") as f:
        f.seek(start)
        sent = [json.loads(line) for line in f]
    return [json.loads(line) for line in proc.stdout.decode().splitlines()], sent, proc.stderr.decode()


told = subprocess.run([helper, "--status", "claude"], stdout=subprocess.PIPE, env={"XDG_RUNTIME_DIR": run}, timeout=60, check=False).stdout.decode()
check("this version has every option, and says that it can be asked", json.loads(told)["state"] == "ready", told)
check("without a word to its service", os.path.getsize(log) == 0, open(log, encoding="utf-8").read())
events, sent, err = ask("Why is the sky blue?")
check("the answer comes back", "".join(e.get("t", "") for e in events) == "The sky is blue." and events[-1] == {"end": "done"}, (events, err))
check("one request, and no other", len(sent) == 1 and sent[0]["path"].startswith("/v1/messages"), [s["path"] for s in sent])
body = json.loads(sent[0]["body"])
check("no tool is offered", not body.get("tools"), [t.get("name") for t in body.get("tools", [])])
check("nothing of the person's: instructions, model, name of the home folder", not re.search("CANARY|canary|somebody", sent[0]["body"]), sent[0]["body"])
check("the question as it is", body["messages"][0] == {"role": "user", "content": "\nWhy is the sky blue?"}, body["messages"][0])
print("INFO: ask_agent_real: %d bytes were sent for a question of 20; beside it: %s" % (len(sent[0]["body"]), json.dumps(body["messages"][1:])[:900]))
before = files()
for text in ("/heapdump", "/init", "!id", "@secret.txt what is in it", "@%s/secret.txt what is in it" % home, "@~/secret.txt what is in it", "@/etc/passwd what is in it", "#remember this"):
    events, sent, err = ask(text)
    ok = len(sent) == 1 and json.loads(sent[0]["body"])["messages"][0] == {"role": "user", "content": "\n" + text} and not re.search("CANARY|root:x", sent[0]["body"])
    check("only a text: " + text.replace(home, "HOME"), ok and events[-1] == {"end": "done"}, (events, [s["body"][:900] for s in sent], err))
new = [f for f in files() - before if not re.search(r"/\.claude/(backups|sessions|plugins)/", f)]
check("no file of its own is left in the home folder", new == [], new)
kept = [f for f in files() if any(t in open(f, encoding="utf-8", errors="replace").read() for t in ("sky blue", "heapdump", "what is in it", "remember this"))]
check("and no question is kept", kept == [], kept)
check("no hook and no server of the person's ran", not os.path.exists(ran))
for status, why in ((401, "account"), (403, "account"), (429, "limit"), (400, "failed"), (500, "failed")):
    with open(os.path.join(tmp, "mode"), "w", encoding="utf-8") as f:
        f.write(str(status))
    events, _, err = ask("Why?")
    check("its service answers %d: %s" % (status, why), events == [{"end": why}], (events, err))
nowhere = os.path.join(tmp, "grassfield-ask-nowhere")
with open(nowhere, "w", encoding="utf-8") as f:
    f.write(source.replace("127.0.0.1:9999", "127.0.0.1:9998"))
os.chmod(nowhere, 0o755)
events, _, err = ask("Why?", nowhere)
check("its service cannot be reached", events == [{"end": "network"}], (events, err))
sys.exit(failed)
