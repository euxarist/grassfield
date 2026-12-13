#!/usr/bin/env bash
# Settings > Users (owner decision Q-59, ADR-0077) in the nested session, light then dark: the list, an account's sheet, Add
# Account… and Remove Account…'s confirmation. The accounts are canned for the Settings app only, never the machine's, through the
# dev plumbing GRASSFIELD_ACCOUNTS_FIXTURE (ADR-0019: in a dev session Settings answers `accounts.state` from that file instead of
# AccountsService, which Omarchy 4.6 does not even install). A dev session changes no account: SystemService and the Backend
# refuse every account.* action, and nothing here presses a confirming button.
# Checks (the accessibility tree, tests/visual/a11y-lib.sh): the sidebar row, the rows of the list, the sheet of the account in
# use (Remove Account… dimmed), Add Account…'s fields, the removal sheet's two choices.
# Captures: $VS_SHOTS/flow-users-{list,account,password,add,remove}-{light,dark}.<lang>.png, at the session's scale.
# Run (bare command; starts a nested session when none is up; a session already up keeps its own scale):
#   GRASSFIELD_REF_SCALE=1|1.25 tests/visual/users-pane.sh [en|fr]
export VISUAL_LANG=${1:-${VISUAL_LANG:-en}}
export GRASSFIELD_REF_SCALE=${GRASSFIELD_REF_SCALE:-1.25}
source "$(dirname "$0")/flow-lib.sh"
source "$(dirname "$0")/a11y-lib.sh"
fl_start users light
trap 'a11y_stop; fl_cleanup' EXIT
a11y_start || { echo "FAIL: no accessibility bus on the nested private bus (see $VS_STATE/a11y-launcher.log)"; exit 1; }

bin=$VS_DEV/build/grassfield-settings
[[ -x $bin ]] || { echo "FAIL: $bin missing (run apps/settings/build-direct.sh)"; exit 1; }
class='^org\.grassfield\.Settings$'
scale=$("$VS_ROOT/scripts/nestctl" monitors -j | jq -r --arg n "$VS_OUTPUT" '.[] | select(.name == $n) | .scale')
fl_note "output scale: $scale"

# The words the checks look for, in the language under test.
if [[ $VISUAL_LANG == fr ]]; then
  w_users='Utilisateurs' w_add='Ajouter un compte…' w_remove='Supprimer le compte…' w_done='OK' w_cancel='Annuler'
  w_full='Nom complet' w_keep='Garder le dossier personnel' w_erase='Effacer le dossier personnel'
  w_pw='^Modifier le mot de passe du compte' w_change='Modifier le mot de passe'
else
  w_users='Users' w_add='Add Account…' w_remove='Remove Account…' w_done='Done' w_cancel='Cancel'
  w_full='Full name' w_keep='Keep the home folder' w_erase='Erase the home folder'
  w_pw='^Change the password of ' w_change='Change Password'
fi

# Three people: the one in use (an administrator), a standard account, one logged in elsewhere; no picture (the initials).
fixture=$VS_STATE/accounts.json
cat >"$fixture" <<'EOF'
{"self":1000,"admins":1,"signedInKnown":true,"accounts":[
 {"uid":1000,"name":"alex","fullName":"Alex Morgan","admin":true,"picture":"","self":true,"signedIn":true,"locked":false,"homed":false},
 {"uid":1001,"name":"elise","fullName":"Élise Martin","admin":false,"picture":"","self":false,"signedIn":false,"locked":false,"homed":false},
 {"uid":1002,"name":"sam","fullName":"","admin":false,"picture":"","self":false,"signedIn":true,"locked":false,"homed":false}]}
EOF
settings_pid() { fl_clients "$class" | head -n 1 | cut -f1; }
no_settings() { [[ -z $(fl_clients "$class") ]]; }

