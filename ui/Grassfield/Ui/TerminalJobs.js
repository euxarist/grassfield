.pragma library

// What would be stopped if a terminal closed (docs/specs/terminal.md TM4), one rule for its two readers: the Terminal before it closes a
// pane (apps/terminal/qml/TerminalWindow.qml, facts from Session::processes) and the question before a restart, a shutdown or a log out
// (shell/overlay/ConfirmDialog.qml, facts from LISTING): a terminal closes at once when it is asked to, whatever runs in it, where an app
// may refuse. Pure logic, unit-tested in tests/unit/tst_terminaljobs.qml, and with real shells in tests/unit/terminal/tst_session.cpp.

// Programs that only show something: a terminal opened for one of them closes without a question, since nothing is lost. The last one is
// the end screen of Omarchy's own terminal ("Done! Press any key to close").
const SHOW_ONLY = ["btop", "htop", "top", "atop", "nvtop", "less", "more", "most", "man", "omarchy-show-done"];

// The most names said; the rest is an ellipsis. The most characters of one name.
const MAX_NAMES = 3;
const MAX_LENGTH = 64;

const SHELLS = ["bash", "sh", "zsh", "fish", "dash", "ksh", "mksh", "tcsh", "csh", "nu", "elvish", "xonsh", "pwsh"];

// Programs that run another one: the name to say is the first word after them that is not an option. `takes`: the letters of the options
// that take the next word; `text`: the letter of the one whose next word is a text to run.
const SHELL = {text: "c", takes: "oO"};
const RUNNERS = new Map([
    ["sudo", {text: "", takes: "CDgpRrTtUu"}], ["doas", {text: "", takes: "Cu"}], ["env", {text: "", takes: "Cu"}], ["nice", {text: "", takes: "n"}],
    ["time", {text: "", takes: "fo"}], ["script", {text: "c", takes: ""}], ["python", {text: "c", takes: "WX"}], ["python3", {text: "c", takes: "WX"}],
    ["node", {text: "e", takes: "r"}], ["perl", {text: "e", takes: ""}], ["ruby", {text: "e", takes: "r"}]
]);

// The facts of the shell's reader: the processes in the order they were started, then the ones that have a terminal as their input, their
// output or their error (`ps` cannot tell).
const LISTING = ["sh", "-c", "ps -eo pid=,ppid=,pgid=,tpgid=,sid=,euid=,state=,args=; "
    + "exec find /proc/[0-9]*/fd/[012] -maxdepth 0 '(' -lname '/dev/pts/*' -o -lname /dev/tty ')' -printf '%p\\n' 2>/dev/null"];

// The processes that LISTING says: {pid, ppid, pgid, tpgid, sid, stopped, holds, args}. `holds`: it has the terminal as its input, its output
// or its error. What another user's process has cannot be read: a prompt's helper is never one, a command under sudo is.
function parse(text) {
    const rows = [], holders = new Set();
    for (const line of String(text).split("\n")) {
        const m = /^\s*(\d+)\s+(\d+)\s+(\d+)\s+(-?\d+)\s+(\d+)\s+(\d+)\s+([A-Za-z])\s+(.*)$/.exec(line);
        const holder = m ? null : /^\/proc\/(\d+)\/fd\//.exec(line);
        if (m && m[7] !== "Z")
            rows.push({pid: Number(m[1]), ppid: Number(m[2]), pgid: Number(m[3]), tpgid: Number(m[4]), sid: Number(m[5]), user: m[6], stopped: m[7] === "T", args: m[8].trim()});
        else if (holder)
            holders.add(Number(holder[1]));
    }
    const users = new Map(rows.filter(r => r.pid === r.sid).map(r => [r.sid, r.user]));
    for (const r of rows)
        r.holds = holders.has(r.pid) || (users.has(r.sid) && r.user !== users.get(r.sid));
    return rows;
}

