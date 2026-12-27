# The words Tab completes after `grassland`, in bash (docs/specs/grassland.md GL42): grassland gives them, from this computer.
# Installed as /usr/share/bash-completion/completions/grassland.
_grassland() {
    local -a words=("${COMP_WORDS[@]:1:COMP_CWORD}")
    local i
    words=("${words[@]//[\\\"\']/}") # as they are typed, "Google\ Me": without what quotes them
    mapfile -t COMPREPLY < <(grassland --complete "${words[@]}" 2>/dev/null)
    # bash puts them on the line as they are, and a web app's name is what a site or a person chose: "Google Meet", "$(…)".
    for i in "${!COMPREPLY[@]}"; do printf -v "COMPREPLY[i]" %q "${COMPREPLY[i]}"; done
    case ${COMP_WORDS[1]:-} in
        import | replay | export) ((${#COMPREPLY[@]})) || compopt -o default ;;
    esac
}
complete -F _grassland grassland
