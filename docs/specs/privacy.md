# Privacy spec: what Grassfield sends and keeps

Owner decision Q-153 (cahier des charges section 13), ADR-0109. The text for the person is `PRIVACY.md` (English) and `PRIVACY.fr.md`
(French), at the root of the repository; this page says what the code does to keep it true.

## Rules
- PV1. **One notice.** `PRIVACY.md` and `PRIVACY.fr.md` say the same thing. The package installs both in `/usr/share/doc/grassfield/`; Settings ›
  Privacy & Security › "What Grassfield Sends and Keeps" shows the one of the session's language (`PrivacyNoticeSheet.qml`); the website
  gives the same facts on its legal page.
- PV2. **It moves with the code.** A change that adds a request to a server, sends something more in one, or keeps something new on the disk
  updates both files, and their date, in the same pull request. No text there is a promise the code does not keep.
- PV3. **No request by default without a switch.** What runs without being asked for has a switch in Settings: the checks of Updates
  (`updates.automaticCheck`), the Store's screenshots (`store.screenshots`), album covers (`privacy.onlineArtwork`, below). The one exception is
  the group of a staged release (ADR-0050), which the notice names.
- PV4. **Album covers** (`privacy.onlineArtwork`, on by default; Settings › Privacy & Security › "Album covers from the Internet"): a media
  player may name its cover by an https address. On, the shell gets it from that site (`ThemeIcons.artSource`, `shell/services/image-copy.py`).
  Off, no such address is asked for, and none already fetched shows; a cover that is a file on this computer still does. It covers every place
  that shows Now Playing (the menu bar, Quick Settings, the widget).
- PV5. **A phone's words stay on the phone.** A notification that names the device it comes from (`x-kde-origin-name`, set by Grassfield
  Connect) is written to the history without its title, text and action labels, whatever the previews of its app
  (`docs/specs/notifications.md`, `History.serialize`). The Feed shows its words until the session ends; at the next login it shows the app,
  the phone and a generic line. A file of an earlier version that holds such words gives none back and is rewritten without them at the
  next login.
- PV6. **The Passwords app keeps no copy and asks nobody.** It has no network code: no icon of a site, no query to a list of leaked passwords. What it finds easy to
  guess or used twice stays in its memory. The passwords stay in the Vault; the two files that hold some in clear, an import and an export, are the person's, and the
  app says so (`docs/specs/passwords.md`, ADR-0114). Between devices, off at first: an encrypted file where the person puts it, which their own programs carry. The app's state holds the places of the file and of the copies beside it, identifiers and dates (`sync.json`), and
  the encrypted file as it was before its last change (`previous.kdbx`); both go when it is turned off (ADR-0120). The app puts the keys of the one-time codes in the Vault
  and in no file: neither one of its own, nor an export, nor the one between devices. The person's backups of the home folder hold the keyring as it is, with these keys as with the passwords: encrypted with its password, or in clear when it has none, as Omarchy's default one (ADR-0035). What a key came from is the person's and still holds it, and the app says so: it offers to move a picture that was chosen, or the file of an import, to the Trash; a picture that was pasted stays in the
  clipboard and in its history (ADR-0121).
- PV7. **Agenda** (`docs/specs/agenda.md`): nothing without an account. Of an event, only what the notice names is kept: a description or another person's
  address read from a server is dropped before anything is written (`apps/agenda/src/ical.cpp` `reduce`). A password goes to the server the person typed
  and to no other.
- PV8. **Tasks and the day in short** (`docs/specs/tasks.md`, `docs/specs/day.md`): files of the person's alone. `day.json` holds no title. The text of the day goes to the model of this computer only at the
  press of Sum Up, in the view that shows it whole (ADR-0116).
- PV9. **A passkey is in the Vault and nowhere else** (`docs/specs/passkeys.md`, PK19 to PK21). Its private key is never printed, logged, passed to another program or
  shown. The journal has no site and no account: only that the Vault or the window failed, and why. What a site learns besides the public key and the signatures is the AAGUID, the same for everyone.

- PV10. **Wireless Display** (`docs/specs/wireless-display.md`): the search asks the network only while its panel shows the list, and the picture goes to the receiver chosen in it, from the click to Disconnect, with all the sound of the computer when it speaks Google Cast. The shell keeps no name of
  a receiver. The codes of the AirPlay receivers paired are kept by the program that speaks to them.
- PV11. **The phone as a camera** (`docs/specs/phone-camera.md`, ADR-0119): the pictures of the camera go to the apps of this computer and are written nowhere. A document goes to Downloads because the person sends it, and a photo without what the phone wrote beside
  the picture. The address and its code are in no log. Nothing listens while it is not used.

- PV12. **José** (`docs/specs/jose.md`, ADR-0123). What may go where is one table (`shell/search/Models.js`), and a kind of text nobody named goes nowhere. Nothing goes to a service without a press on that service in the session, and a text the
  person did not type only after it was shown whole. Memos, messages and notifications go only to Ollama on this computer; so does a text read while Memos or Messages is in front, and the same text seen again. The conversation is in memory, with the
  passages that went with it, until New Conversation or the end of the session. Nothing is read, neither a selection nor a file, while the screen is locked, under a password sheet, or over a password manager that is known. No word of a question, an answer
  or a given text is in the journal or in the arguments of a process.

## Known limits
- Where a selected text comes from is not known: one selected in Memos or Messages, then seen for the first time over another app, can go to a service once it was shown whole (`docs/specs/jose.md` section 7). A dictation tool other than Voxtype or Hex may
  still write what it heard once José's panel is gone (section 6). The notice says both.
- The words typed after "Ask" go to the company the person chose, whose rules apply (`docs/specs/ask-services.md`).
- Agent Usage runs Omarchy's own program, which reads the sign-ins of the AI tools on this computer (`docs/specs/menubar.md`; owner decision Q-157).
  The notice says so.
- A history of an earlier version that cannot be read is set aside whole (`notifications.json.corrupt-…`), with the words it held.
- What Cloudflare records in front of `packages.grassfield.site` is set in the project's account there, not in this repository.

## Tests
`tests/unit/tst_settingsprivacy.qml` (the switch, the row), `tests/unit/tst_settingsstorage.qml` (the notice in the session's language),
`tests/unit/tst_notifhistory.qml` (a phone's text is never written), `tests/shell/settings_vectors`, `tests/shell/settings_apply.sh` (the key),
`tests/security/theme_icon_files.sh` (part 6: no request while the switch is off), `tests/integration/agenda.sh` (no password, secret address or word
of others in what the agenda keeps; no password to another server),
`tests/integration/passkeys.sh` (no private key outside the Vault),
`tests/unit/tst_models.qml` (José's table), `tests/shell/jose_panel` (no service without a press on it), `tests/shell/jose_apps.sh` and `jose_key.sh` (whose a text is, a password, the microphone), `tests/shell/jose_affairs.sh` (their memos and messages).