// What a command line runs: {name, waits, inline}. `name`: its program's, or that of the script or program it runs. `waits`: it is a
// shell that waits for commands. `inline`: it runs a text of its command line (`sh -c`), which has no name of its own.
function read(args) {
    const words = String(args).split(/\s+/).filter(w => w !== "");
    const base = w => w.replace(/^-/, "").replace(/^.*\//, "").replace(/:$/, "").slice(0, MAX_LENGTH);
    for (let at = 0; at < words.length;) {
        const name = base(words[at]), shell = SHELLS.indexOf(name) >= 0, runner = shell ? SHELL : RUNNERS.get(name);
        if (runner === undefined)
            return {name: name, waits: false, inline: false};
        let next = at + 1, inline = false;
        for (; next < words.length && !inline && /^[-+]|^[A-Za-z_]\w*=/.test(words[next]); next++) {
            // A shell with a start-up file or command of its own (an editor's terminal) waits for commands after it.
            if (shell && /^(-C|--init-file|--rcfile|--init-command.*)$/.test(words[next]))
                return {name: name, waits: true, inline: false};
            const letter = /^-[A-Za-z]+$/.test(words[next]) ? words[next].slice(-1) : " ";
            inline = letter === runner.text;
            if (runner.takes.indexOf(letter) >= 0)
                next++;
        }
        // The text of `script` is a command line, which runs in another terminal: its name is there to read. Without one it runs a shell.
        if (inline !== (name === "script"))
            return {name: name, waits: false, inline: inline};
        if (next >= words.length)
            return {name: name, waits: shell, inline: false};
        at = next;
    }
    return {name: "", waits: false, inline: false};
}

function nameOf(args) {
    return read(args).name;
}

// The program that closing one terminal would stop, "" for none: `rows` are the processes of its session, whose leader is what the terminal
// was opened for. The one in front comes first, then what was put aside (Ctrl+Z) or in the background (&), in the order of the rows. A shell
// that waits for commands is none, nor is a program of SHOW_ONLY that the terminal was opened for, nor a helper of the prompt: that is
// a group of its own too, but it is not stopped and has nothing of the terminal left. `shell` on the leader: it is one, whatever its name.
function stoppedByClosing(rows) {
    const leader = rows.find(r => r.pid === r.sid);
    if (leader === undefined || leader.tpgid <= 1)
        return "";
    const groups = [leader.tpgid];
    for (const r of rows) {
        if ((r.stopped || r.holds) && groups.indexOf(r.pgid) < 0)
            groups.push(r.pgid);
    }
    for (const group of groups) {
        const members = rows.filter(r => r.pgid === group);
        let row = members.find(r => r.pid === group) ?? members[0];
        if (row === undefined || (row === leader && leader.shell))
            continue;
        let what = read(row.args);
        if (row === leader && what.waits)
            continue;
        // `sh -c "one; two"`, or "(one; two)" typed in a shell: the one that runs now.
        while (what.inline || what.waits) {
            const child = members.find(r => r.ppid === row.pid);
            if (child === undefined)
                break;
            row = child;
            what = read(row.args);
        }
        if (what.name !== "" && (group !== leader.pgid || SHOW_ONLY.indexOf(what.name) < 0))
            return what.name;
    }
    return "";
}

// The commands that run in the terminals of `windowPids` (the processes of the open windows), each name once, in the order of the
// process list. A process that leads its session and has a terminal is what that terminal was opened for.
function running(text, windowPids) {
    const rows = parse(text);
    const byPid = new Map(rows.map(r => [r.pid, r]));
    const roots = new Set(windowPids.filter(p => p > 1));
    const inWindow = row => {
        for (let r = row, i = 0; r !== undefined && i < rows.length; r = byPid.get(r.ppid), i++) {
            if (roots.has(r.pid))
                return true;
        }
        return false;
    };
    const names = [];
    for (const r of rows) {
        const name = r.pid === r.sid && inWindow(r) ? stoppedByClosing(rows.filter(x => x.sid === r.sid)) : "";
        if (name !== "" && names.indexOf(name) < 0)
            names.push(name);
    }
    return names;
}

function sentence(names) {
    return names.slice(0, MAX_NAMES).join(", ") + (names.length > MAX_NAMES ? "…" : "");
}
