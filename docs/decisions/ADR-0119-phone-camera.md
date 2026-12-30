# ADR-0119: The phone as a camera, and as a scanner

Status: Accepted (asked by the owner, Q-174) · Date: 2026-12-30 · Decider: owner (the need); the lead, by delegation, for the way ·
Related: ADR-0103 (Connect), ADR-0110 (a page goes on another device), ADR-0052 (In Progress), ADR-0045 (the QR codes), ADR-0109 (the design rules)

Security review: R12, before the merge (`apps/phone-camera`: a port open to the local network, a certificate, pictures from outside).

## Context

The owner asked for "the camera of the smartphone as a webcam, a scanner of documents or a second camera". What is there: Connect speaks with Android phones that have KDE Connect, whose own "use the phone as a webcam" needs another app;
an iPhone gives its camera to no program of another maker by a cable or the network; Android 14 can be a webcam by a cable, by itself. One thing is on every phone: a browser that can ask for the camera.

## Decision

1. **The computer serves a page, and the phone's browser does the rest.** `grassfield-phone-camera` (`apps/phone-camera`, C++ and Qt, in `/usr/lib/grassfield`) shows the way as a QR code, gives one page over HTTPS on the local network, and receives from
   it the pictures of the camera or the pages of a document (`docs/specs/phone-camera.md`). It runs from the person's request to its end; there is no service, and nothing listens the rest of the time.
2. **One picture, one request.** Each picture is a JPEG in a `POST` on a connection that stays open. Measured on this way before anything heavier was looked at, with a pretend phone on the
   loopback (`tests/integration/phone_camera.sh --measure`, four cores at 2.6 GHz shared with other work): pictures of 1280 × 720 at 30 a second, 95 % of them in the hands of the pretend camera within 24 to 45 ms of their sending (half within 10 to 21 ms),
   for a third of a core at most. Chromium's own encoding in the page kept the 30 a second too. The phone's work and a real Wi-Fi are not in it. The aim was 25 a second within 300 ms. So there is no WebRTC, no GStreamer and no video codec.
3. **The apps see a v4l2loopback device** when the module is there: it is a camera like another for all of them. **Without it, a node of PipeWire** (`Video/Source`, role `Camera`), which the apps that ask the camera portal see. The panel says which of the
   two it is, by the name the apps will show.
4. **Its port is one of Connect's** (TCP 1716 to 1764, from the end), which Connect already opens to private networks when it is turned on. No other rule, no privileged step, no polkit action is added. With the firewall closed the panel says to turn on
   Connect, and nothing listens.
5. **The certificate is made here, by this computer, for itself**, and the phone's browser says so once. The panel says it first, in the words of the iPhone and of Android.
6. **The QR code is made by `qrencode`**, which Omarchy has for Share Network…, and drawn by the component that drew it there, now in `Grassfield.Ui` for Settings and the shell.
7. **Documents** arrive as photos or files, and are written in Downloads as one PDF or as pictures. Nothing here straightens or crops a page, and nothing installed does: the phone's own scanner does it, and its file can be chosen in the page.

## The camera of the apps

| | v4l2loopback | A node of PipeWire |
|---|---|---|
| Who sees it | Every app that lists cameras | Apps that ask the portal: OBS with its PipeWire source, GNOME's camera app. In the sources of Chromium and Firefox of December 2026, this way is off as they are shipped (`WebRtcPipeWireCamera`, `media.webrtc.camera.allow-pipewire`) |
| What it needs | A module of the kernel: Omarchy builds it for its own kernels, DKMS for the others. An administrator installs it once | Nothing |
| Its name | The one the package gives the module (`packaging/phone-camera/modprobe.conf`): "Phone Camera", with `exclusive_caps=1`, without which the browsers built on Chromium do not list it | "Phone Camera" |

The module is an optional dependency: it is code in the kernel that most people do not need, and its package follows the kernel that runs. The panel gives the one command for that kernel. The files that load and name it are in the package, and do
nothing while the module is not installed.

## What the certificate is worth

A page may use the camera only over HTTPS. No authority signs a certificate for "192.168.1.20", so the choice was between a name on the internet that points at the person's network (a server and an account of ours in the way of a camera), an authority
of ours installed on the phone (it could then sign for any site), and a certificate that the phone does not know. The third is taken, and this is what it means:

- **Somebody who only listens on the network sees nothing**: neither the pictures nor the code, which is in the encrypted part. Without the code the program answers nothing.
- **Somebody who can put their computer in the place of this one on the network** (a hostile access point, a forged ARP answer), at the moment the phone meets the warning, can show their own certificate. The phone's warning is the same. They then get the
  address with its code, can serve a page of their own that asks for the camera, and can show this computer another picture. The page cannot find it out, since they serve it. The panel therefore says "on a network you trust", and shows the beginning of
  the certificate's fingerprint, which the browser's certificate view can be compared with. That helps the few who look.
- **The same certificate is kept for a year**, so that the warning comes once, and a new one is a reason to wonder. It names no computer and no person.
- **The camera is asked for on the phone**, by its own browser, for this address alone; the phone shows that it is on.

## Chosen by delegation

| Question | Choice | Why |
|---|---|---|
| WebSocket or requests | Requests | Safari refuses a WebSocket on a certificate that the person accepted by hand; and `qt6-websockets` is not a dependency |
| The page's files | One, with its style and script in it | The same browser can refuse a second file from such a server. The policy lets only what carries the word of that answer run |
| Where | A panel of the shell, from Search and from Settings › Connect | It ends with the session, stops at the lock, and is there while an app of video is in front |
| How long | The code: 5 minutes, one phone. A camera that goes silent: 2 minutes. Documents: 10 minutes, since the phone's scanner is in front of the page. In all: 12 hours | A meeting is long; a forgotten page is not a door |
| When the panel closes | Before a phone came, it ends. After, the camera goes on, with Stop in In Progress | What is on is always said somewhere |
| The addresses it listens on | IPv4 of private and link-local networks, on physical cards or the one in use; four at most | What the firewall's rules let in; not the bridges of containers, nor a VPN |
| What the program may do | Before it listens it gives up, with Landlock, the person's files, starting programs and opening connections; it can add to Downloads. It does not run without that | It reads pictures from outside: what a flaw in a decoder could reach is what counts |
| The picture | 1280 × 720, whole in its frame, black around | What the apps of video use; a camera whose size changes stops them |
| Photos | Made again from what was read, 3508 points at most | Where a photo was taken is written in it, and stays on the phone |
| Android's webcam by cable | A sentence in the panel | Android does it by itself |

## Consequences

- Exception to Q-163, asked by the owner (Q-174).
- A program of the same person can write to the loopback device, as to any camera: it is not a proof that a picture comes from the phone.
- The privacy indicator reads PipeWire. An app that opens the loopback device by itself is not seen there, as for any camera; In Progress says that the phone's camera is on, whoever watches.
- Omarchy's packages of the module exist for two of its kernels. For another kernel the module is built on the computer, at each update of the kernel.
- A signature check of the kernel's modules (Secure Boot with lockdown) may refuse a module built on the computer.
- When the browsers ask PipeWire as they are shipped, the module will no longer be worth its step.
