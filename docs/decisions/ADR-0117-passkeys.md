# ADR-0117: Passkeys for the browsers, kept by Grassfield

Status: Accepted (asked by the owner, Q-174) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way ·
Related: ADR-0019 (dev guard), ADR-0035 (system dialogs), ADR-0041 (the security process), ADR-0104 (backups) · **SECURITY REVIEW (R12) required**

## Context

A passkey signs a person in to a site with a key pair in place of a password: the site keeps the public half, and nothing it holds can be stolen and used. On Linux no part of
the system keeps passkeys for the browsers. Chromium and Firefox know two ways here: a security key they find as a HID device (FIDO2, CTAP 2), and an extension of a
password manager. There is no interface of the desktop for a third one. Our own browser's engine (Qt WebEngine) has no WebAuthn that an application can answer yet.

Ways looked at:

| Way | Why not, or why |
|---|---|
| An extension for each browser | It reads every page, it is installed browser by browser, and it goes through each one's store |
| Wait for a portal of the desktop | None that the browsers speak is in a release. When there is one, the keys and the consent below can answer it |
| `/dev/uhid` given to the person (a udev rule, a group) | Whoever has it can make any device: a keyboard that types. It would undo what the session forbids |
| **A virtual security key behind a small broker** | The browsers need nothing. The right to make a device stays with a program that can make this one only |

What was read in the sources: Chromium takes a hidraw device by its usage page and the size of its reports; Firefox reads its descriptor; libfido2 1.17 (ssh, pam_u2f) leaves
aside every device that is not on USB; systemd 263 (`60-fido-id.rules`, `70-uaccess.rules`) finds a FIDO device by its descriptor and gives its node to the person on the
screen, with no rule of ours.

## Decision

1. **Two programs and a window** (`apps/passkeys`). `grassfield-passkeys-broker` has the device and no key; `grassfield-passkeys` has the keys and no right; `grassfield-passkeys-window` shows the
   question. No dependency is added (OpenSSL, libsecret, Qt and systemd are there), and one directory under `apps/`.
2. **The broker** is a system service that systemd starts for one connection of `/run/grassfield-passkeys/broker.sock` and that ends with it.
   - It runs as a user made for the occasion, without a capability, a network, a file it can write or a device it can open. systemd opens `/dev/uhid` and hands it over.
   - It makes one device, always the same: the FIDO descriptor (usage page 0xF1D0, reports of 64 bytes in and out), one name, no vendor. The client gives none of it.
   - It passes reports of exactly 64 bytes, both ways. A packet of another size ends the link. Requests for feature reports get "no" from the broker.
   - A packet is bytes and nothing else. The kernel refuses one that carries a file descriptor (`AcceptFileDescriptors=no` on the socket, so before the broker runs; the broker asks it again for its connection): the
     broker would have to close it, which is work that a client chooses. Linux 6.16 and systemd 258 at least.
   - It reads from the kernel who the client is (`SO_PEERCRED`) and asks logind whether that person has the session on the screen, before it makes the device and before each
     packet. When that ends, or the client goes, the device goes. Never root, never the login screen's user.
   - One connection at a time for each person (`MaxConnectionsPerSource=1`, 16 in all): nobody takes the place of somebody else. There is still one device, as a broker ends at once for who is not on the screen.
   - The socket is systemd's and waits on every machine. Behind it nothing runs, and the `uhid` module is not loaded, until a client comes: the unit asks for the module (`modprobe@uhid.service`), where
     a file in `modules-load.d` would load it on every machine, passkeys off too.
3. **The security key** (`grassfield-passkeys --daemon`, a user unit) speaks CTAPHID and CTAP 2.0: `authenticatorGetInfo`, `MakeCredential`, `GetAssertion`, `Selection`, cancel and keepalive. Its CBOR reader is
   its own: canonical form only, four levels, bounded. **`FIDO_2_0` alone**, with `rk`, `up` and `uv`, no `clientPin`, no `pinUvAuthToken`: this side verifies the person, so no browser asks for a code. ES256 only.
   Attestation `none`. AAGUID `5fd49ce5-7179-4655-b655-069a52b43cf2`, drawn once: it names Grassfield, the same for everyone.
4. **Every passkey is one the site can ask for without naming it** (a resident key), whatever the browser asks: there is one kind to understand and to list.
5. **The keys are in the Vault** (the Secret Service), one item each: schema `org.grassfield.Passkey`, attributes `rpId`, `credential` and `user` (the identifier the site gave the account, encoded), label
   "site (account)". The private key and the names are in the secret. A key is read after the proof, for one signature, and its memory is wiped. Calls to the Vault are never cancelled: one may hold the question that
   unlocks it.
   - **"May be backed up" and "is backed up" are said from the first day and never change.** The Vault is a file of the home, which Grassfield's backups carry. A site may refuse a passkey whose
     first flag changes. What this costs: a person without backups has the same flags, and a site may then think that losing this computer does not lose the passkey.
   - **The counter of signatures is always 0**, which the standard allows. A copy of the Vault on a second computer would count on its own, and a site would take the lower count for a stolen key.
   - A new passkey for the same account of the same site takes the place of the older one, which goes once the new one is kept. One that the browser no longer waits for is removed.
