import QtQuick
import QtTest
import Grassfield.Ui

// What would be stopped if a terminal closed (docs/specs/terminal.md TM4): the commands named before a restart, a shutdown or a log out
// (A1-26), and before the Terminal closes a pane. Real shells: tests/unit/terminal/tst_session.cpp.
TestCase {
    name: "TerminalJobs"

    // foot (500) with bash (501) running rsync (540); foot (600) with zsh (601) at its prompt; foot (700) whose only program is btop (701);
    // a terminal of an editor (800, 801) with bash (802) running sudo pacman (820); a service (900) with a tty of its own.
    readonly property string ps: "    1     0     1    -1     1     0 S /sbin/init\n"
        + "  500     1   500    -1   500  1000 S foot\n  501   500   501   540   501  1000 S bash\n  540   501   540   540   501  1000 S rsync -a /home /mnt\n  541   540   540   540   501  1000 S rsync -a /home /mnt\n"
        + "  600     1   600    -1   600  1000 S foot\n  601   600   601   601   601  1000 S -zsh\n"
        + "  700     1   700    -1   700  1000 S foot btop\n  701   700   701   701   701  1000 S btop\n"
        + "  800     1   800    -1   800  1000 S /usr/lib/code/code\n  801   800   800    -1   800  1000 S /usr/lib/code/code --type=ptyHost\n  802   801   802   820   802  1000 S /usr/bin/bash --init-file x\n  820   802   820   820   802     0 S sudo -E pacman -Syu\n"
        + "  900     1   900   910   900  1000 S bash\n  910   900   910   910   900  1000 S vim notes\n"

    function test_whatRuns() {
        compare(TerminalJobs.running(ps, [500, 600, 700, 800]).join("|"), "rsync|pacman");
        compare(TerminalJobs.running(ps, [600, 700]).length, 0, "a prompt and a program that only shows something lose nothing");
        compare(TerminalJobs.running(ps, []).length, 0);
        compare(TerminalJobs.running(ps, [0, 1, 500]).join(), "rsync", "an unknown process is not every process");
        compare(TerminalJobs.running("", [500]).length, 0);
    }

    // The session of one terminal, 10 in the window 5: rows without the numbers that never change, then who has the terminal.
    function one(front: int, rows: var, holders: var): string {
        return ["5 1 5 -1 5 1000 S foot"].concat(rows.map(r => `${r[0]} ${r[1]} ${r[2]} ${front} 10 ${r[5] ?? 1000} ${r[3]} ${r[4]}`),
            holders.map(p => `/proc/${p}/fd/0`)).join("\n");
    }

    function test_oneTerminal_data() {
        const shell = [10, 5, 10, "S", "zsh"];
        return [
            {tag: "opened for an editor", front: 10, rows: [[10, 5, 10, "S", "nvim notes.md"]], holders: [10], want: "nvim"},
            {tag: "opened for a script", front: 10, rows: [[10, 5, 10, "S", "/bin/bash /usr/bin/save.sh"]], holders: [10], want: "save.sh"},
            {tag: "opened for a pager", front: 10, rows: [[10, 5, 10, "S", "less notes"]], holders: [10], want: ""},
            {tag: "opened for a shell", front: 10, rows: [[10, 5, 10, "S", "/usr/bin/fish -l"]], holders: [10], want: ""},
            {tag: "a pager typed in a shell", front: 20, rows: [shell, [20, 10, 20, "S", "less notes"]], holders: [10, 20], want: "less"},
            // Omarchy's update, as Settings opens it.
            {tag: "update", front: 10, rows: [[10, 5, 10, "S", "bash -c omarchy-show-logo; omarchy-update; if (( $? != 130 )); then omarchy-show-done; fi"],
                [30, 10, 10, "S", "script -qefc /usr/bin/omarchy-update /tmp/omarchy-update.log"]], holders: [10, 30], want: "omarchy-update"},
            {tag: "update, done", front: 10, rows: [[10, 5, 10, "S", "bash -c omarchy-show-logo; omarchy-update; if (( $? != 130 )); then omarchy-show-done; fi"],
                [31, 10, 10, "S", "bash /usr/bin/omarchy-show-done"], [32, 31, 10, "S", "gum spin -- bash -c read -n 1 -s"]], holders: [10, 31, 32], want: ""},
            {tag: "a text without a program", front: 10, rows: [[10, 5, 10, "S", "bash -c while :; do :; done"]], holders: [10], want: "bash"},
            {tag: "put aside", front: 10, rows: [shell, [20, 10, 20, "T", "nvim notes.md"]], holders: [10, 20], want: "nvim"},
            {tag: "in the background", front: 10, rows: [shell, [20, 10, 20, "S", "make -j4"], [21, 10, 21, "S", "rsync a b"]], holders: [10, 20, 21], want: "make"},
            {tag: "in the background under sudo", front: 10, rows: [shell, [20, 10, 20, "S", "sudo make install", 0]], holders: [10], want: "make"},
            {tag: "a group of commands typed in a shell", front: 20, rows: [shell, [20, 10, 20, "S", "zsh"], [21, 20, 20, "S", "rsync a b"]], holders: [10, 20, 21], want: "rsync"},
            {tag: "in front before the rest", front: 21, rows: [shell, [20, 10, 20, "T", "nvim notes.md"], [21, 10, 21, "S", "make -j4"]], holders: [10, 20, 21], want: "make"},
            {tag: "helper of the prompt", front: 10, rows: [shell, [20, 10, 20, "S", "gitstatusd -G v1.5"], [21, 10, 10, "S", "zsh"]], holders: [10, 21], want: ""},
            {tag: "one that has ended", front: 10, rows: [shell, [20, 10, 20, "Z", "[make] <defunct>"]], holders: [10], want: ""},
            {tag: "the first of a pipe has ended", front: 20, rows: [shell, [21, 10, 20, "S", "sort -u"]], holders: [10, 21], want: "sort"}
        ];
    }

    function test_oneTerminal(data) {
        compare(TerminalJobs.running(one(data.front, data.rows, data.holders), [5]).join("|"), data.want);
    }

    function test_names_data() {
        return [
            {tag: "path", args: "/usr/bin/tar -cf a.tar b", want: "tar"},
            {tag: "sudo", args: "sudo -E pacman -Syu", want: "pacman"},
            {tag: "sudo as someone", args: "sudo -u ana make", want: "make"},
            {tag: "script", args: "/bin/bash ./sauvegarde.sh /mnt", want: "sauvegarde.sh"},
            {tag: "python", args: "python3 -u train.py", want: "train.py"},
            {tag: "python text", args: "python3 -c import time", want: "python3"},
            {tag: "recorded", args: "script -qefc make log", want: "make"},
            {tag: "recorded shell", args: "script log", want: "script"},
            {tag: "env", args: "env LANG=C make", want: "make"},
            {tag: "alone", args: "python3", want: "python3"},
            {tag: "tmux", args: "tmux: client", want: "tmux"},
            {tag: "empty", args: "", want: ""}
        ];
    }

    function test_names(data) {
        compare(TerminalJobs.nameOf(data.args), data.want);
    }

    function test_sentence() {
        compare(TerminalJobs.sentence(["a", "b"]), "a, b");
        compare(TerminalJobs.sentence(["a", "b", "c", "d"]), "a, b, c…");
    }
}
