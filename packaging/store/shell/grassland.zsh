# The help for a command that is not there, in zsh (docs/specs/grassland.md GL40): one line, from this computer, only in a Grassfield
# session. `dnf` typed by habit is answered with the same gesture here (GL41). zsh reads no such file by itself: `grassland help zsh` gives the line to add to ~/.zshrc.
# Installed as /usr/share/grassfield/store/grassland.zsh.
if [[ -o interactive && ${GRASSFIELD_SESSION:-} == 1 && -x /usr/bin/grassland ]] && (( ! ${+functions[command_not_found_handler]} )); then
    command_not_found_handler() {
        if [[ $1 == dnf ]]; then
            /usr/bin/grassland --as-dnf "${@[2,-1]}"
            return
        fi
        /usr/bin/grassland --missing-command "$1"
        return 127
    }
fi
