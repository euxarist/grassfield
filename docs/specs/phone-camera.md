# Phone camera spec: the phone as a webcam and a scanner

Owner decision Q-174 (cahier des charges § 6.24); decision record: `docs/decisions/ADR-0119-phone-camera.md`. In the interface: "Use My Phone as a Camera", "Scan with My Phone". Code: `apps/phone-camera/` (`grassfield-phone-camera` and
its page), the shell (`shell/services/PhoneCamera.qml`, `PhoneCameraLogic.js`, `shell/overlay/PhoneCameraPanel.qml`), Settings › Connect.

**R12:** a port open to the local network and pictures from outside need the dedicated security review before release.

## Rules
- PC1. **Any phone with a browser**, iPhone included, with nothing to install. A phone or a tablet that is paired in Connect, here, and allowed to have files, can be given the page by a button instead of the code.
- PC2. **Nothing listens while it is not used.** The program runs from the person's request to its end. The shell holds its standard input: closed, or anything said on it, ends the program. The lock of the session ends it, and it is not started while the session is
  locked.
- PC3. **The local network only**: HTTPS on the private and link-local IPv4 addresses (10/8, 172.16/12, 192.168/16, 169.254/16) of the physical network cards and of the one in use, four at most; never on every address. The port is the
  highest free one from 1764 down to 1740, in the range that Connect opens in the firewall (`docs/specs/connect.md`).
- PC4. **Who gets in.** The address holds 192 bits of the system's randomness. A request without them gets an empty 404 and the connection ends. The first phone that joins gets a session word of the same length, which each of its requests carries; from then on
  a connection from another address is closed before it is greeted. The code works for 5 minutes and for one phone, and nothing keeps it.
- PC5. **What the phone will say is said first.** Its browser does not know this certificate, and warns once. The panel says it in the words of the iPhone and of Android, says to do it on a network one trusts, and why.
- PC6. **The camera's pictures are never written to a file.** They are read, shown to the apps, and forgotten.
- PC7. **A document goes to Downloads**, under a name of ours ("Scan 2026-12-30 09.05.07.pdf"), never over a file. A photo is made again from what was read of it: what the phone wrote beside the picture, such as the place, is not in the file. A notice says that it is
  there, and shows it.
- PC8. **What is on can be seen and stopped**: In Progress shows the camera glyph in the menu bar with Stop, whenever the program runs without its panel or with a phone.
- PC9. **The panel tells the truth about the apps**: which name they show, and, without the kernel's module, that most browsers will not see the camera, with the command that changes it.
- PC10. Straightening and cropping a page is out of scope: nothing installed does it. The page says to use the phone's own scanner and to choose its file.

## The panel

"Use My Phone as a Camera" and "Scan with My Phone" in Search, and Settings › Connect › "Your Phone’s Camera" (which asks the shell: `phonecamera open camera|documents`).

| The program is | The panel shows |
|---|---|
| about to start | the busy arc |
| kept back by the firewall | what is closed, and "Open Connect Settings" (nothing was started) |
| waiting | the code, three steps, the buttons of the paired phones, "Another Network" when there are several addresses, what the apps will see, and the beginning of the certificate's fingerprint |
| with a phone | what the phone does: the camera is on and under which name; no picture comes; pages received; files saved |
| over | why, and "New Code" |

- Closed before a phone came, the panel ends the program; when the page was sent to a paired phone, it waits for it. With a phone, it goes on.
- Whether the firewall lets the phone in: `grassfield-connect-set`, which reads ufw's rules. It does not read them while Connect's engine is not installed: then ufw being on (`/etc/ufw/ufw.conf`) counts as closed. Another firewall than ufw is named, with the port.
- Without `qrencode` the panel shows the address to type.

## The page and its requests

One HTML file, `/usr/share/grassfield/phone-camera/index.html`, with its style and its script: nothing from anywhere else. English, or French when it is among the phone's languages. The colours are the tokens', and a test compares them. Its policy:
`default-src 'none'`; the script and the style by a word made for each answer; `connect-src 'self'`; `blob:` for its own pictures; no frame, no form, no base.

