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
2. **One picture, one request.** Each picture is a JPEG in a `POST` on a connection that stays open. Measured on this way before anything heavier was looked at, with a pretend phone on the loopback (`tests/integration/phone_camera.sh
   --measure`, four cores at 2.6 GHz shared with other work): pictures of 1280 × 720 at 30 a second, 95 % of them in the hands of the pretend camera within 24 to 45 ms of their sending (half within 10 to 21 ms), for a third of a core at
   most. Chromium's own encoding in the page kept the 30 a second too. The phone's work and a real Wi-Fi are not in it. The aim was 25 a second within 300 ms. So there is no WebRTC, no GStreamer and no video codec.
3. **The apps see a v4l2loopback device** when the module is there: it is a camera like another for all of them. **Without it, a node of PipeWire** (`Video/Source`, role `Camera`), which the apps that ask the camera portal see. The panel says which of the
   two it is, by the name the apps will show.
4. **Its port is one of Connect's** (TCP 1716 to 1764, from the end), which Connect already opens to private networks when it is turned on. No other rule, no privileged step, no polkit action is added. With the firewall closed the panel says to turn on
   Connect, and nothing listens.
5. **The certificate is made here, by this computer, for each address it has**, and the phone's browser says so once. The panel says it first, in the words of the iPhone and of Android.
6. **The QR code is made by `qrencode`**, which Omarchy has for Share Network…, and drawn by the component that drew it there, now in `Grassfield.Ui` for Settings and the shell.
7. **Documents** arrive as photos or files, and are written in Downloads as one PDF or as pictures. Nothing here straightens or crops a page, and nothing installed does: the phone's own scanner does it, and its file can be chosen in the page.

## The camera of the apps

| | v4l2loopback | A node of PipeWire |
|---|---|---|
| Who sees it | Every app that lists cameras | Apps that ask the portal: OBS with its PipeWire source, GNOME's camera app. In the sources of Chromium and Firefox of December 2026, this way is off as they are shipped (`WebRtcPipeWireCamera`, `media.webrtc.camera.allow-pipewire`) |
| What it needs | A module of the kernel: Omarchy builds it for its own kernels, DKMS for the others. An administrator installs it once | Nothing |
| What the program holds | The device alone: no connection to PipeWire is made | A connection to PipeWire, made before the program is confined (see below) |
| Its name | The one that the person's command gives the module (`packaging/phone-camera/etc/modprobe.d`): "Phone Camera", with `exclusive_caps=1`, without which the browsers built on Chromium do not list it | "Phone Camera" |

The module is an optional dependency: it is code in the kernel that most people do not need, and its package follows the kernel that runs. The panel gives the one command for that kernel; the shell writes it itself, from the name of the kernel's
package, and takes no word of it from the program.

**The package changes nothing for who uses v4l2loopback already** (the virtual camera of a recording app). The two files that name the camera and load the module when the computer starts are in `/usr/share/grassfield/phone-camera/etc`,
where nothing reads them. The panel's command copies them to `/etc` (`sudo cp -r /usr/share/grassfield/phone-camera/etc /`) with the module it installs, so that the camera is there after a restart for those who followed the panel, and for
them alone. The panel gives that command only where no device of the module is there: a person who has one keeps their setup, and the phone is shown through that device, under its name, while nothing else writes to it. The person's own
options in another file of `/etc/modprobe.d` are read after these and win. Other ways were left: options given at the loading only are lost at the next start; a device added while the module runs needs a program with an administrator's
rights at each use; files in `/usr/lib/modprobe.d` speak for every computer that has Grassfield. The two files are the person's from then on: removing Grassfield leaves them, and without the module they do nothing.

## What the program may do once it listens

It reads pictures from outside: what a flaw in a decoder could reach is what counts. Before a phone is listened to the program gives up the rest (`apps/phone-camera/src/sandbox.cpp`), in two ways that do not depend on each other, and it
does not run without them.

- **Landlock** (version 4 at least, Linux 6.7): the system's files are read, and no other; in Downloads a file can be made and written, not read, emptied or taken away; no TCP connection, no other port. Where the kernel's Landlock has them:
  no signal to another program and no abstract socket (version 6), no socket by its path (9), no UDP (10).
