#!/usr/bin/env bash
# The KeePass file of Grassfield Passwords (apps/passwords/src/kdbx.cpp; ADR-0120) and the programs that others read it with, both ways: KeePassXC
# (keepassxc-cli) and pykeepass. Every file and password is made here, in a scratch folder.
#  1 a file of ours opens in the other program, with each field as it was written
#  2 a file of the other program is read here: accents, signs of XML, several groups, a field and an attachment of its own
#  3 the same file written again by us still has all of that in the other program, with our entry, our change and the version it replaced
#  4 the ciphers and the functions of the key that the other program offers
#  5 what is deleted here is not in the file for the other program, which finds the deletion and its date. (What it does with that when it merges two files
#    is its own affair: KeePassXC deletes nothing then, in the mode it begins with.)
# Needs keepassxc-cli or python3 with pykeepass, and the gtest headers; what is not installed is skipped.
#
#   tests/integration/passwords_kdbx.sh
set -uo pipefail
umask 077
export LC_ALL=C.UTF-8 QT_QPA_PLATFORM=offscreen
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
xc=0 py=0
command -v keepassxc-cli >/dev/null && xc=1
python3 -I -c 'import pykeepass' 2>/dev/null && py=1
((xc || py)) || { echo "SKIP: passwords_kdbx: neither keepassxc-cli nor pykeepass"; exit 0; }
[[ -f /usr/include/gtest/gtest.h ]] || { echo "SKIP: passwords_kdbx: gtest not installed"; exit 0; }
bin=${GRASSFIELD_PASSWORDS_TESTS:-$root/.dev/build/passwords-unit-tests}
if [[ -z ${GRASSFIELD_PASSWORDS_TESTS:-} ]]; then
  "$root/apps/passwords/build-direct.sh" --tests >/dev/null || { echo "FAIL: passwords_kdbx: the tests do not build"; exit 1; }
fi

scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
export HOME=$scratch XDG_CONFIG_HOME=$scratch/config XDG_CACHE_HOME=$scratch/cache
failed=0
ok() { if "${@:2}"; then echo "PASS: $1"; else echo "FAIL: $1"; failed=1; fi; }
word='a long phrase ☀ & <signs>'
# ours IN [OUT]: the entries as we read them ("ENTRY title|user|password|address|notes|usable|versions"), and the file as we write it.
ours() { GF_KDBX=$1 GF_KDBX_OUT=${2:-} GF_KDBX_PASSWORD=$word timeout 60 "$bin" --gtest_brief=1 --gtest_filter=OtherPrograms.AFileOfAnother; }
make_ours() { GF_KDBX_MAKE=1 GF_KDBX=new GF_KDBX_OUT=$1 GF_KDBX_PASSWORD=$word timeout 60 "$bin" --gtest_brief=1 --gtest_filter=OtherPrograms.AFileOfAnother; }
has() { grep -qxF -- "$2" <<<"$1"; }

make_ours "$scratch/ours.kdbx" >"$scratch/log" || { cat "$scratch/log"; echo "FAIL: passwords_kdbx: no file of ours"; exit 1; }
added='ENTRY added.example|élodie|of ours & <ours> ☀|https://added.example||1|0'

