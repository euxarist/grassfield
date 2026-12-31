# Grassfield boot theme (ADR-0042), owner-run

Everything below is run by the owner (the install script runs the same steps, with the same revert, unless
`--without-login-themes`). The package `grassfield-login-themes` only installs the boot theme; it changes nothing on screen
until you run the commands here, and each one has its revert. Read the whole page once before starting, and keep it open on a
phone or another machine for the reboot.

- `/usr/share/plymouth/themes/grassfield/`: the boot screen, the Grassfield mark on the green ground with Plymouth's own
  disk-password prompt (Plymouth's `two-step` module, no script). **Esc switches to the text view at any time.**

The login screen is not a theme any more: it is Grassfield's greetd greeter, installed with `grassfield-desktop`
(ADR-0071; the SDDM theme was withdrawn by owner decision Q-30, ADR-0071 A-13). The boot theme is what you see at every start,
around the disk password.

## 0. Before you start

1. A snapshot, as for the session test: [real-session.md](real-session.md), section 2.
2. Know the ways back (they do not depend on these themes):
   - login: Ctrl+Alt+F3 gives a text console where you can log in and run the revert commands;
   - boot: Esc at the disk-password screen gives Plymouth's text prompt; Limine's menu still lists Omarchy's snapshots.
3. Build the packages as in real-session.md (the same `makepkg` run builds `grassfield-login-themes`), then:
   ```bash
   sudo pacman -U grassfield-login-themes-*.pkg.tar.zst
   ```
   Nothing changes on screen yet.

## 1. The login screen

Nothing to do here: Grassfield's login screen comes with `grassfield-desktop` on greetd (ADR-0071). The SDDM theme this section
described was withdrawn (owner decision Q-30, ADR-0071 A-13). If an earlier version left `/etc/sddm.conf.d/zz-grassfield-theme.conf`
behind, delete it (`sudo rm /etc/sddm.conf.d/zz-grassfield-theme.conf`); `grassfield-install.sh --uninstall` removes it too.

## 2. The boot theme (Plymouth)

**Omarchy 4.6 draws the start screen with its own splash**, which takes Plymouth's place in the boot image (the hook `omarchy-splash` of
`/etc/mkinitcpio.conf.d/00-omarchy-hooks.conf`, used when sway, seatd and Quickshell are installed). A Plymouth theme then shows only while the
computer shuts down or restarts, and step 2's rebuild changes nothing. The installation script checks it and leaves such a computer as it is.

1. See the current theme and Omarchy's way of applying one:
   ```bash
   plymouth-set-default-theme
   grep -rln 'plymouth-set-default-theme' /usr/share/omarchy ~/.local/share/omarchy 2>/dev/null
   ```
   Open the script that comes back (Omarchy's Plymouth refresh) and note the command it runs after
   `plymouth-set-default-theme` to rebuild the boot image (VERIFY: on Limine installs it is expected to be
   `sudo omarchy-boot-rebuild` where it exists, else `sudo limine-mkinitcpio`, else `sudo mkinitcpio -P`). Use exactly that command below, written here as
   `<rebuild>`.
2. Make Grassfield's the boot theme:
   ```bash
   sudo plymouth-set-default-theme grassfield
   sudo <rebuild>
   ```
3. **The first boot with it is a test** (do it now, on AC power):
   - restart; at the disk-password screen you should see the mark on the green ground and a password field;
   - press **Esc**: Plymouth's text view appears; type the disk password there and press Return. This proves the text prompt
     works with this theme installed;
   - restart again and type the password in the graphical field this time.
   If at any boot the screen shows no field: press Esc; if nothing appears, wait (the disk password is also asked on the
   console when Plymouth is not running). If still nothing, start without Plymouth, which does not depend on any theme:
   in Limine's menu, select the entry, open its editor (VERIFY the key on this Limine version, usually `E`), add
   `plymouth.enable=0` to the kernel command line (or remove `splash`), and boot it (usually F10): the disk password is
   asked on the console. Once in, revert below. A Limine snapshot entry may use the same boot image and so the same theme
   (VERIFY), so prefer the command-line edit.
4. The prompt's text is in Grassfield Sans: Plymouth's hook copies the font that the theme names (`Font=`) into the boot image. Were it
   missing, the hook would take the system's default; the field, its dots and the lock are images and do not depend on it.

Revert (the theme you saw in step 1, normally `omarchy`):
```bash
sudo plymouth-set-default-theme omarchy
sudo <rebuild>
```

## 3. Removing the package

Revert the boot theme first (section 2, restart once), then:
```bash
sudo pacman -Rns grassfield-login-themes
```
Removing it before reverting leaves Plymouth pointing at a missing theme: Plymouth is expected to use its text view (VERIFY), so
the computer still starts, but revert first.

## What was checked before this reached you

- `tests/ci/login_themes.py`: the boot theme is Plymouth's `two-step` module (no script) with images; the package installs files
  and activates nothing; no SDDM theme is shipped.
- **NOT VERIFIED** (needs this machine): the boot theme with the disk password, Esc to the text prompt, the
  font, the revert.