- **A filter of the system calls** (seccomp, written by hand: no library is added), the same on every kernel: no socket is opened, connected or named, and nothing is sent to an address; no program and no process is started, a thread is; no
  other process is sent a signal or changed; a file is opened to write only as a new one that nobody may run, so that what was in Downloads before stays as it was; no rights, owner, dates or marks of a file are changed; io_uring, user
  namespaces, the keyrings and the like are refused. A mapping of memory that can be written is never one that runs (`PR_SET_MDWE`).

**What stays**, and what a flaw in the program could therefore do:

- speak with the phone, and with whoever is at the other end of a connection that is open already; accept others on the port;
- read what every program can read of the system (`/usr`, `/etc`, `/sys`), and see whether a file whose name it guesses exists;
- make new files in Downloads, of any name and any content, to the end of the disk;
- show false pictures as the camera;
- say false things to the shell. It takes a line only where one is expected: the code once, before a phone came; names of documents, never a path or a command;
- **where v4l2loopback is not installed, use its connection to PipeWire**: reach the other nodes of the session, **the microphone included**, as any program of the person's may. PipeWire lets a program give up that
  right; its session manager gave it back at once when this was tried (WirePlumber 0.5.21). With the module there is no such connection.

A picture from outside is bounded before it is decoded: its bytes, its size, the number of its scans; and ten seconds of the processor end the program. It dies with the shell (`PR_SET_PDEATHSIG`), whatever it is doing.

## What the certificate is worth

A page may use the camera only over HTTPS. No authority signs a certificate for "192.168.1.20", so the choice was between a name on the internet that points at the person's network (a server and an account of ours in the way of a camera), an authority
of ours installed on the phone (it could then sign for any site), and a certificate that the phone does not know. The third is taken, and this is what it means:

- **Somebody who only listens on the network sees neither the pictures nor the code**, which is in the encrypted part. They see that a phone and this computer speak.
- **Somebody who connects without the code learns that the program runs**: the port answers, shows its certificate, and says 404 with nothing in it to whatever they ask. The certificate holds the address they connected to and no other word:
  not the computer's name, nor Grassfield's, nor its address on another network. There is one for each address, each with its own key, so that a computer is not known again by its certificate from one network to the next, unless it has the
  same address on both.
- **They cannot keep the phone out** by opening connections: an address has eight, all of them together thirty-two, the greeting has five seconds, and one that has not shown the code makes room for the next. Somebody with many addresses on the network, or
  who floods it, still can, as for anything on that network.
- **Somebody who can put their computer in the place of this one on the network** (a hostile access point, a forged ARP answer), at the moment the phone meets the warning, can show their own certificate. The phone's warning is the same. They then get the
  address with its code, can serve a page of their own that asks for the camera, and can show this computer another picture. The page cannot find it out, since they serve it. The panel therefore says "on a network you trust", and shows the beginning of
  the certificate's fingerprint, which the browser's certificate view can be compared with. That helps the few who look.
- **The certificate of an address is kept for a year**, so that the warning comes once on each network, and a new one there is a reason to wonder.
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
| PipeWire's connection | Made before the program is confined, on every kernel, and only without the module; when PipeWire ends, a new code is asked for | One way for all kernels, which refuses every socket afterwards. Letting PipeWire's socket alone through (Landlock 9) would leave an older kernel another way |
| What one start may write | 2 GB and 500 files; 256 MB stay free on the disk | A phone that was let in by mistake, or that somebody else holds, does not fill the disk |
| The picture | 1280 × 720, whole in its frame, black around | What the apps of video use; a camera whose size changes stops them |
| Photos | Made again from what was read, 3508 points at most | Where a photo was taken is written in it, and stays on the phone |
| Android's webcam by cable | A sentence in the panel | Android does it by itself |

## Consequences

- Exception to Q-163, asked by the owner (Q-174).
- A computer that goes from one network to another is a new one to the phone on each: the phone warns once on each.
- A mobile network is no home, even when its addresses look like one: the program does not listen on a modem's card.
- A program of the same person can write to the loopback device, as to any camera: it is not a proof that a picture comes from the phone.
- The privacy indicator reads PipeWire. An app that opens the loopback device by itself is not seen there, as for any camera; In Progress says that the phone's camera is on, whoever watches.
- Omarchy's packages of the module exist for two of its kernels. For another kernel the module is built on the computer, at each update of the kernel.
- A signature check of the kernel's modules (Secure Boot with lockdown) may refuse a module built on the computer.
- When the browsers ask PipeWire as they are shipped, the module will no longer be worth its step.
