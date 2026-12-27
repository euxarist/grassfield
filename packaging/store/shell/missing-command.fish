# The help for a command that is not there, in fish (docs/specs/grassland.md GL40): one line, from this computer, only for a person at a
# prompt of a Grassfield session. A function of the same name in the person's own settings wins.
# Installed as /usr/share/fish/vendor_conf.d/grassland.fish.
if status is-interactive; and test "$GRASSFIELD_SESSION" = 1; and test -x /usr/bin/grassland
    function fish_command_not_found
        /usr/bin/grassland --missing-command $argv[1]
    end
end