if ((xc)); then
  cli() { local command=$1; shift; keepassxc-cli "$command" -q "$@"; }
  show() { cli show -s -a "$3" "$1" "$2" <<<"$word"; }
  echo "$(keepassxc-cli --version | head -1) (KeePassXC)"
  ok "KeePassXC opens a file of ours" test "$(show "$scratch/ours.kdbx" added.example Password)" = 'of ours & <ours> ☀'
  ok "with its user name and its address" test "$(show "$scratch/ours.kdbx" added.example UserName) $(show "$scratch/ours.kdbx" added.example URL)" = 'élodie https://added.example'
  ok "and finds the group it knows" grep -qx "added.example" <<<"$(cli ls "$scratch/ours.kdbx" <<<"$word")"

  # Its command line begins with KDBX 3.1, which is refused here; an entry in the recycle bin, whose former group only 4.1 can hold, makes it write that.
  file=$scratch/xc.kdbx
  {
    keepassxc-cli db-create -q -p -t 200 "$file" <<<"$word"$'\n'"$word"
    cli mkdir "$file" /Bank <<<"$word"
    cli add -u anaïs -p --url https://changed.example --notes 'a note' "$file" changed.example <<<"$word"$'\n''first & <one>'
    cli add -u bob -p --url https://bank.example/login "$file" /Bank/bank.example <<<"$word"$'\n''"quoted" €'
    printf 'the bytes of a file\0\1\2' >"$scratch/attached"
    cli attachment-import "$file" /Bank/bank.example "paper.bin" "$scratch/attached" <<<"$word"
    cli add -u gone -p --url https://gone.example "$file" gone.example <<<"$word"$'\n''x'
    cli rm "$file" gone.example <<<"$word"
  } >"$scratch/log" 2>&1 || { cat "$scratch/log"; echo "FAIL: passwords_kdbx: KeePassXC made no file"; failed=1; }
  keepassxc-cli db-create -q -p -t 200 "$scratch/old.kdbx" <<<"$word"$'\n'"$word" >/dev/null 2>&1
  # (2: kdbx::Error::Older, which the test prints)
  ok "a file of the older form is refused as such" grep -qx 2 <<<"$(ours "$scratch/old.kdbx" 2>&1)"
  read_=$(ours "$file" "$scratch/xc2.kdbx")
  ok "a file of KeePassXC is read" has "$read_" 'ENTRY changed.example|anaïs|first & <one>|https://changed.example|a note|1|0'
  ok "with an entry of a group" has "$read_" 'ENTRY bank.example|bob|"quoted" €|https://bank.example/login||1|1'
  ok "and the recycle bin is not of use" has "$read_" 'ENTRY gone.example|gone|x|https://gone.example||0|0'
  ok "written by us: our entry is there" test "$(show "$scratch/xc2.kdbx" added.example Password)" = 'of ours & <ours> ☀'
  ok "our change" test "$(show "$scratch/xc2.kdbx" changed.example Password)" = 'changed by us'
  ok "its note" test "$(show "$scratch/xc2.kdbx" changed.example Notes)" = 'a note'
  ok "its entry in a group" test "$(show "$scratch/xc2.kdbx" /Bank/bank.example Password)" = '"quoted" €'
  cli attachment-export "$scratch/xc2.kdbx" /Bank/bank.example paper.bin "$scratch/back" <<<"$word" >/dev/null 2>&1
  ok "its attachment" cmp -s "$scratch/attached" "$scratch/back"
  ok "and the version that was replaced" grep -q 'first &amp; &lt;one&gt;' <<<"$(keepassxc-cli export -q -f xml "$scratch/xc2.kdbx" <<<"$word")"
  ok "KeePassXC writes it again, and it is read here" bash -c 'keepassxc-cli edit -q -p "$1" added.example <<<"$2"$'"'\n'"'"theirs"' _ "$scratch/xc2.kdbx" "$word"
  ok "with the change of the other program" grep -qF 'ENTRY added.example|élodie|theirs|' <<<"$(ours "$scratch/xc2.kdbx")"
  GF_KDBX_DELETE=added.example ours "$scratch/xc2.kdbx" "$scratch/less.kdbx" >/dev/null
  ok "one that is deleted here is not there, and the others are" bash -c '! grep -qx added.example <<<"$1" && grep -qx changed.example <<<"$1"' _ "$(cli ls "$scratch/less.kdbx" <<<"$word")"
  deletion() { cli export -f xml "$1" <<<"$word" | python3 -I -c '
import base64, sys, xml.etree.ElementTree as xml
when = lambda text: int.from_bytes(base64.b64decode(text), "little")
top = xml.parse(sys.stdin).getroot()
if sys.argv[1] == "of":
    entry = next(e for e in top.iter("Entry") if any(s.findtext("Key") == "Title" and s.findtext("Value") == sys.argv[2] for s in e.findall("String")))
    print(entry.findtext("UUID"), max(when(entry.findtext("Times/LastModificationTime")), when(entry.findtext("Times/LocationChanged"))) + 1)
else:
    print(*(f"{one.findtext(sys.argv[3])} {when(one.findtext(sys.argv[2]))}" for one in top.iter("DeletedObject")), sep="\n")' "${@:2}"; }
  known=$(deletion "$scratch/xc2.kdbx" of added.example)
  ok "with its deletion, dated just after what it was" grep -qxF -- "${known:-nothing was read}" <<<"$(deletion "$scratch/less.kdbx" list DeletionTime UUID)"
else
  echo "SKIP: passwords_kdbx: no keepassxc-cli"
fi

if ((py)); then
  cat >"$scratch/other.py" <<'PY'
import sys
import pykeepass
from pykeepass import PyKeePass

command, path, word = sys.argv[1], sys.argv[2], sys.stdin.read().rstrip("\n")
if command == "make":
    kp = pykeepass.create_database(path, password=word)
    kp.database_name = "Théirs"
    group = kp.add_group(kp.root_group, "Banque & Cie")
    entry = kp.add_entry(kp.root_group, "changed.example", "anaïs", "first & <one>", url="https://changed.example", notes="two\nlines", tags=["a", "b"])
    entry.set_custom_property("A field <of> its own", "hidden & kept", protect=True)
    entry.set_custom_property("Plain", "  spaces  ")
    other = kp.add_entry(group, "bank.example", "bob", "\"quoted\" €", url="https://bank.example/login")
    other.add_attachment(kp.add_binary(b"the bytes of a file\0\1\2", protected=False), "paper.bin")
    other.expires = True
    other.save_history()
    kp.save()
else:
    kp = PyKeePass(path, password=word)
    by = {entry.title: entry for entry in kp.entries}
    if command == "ours":
        e = by["added.example"]
        assert (e.username, e.password, e.url) == ("élodie", "of ours & <ours> ☀", "https://added.example"), e
    else:
        assert set(by) == {"added.example", "changed.example", "bank.example"}, by
        e = by["changed.example"]
        assert e.password == "changed by us" and e.notes == "two\nlines" and set(e.tags) == {"a", "b"}, e
        assert e.custom_properties == {"A field <of> its own": "hidden & kept", "Plain": "  spaces  "}, e.custom_properties
        assert e.is_custom_property_protected("A field <of> its own")
        assert [old.password for old in e.history] == ["first & <one>"], e.history
        b = by["bank.example"]
        assert b.password == "\"quoted\" €" and b.group.name == "Banque & Cie" and b.expires and len(b.history) == 1, b
        assert [(a.filename, a.data) for a in b.attachments] == [("paper.bin", b"the bytes of a file\0\1\2")], b.attachments
        assert kp.database_name == "Théirs", kp.database_name
PY
  other() { python3 -I "$scratch/other.py" "$1" "$2" <<<"$word"; }
  ok "pykeepass opens a file of ours" other ours "$scratch/ours.kdbx"
  ok "pykeepass makes a file" other make "$scratch/py.kdbx"
  read_=$(ours "$scratch/py.kdbx" "$scratch/py2.kdbx")
  ok "it is read" has "$read_" 'ENTRY changed.example|anaïs|first & <one>|https://changed.example|two~lines|1|0'
  ok "with an entry of a group" has "$read_" 'ENTRY bank.example|bob|"quoted" €|https://bank.example/login||1|1'
  ok "written by us, nothing of it is lost" other check "$scratch/py2.kdbx"
else
  echo "SKIP: passwords_kdbx: no pykeepass"
fi
exit "$failed"
