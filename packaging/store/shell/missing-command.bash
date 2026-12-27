# The help for a command that is not there, in bash (docs/specs/grassland.md GL40): one line, from this computer, only for a person at a
# prompt of a Grassfield session, and never in the place of a handler that is there already. A script never reads this file. `dnf` typed by
# habit is answered with the same gesture here (GL41); nothing named dnf is in PATH, so a script that looks for it finds none.
# Installed as /usr/share/bash-completion/startup/grassland.bash, which bash-completion reads when a shell opens.
if [[ $- == *i* && ${GRASSFIELD_SESSION:-} == 1 && -x /usr/bin/grassland ]] && ! declare -F command_not_found_handle >/dev/null; then
    command_not_found_handle() {
        if [[ $1 == dnf ]]; then
            /usr/bin/grassland --as-dnf "${@:2}"
            return
        fi
        /usr/bin/grassland --missing-command "$1"
        [[ $? == 127 ]] || printf '%s: command not found\n' "$1" >&2
        return 127
    }
fi