| Request | Body | Answer |
|---|---|---|
| `GET /T` | | the page |
| `POST /T/join` | | `{session, use, computer, pages}`; 409 when another phone has it |
| `POST /T/frame` | `image/jpeg`, 1.5 MB, 1920 points | 204; 503 when there is no camera to show it in |
| `POST /T/rest` | | 204: the camera was stopped on the phone |
| `POST /T/page` | `image/jpeg` (12 MB, 4096 points) or `application/pdf` (40 MB) | `{pages}`; 422 not read; 413 too much |
| `POST /T/finish` | `pdf` or `pictures` | `{pages: 0}` once written; 507 when it could not be |
| `POST /T/clear`, `/T/here`, `/T/leave` | | the pages are forgotten; the phone is still there; the end |

`T` is the token; all but the page and `join` carry `X-Session`. A picture carries its number (`X-Sequence`): one that comes after a later one is dropped.

- The page sends 1280 × 720 at most, as many pictures as the camera gives, two on their way at most, so that none waits in a queue. When the network does not follow and fewer than 16 a second go, it makes them lighter, then smaller, and comes back when it can.
- The camera starts by a button, never by itself. The back camera first; "Switch Camera" takes the other. The light, the focus and the lens are the phone's own choice. The screen is kept on where the browser allows it.
- A photo is turned upright and reduced to 3508 points on its longer side in the phone, before it is sent.

## Limits

They are in `apps/phone-camera/src/bounds.h`: a head of 8 KB and 64 headers in 10 s; 10 s for a picture, 2 minutes for a page; 8 connections; 48 MB being received at once; 50 pages and 150 MB for a document. HTTP/1.1 `GET` and `POST` with a length known
in advance only: a body in chunks, a header sent twice where it matters, a folded line or a control character ends the connection. Pictures of the camera: the last one received only is decoded, about 30 a second at most. The size of a JPEG is read before it is decoded.

It ends: with "Disconnect" or "Stop"; when no phone came in 5 minutes; when the phone is silent for 2 minutes (camera) or 10 (documents); after 12 hours.

## The certificate

P-256, signed by itself, "Grassfield Phone Camera", for the addresses of the day it was made, for 397 days (made again in the last month). In `$XDG_STATE_HOME/grassfield/phone-camera` (0700; `certificate.pem` and `key.pem` 0600). It names neither the computer nor the
person. Deleting the folder makes a new one, and the phone warns again. What somebody on the same network could do is in ADR-0119, "What the certificate is worth".

## What the program may do

No core file, no reading of its memory by the session's other programs, 1 GB of memory at most. Before it listens to a phone it gives up the rest with Landlock (`src/sandbox.cpp`): from then on it reads the system's files only, writes in Downloads and to the loopback
devices only, starts no program and opens no TCP connection. It does not run on a kernel that cannot promise it (Landlock's version 4, Linux 6.7). It says no address and no content in a journal.

## The camera of the apps

- **v4l2loopback**: a device of the module, found by what the module alone writes in `/sys/class/video4linux`; the one called "Phone Camera" first. YUYV, 1280 × 720. The package puts `options v4l2loopback exclusive_caps=1 card_label="Phone Camera"` in
  `/usr/lib/modprobe.d` and the module's name in `/usr/lib/modules-load.d`: they do nothing while the module is not installed. A person's own file in `/etc/modprobe.d` goes before them.
- **PipeWire** otherwise: a node `Video/Source`, "Phone Camera", for the apps that ask the camera portal.
- A picture of another shape is shown whole, black around it. After 2.5 s without a picture the apps get black ones, so that they neither stop nor keep the last one; the first picture brings it back.
- The camera is there from the first picture to "Stop Camera".

What the person does once, for every app to see it: `sudo pacman -S --needed linux-omarchy-v4l2loopback && sudo modprobe v4l2loopback`, or the packages for their kernel, which the panel names. Later starts of the computer load it.

## Development

A development process listens on 127.0.0.1 alone, or on `GRASSFIELD_PHONE_CAMERA_ADDRESS`; `GRASSFIELD_PHONE_CAMERA_PAGE` and `GRASSFIELD_PHONE_CAMERA_DEVICES` stand for the page and `/sys/class/video4linux`; the shell reads `GRASSFIELD_PHONE_CAMERA` (the program) and
`GRASSFIELD_PHONE_CAMERA_WALL` (the answer about the firewall).

Tests: `tests/unit/phone-camera` (C++), `tests/unit/tst_phonecamera.qml`, `tests/shell/phone_camera.sh` (the service and its panel with a pretend program), `tests/integration/phone_camera.sh` (the program
with a pretend phone and a pretend loopback device).

**Not verified**: on a real phone, with the kernel's module itself, and through a real firewall.