6. **The consent, then the proof.** For each creation and each sign-in: our window says the site, the account (or the choice of one) and what for; then polkit asks for the person's password or fingerprint, in the sheet of the session
   (action `org.grassfield.passkeys.use`: `auth_self`, never kept, never for an inactive or remote session). "Verified" is said only after that. A machine whose rules let the action through without asking proves
   nothing, and is refused.
   - Nothing is signed when the session is locked (before the window, and again after the proof), when the window is closed, the proof refused, the time over, or when no agent can ask.
     Locked, nothing is looked for either: a site gets the same answer whether it has a passkey here or not.
   - One request at a time. After three questions in ten minutes that were not answered yes, the next one waits 10 s, then twice as long each time, two minutes at most.
     The Vault's unlocking prompt is one of these questions: it waits its turn as the window does, there is one at a time, and one refused or left counts. A sign-in whose Vault stays closed gets the
     silence of point 7: the person has read no site's name yet, so the site learns nothing from the no.
   - What a site says is text: plain, on one line, without invisible or turning characters, 64 characters. The domain is whole, in its ASCII form (punycode), so that a letter of another alphabet shows.
7. **What the browsers expect, found in their code.** A site that has no passkey here gets the silence of a key that nobody touches, so that the browser can offer the person's phone or another key ("no passkey" ends
   the whole request in Chromium). A refused request that comes back the same within two minutes gets "timed out" at once: Firefox would send it for ever. "Is this passkey here?", asked without the person, is answered from
   the attributes, without a signature.
8. **Off until the person turns it on**: `grassfield-passkeys --on` enables the user unit for this account; Passwords will have the switch. Off, there is no process, no device, no client of the broker. `--status`, `--list`,
   `--forget` and `--rename` answer in JSON and never print a key (`docs/specs/passkeys.md`).

## Threat model

What this protects against:

- **A site** gets a signature for its own domain only: the browser says which one, the window shows it, and each passkey is kept under its domain. It learns that this computer has a passkey only after the person has read it.
- **A program of the person that would make a device** gets a FIDO key and nothing else: neither a keyboard nor a mouse, and no descriptor of its own choice.
- **Another person of the computer** gets no device and reaches nobody's: the broker serves who is on the screen, and udev gives the node to the same person.
- **A person who comes to an open session** must know the password or have the finger, for each use.
- **A broker that is taken over** has a uhid descriptor and an unprivileged user in an empty place. It could then make another device: that is the worst it can do, and why it is 280 lines that read no length and no
  text from its client.

What it does not:

- **A program that runs as the person, with an open Vault, can read the private keys**, as every other secret there: the Secret Service does not tell the programs of a session apart. A passkey here is worth what
  the session is worth. A hardware key is stronger, and stays usable beside this one.
- **Every program of the person that has the hidraw node open reads all the answers**, as with any security key: which passkey a site uses, and the signature of a sign-in, which is good for one challenge of one site.
- **Whoever has a copy of the keyring's file can test which sites have a passkey here.** gnome-keyring encrypts the names and the keys, and leaves each attribute (`rpId`, `credential`, `user`) as a plain MD5 digest, so that it can
  search while it is locked. A name that one can guess, one can check. Backups that are not encrypted carry this file.
- **Such a program can also ask for a signature** for any domain, through the hidraw node: HID does not say which program writes. The window and the proof are what stands there, and a person who says yes to a question they did not
  cause gives a signature. It can talk to the broker too, and pose as the security key; it then has no key of ours.
- **The locked state is what the shell tells logind.** A program of the person could tell it something else; it still meets the proof, which the locked session cannot give.
- **Another person of the computer can delay a device that is not there yet.** Each person has a connection of their own, and is turned away at once when they are not on the screen; but systemd takes ten attempts in two seconds for
  everybody together, so that knocking costs little, and somebody who knocks without end makes the others wait their turn. A device that is there is not touched.
- **The window is no proof.** It informs, and runs as the person. What is proved is polkit's answer, asked from the system bus.

## Consequences

- Exception to Q-163, asked by the owner (Q-174). New: a system service (socket-activated, off the processor and the memory until used), a polkit action, a user unit, a test page.
- Sanaga has no passkeys yet: the engine must let an application answer WebAuthn. Then it can use the same keys and the same consent, without the device.
- An upgrade of the package stops the broker that runs, so that the new one serves two seconds later; a request on the screen then ends without an answer. A setting of the socket itself counts from the next start of the computer, and a new
  `grassfield-passkeys` from the next session, as every program of the session.
- `grassfield-passkeys --rename` reads and writes the whole secret, the key with it, as a Secret Service has no way to change one part. It is protected as the service is (no core file, its memory closed to the person's other programs), but for the
  swap, from which only systemd keeps the service.
- A passkey made here works on this computer. Keep another way to sign in to a site: the Passwords app must say so.
- **Not verified here**: the real chain (uhid, udev, Chromium, Firefox), which needs a machine with `/dev/uhid`: `docs/testing/passkeys.md`.
- No code was copied. python-fido2 (BSD) is used by the tests only, where it is installed.
