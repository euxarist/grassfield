# The words Tab completes after `grassland`, in bash (docs/specs/grassland.md GL42): grassland gives them, from this computer.
# Installed as /usr/share/bash-completion/completions/grassland.
_grassland() {
    mapfile -t COMPREPLY < <(grassland --complete "${COMP_WORDS[@]:1:COMP_CWORD}" 2>/dev/null)
    case ${COMP_WORDS[1]:-} in
        import | replay | export) ((${#COMPREPLY[@]})) || compopt -o default ;;
    esac
}
complete -F _grassland grassland