for look in light dark; do
  vs_ipc controlcenter appearance "$look" >/dev/null
  vs_sleep 1
  vs_spawn env GRASSFIELD_ACCOUNTS_FIXTURE="$fixture" QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1 "$bin" --section=users
  fl_check_wait "Settings opens ($look)" 30 fl_has_window "$class"
  pid=$(settings_pid)
  fl_check "the sidebar lists $w_users" a11y_find "$pid" 'list item' "^$w_users\$" --wait 15
  fl_check "the list: the account in use first" a11y_find "$pid" '(push )?button' '^Alex Morgan, ' --wait 10
  fl_check "... a standard account" a11y_find "$pid" '(push )?button' '^Élise Martin, ' --wait 5
  fl_check "... an account without a full name by its login name" a11y_find "$pid" '(push )?button' '^sam, ' --wait 5
  fl_check "... and $w_add" a11y_find "$pid" '(push )?button' "^$w_add\$" --state sensitive --wait 5
  vs_sleep 1.5
  fl_shot "list-$look" >/dev/null
  # The account in use: its sheet, Remove Account… dimmed.
  fl_check "the account in use opens its sheet" a11y_find "$pid" '(push )?button' '^Alex Morgan, ' --press --wait 5
  dimmed() { ! a11y_find "$pid" '(push )?button' "^$w_remove\$" --state sensitive --wait 2 >/dev/null; }
  fl_check "... $w_remove is there" a11y_find "$pid" '(push )?button' "^$w_remove\$" --wait 5
  fl_check "... and dimmed" dimmed
  vs_sleep 1.2
  fl_shot "account-$look" >/dev/null
  # One's own password (owner decision of 2026-12-13): the current password first, no administrator (nothing is typed).
  fl_check "Change Password… of the account in use opens its sheet" a11y_find "$pid" '(push )?button' "$w_pw" --press --wait 5
  # Its fields are password fields (the accessibility tree of this run does not list them: their captures show them); its
  # confirming button waits for the current password and the new one twice.
  pw_dimmed() { ! a11y_find "$pid" '(push )?button' "^$w_change\$" --state sensitive --wait 2 >/dev/null; }
  fl_check "... whose $w_change is there" a11y_find "$pid" '(push )?button' "^$w_change\$" --wait 5
  fl_check "... and dimmed until the passwords are typed" pw_dimmed
  vs_sleep 1.2
  fl_shot "password-$look" >/dev/null
  fl_check "$w_cancel closes it" a11y_find "$pid" '(push )?button' "^$w_cancel\$" --press --wait 5
  vs_sleep 0.8
  # Add Account…: its fields (nothing is typed, nothing is created).
  fl_check "$w_add opens its sheet" a11y_find "$pid" '(push )?button' "^$w_add\$" --press --wait 5
  fl_check "... with the full name's field" a11y_find "$pid" '(text|entry)' "^$w_full\$" --wait 5
  vs_sleep 1.2
  fl_shot "add-$look" >/dev/null
  fl_check "$w_cancel closes it" a11y_find "$pid" '(push )?button' "^$w_cancel\$" --press --wait 5
  vs_sleep 0.8
  # Remove Account… of a standard account that is not logged in: the confirmation and its two choices (cancelled).
  fl_check "a standard account opens its sheet" a11y_find "$pid" '(push )?button' '^Élise Martin, ' --press --wait 5
  fl_check "... $w_remove can be pressed" a11y_find "$pid" '(push )?button' "^$w_remove\$" --state sensitive --press --wait 5
  fl_check "the confirmation keeps the home folder by default" a11y_find "$pid" 'radio button' "^$w_keep\$" --state checked --wait 5
  fl_check "... or erases it" a11y_find "$pid" 'radio button' "^$w_erase\$" --wait 5
  vs_sleep 1.2
  fl_shot "remove-$look" >/dev/null
  fl_check "$w_cancel closes it, nothing removed" a11y_find "$pid" '(push )?button' "^$w_cancel\$" --press --wait 5
  fl_close_windows "$class"
  fl_check_wait "the Settings window is closed" 10 no_settings
done
fl_done
