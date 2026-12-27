# The help for a command that is not there, in fish (docs/specs/grassland.md GL40): one line, from this computer, only for a person at a
# prompt of a Grassfield session. Only fish's own function gives way: one the person or another package wrote stays, wherever it is.
# `dnf` typed by habit is answered with the same gesture here (GL41).
# Installed as /usr/share/fish/vendor_conf.d/grassland.fish.
if status is-interactive; and test "$GRASSFIELD_SESSION" = 1; and test -x /usr/bin/grassland
    # Where the present one is, or would be read from: "embedded:…" or fish's own folder.
    set -l there (functions --details fish_command_not_found 2>/dev/null)
    if string match -q -- 'embedded:*' $there; or string match -q -- "$__fish_data_dir/functions/*" $there; or test "$there" = n/a
        function fish_command_not_found
            if test "$argv[1]" = dnf
                /usr/bin/grassland --as-dnf $argv[2..-1]
            else
                /usr/bin/grassland --missing-command $argv[1]
            end
        end
    end
end
