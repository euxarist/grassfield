# The words Tab completes after `grassland`, in fish (docs/specs/grassland.md GL42): grassland gives them, from this computer.
# Installed as /usr/share/fish/vendor_completions.d/grassland.fish.
function __grassland_words
    set -l words (commandline -opc)
    set -e words[1]
    grassland --complete $words (commandline -ct) 2>/dev/null
end
complete -c grassland -f -a '(__grassland_words)'
complete -c grassland -n '__fish_seen_subcommand_from import replay export' -F
