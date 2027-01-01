# OX62's operating system

This folder makes the two files people download: the image for the SD card, and the update. It uses
[Buildroot](https://buildroot.org), which fetches Linux and every program as source code, checks each one, and builds
them into one small system. Buildroot itself isn't in here. `build.sh` fetches it.

> Nothing here has been started on a real X6200 yet. What was tried on a computer, and what wasn't, is in
> [What has been tried](#what-has-been-tried).

## Building it

```
os/build.sh
```

It needs a Linux computer with 15 GB free and what Buildroot asks for: on Ubuntu or Debian,
`sudo apt install build-essential bc cpio curl file libssl-dev rsync unzip wget`. The first build takes a few hours. After that only
what changed is built again.

What comes out is in `os/build/output/images`:

| File | For |
|---|---|
| `ox62-1.0.0.img.xz` | A new SD card. Raspberry Pi Imager and balenaEtcher can write it as it is |
| `ox62-1.0.0.raucb` | A radio that already has OX62. The radio downloads it itself |
| `SHA256SUMS` | Checking that a download is complete |

The version number is the one in `CMakeLists.txt`.

Run the same command again after any change. It builds what has to be built again, also when only a setting of Linux or of the
startup code has changed.

### Test builds and releases

- **Test build.** What `os/build.sh` makes by itself. It makes a key of its own, says "test build" in its version, and has
  `-test` in its file names. A radio with a release refuses it as an update. A radio with a test build takes updates from the
  same build folder. It also takes releases, but only if `os/keys/release.crt` was in the repository when it was built. So make the
  release key before you give anyone a test card. The build says so when the file isn't there.
- **Release.** Made with `OX62_RELEASE=1 os/build.sh`, and then signed with the release key by `os/sign.sh`. A radio with a release
  takes only these.

No radio takes an update that is older than the version it runs, even when it is signed.

### The release key

It has two halves. The secret half signs updates. The public half is in every radio, and can only check them.

This is done for OX62, and `os/keys/release.crt` is the public half. Who makes a system of their own needs a key of their own:

1. Once, on your own computer: `os/keys/make-key.sh ~/ox62-release-key.pem os/keys/release.crt`
2. Put `release.crt` in the repository. That is the public half.
3. On GitHub, under *Settings > Environments*, make one called `release`. Let only the branch `main` use it, and make yourself a
   required reviewer: then nothing is signed until you press Approve.
4. In that environment, make a secret called `OX62_SIGNING_KEY`, and paste in everything that is in `ox62-release-key.pem`. Don't
   make it an ordinary secret of the repository, because every workflow could read that.
5. Keep `ox62-release-key.pem` somewhere safe that isn't online. If it is lost, no radio can be updated any more, except by writing
   its card again. If someone else gets it, they can make updates that every radio trusts.

Only `os/sign.sh` gets the secret, in `OX62_SIGNING_KEY`, and it never writes it to a file. The build doesn't get it, and refuses to
start when it does: it runs scripts of some hundred programs from the internet, and a bad one could take the key along. So
on GitHub these are two jobs on two computers:

| Job | What it does |
|---|---|
| Build | `OX62_RELEASE=1 os/build.sh`, and hands on what is in `os/build/output/images`: the card image and the folder `bundle` |
| Sign, in the environment `release` | `sudo apt install rauc squashfs-tools e2fsprogs`, then `os/sign.sh FOLDER` with the secret. It makes the update, checks that the version in it would accept it, and writes `SHA256SUMS` |

### Making a release

1. The code is on the branch `main`, because GitHub only offers builds that are there. `os/keys/release.crt` is in it.
2. Raise the number in `CMakeLists.txt`. A radio is only offered a higher number than its own.
3. All tests pass: those of the programs, and `os/tests/sign/run`, `os/tests/boot/run` and `os/tests/system/run`.
4. Build and sign it on GitHub. Only a build there knows its own address, which is where the radio looks for updates. **The two jobs
   for this haven't been written yet**: there is no `.github` folder. If a file name has `-test` in it, it is a test build:
   don't give that one out.
5. Try it on a real radio.
6. Make a release on GitHub. Its tag is the number, like `1.0.0`. Attach the three files without changing their names, because the
   radio looks for `ox62-1.0.0.raucb`.
7. The first line of its description is one plain sentence of at most 200 letters. The radio shows it before you press Install.
8. Attach the source code too, which the licences of Linux and other programs ask for. In `os/build/output`, `make legal-info`
   collects it, except for the C library. That one came ready-made with the compiler, from Bootlin, who has
   [the source of everything in it](https://toolchains.bootlin.com/downloads/releases/sources/). Attach the C library's as well.

It has to be an ordinary release of a public repository. The radio doesn't log in, and skips drafts and pre-releases.

## The card

| Where | What | Size |
|---|---|---|
| 8 KB | Startup code, first stage. The processor looks for it exactly there | 32 KB |
| 40 KB | Startup code, second stage. The first one looks for it exactly there | up to 2 MB |
| 2 MB, 3.5 MB | What the startup code remembers about the two systems, twice | 16 KB |
| 3 MB | The list of partitions. It normally sits where the startup code has to be | 16 KB |
| 4 MB | `system-a`, read-only | 1 GB |
| 1028 MB | `system-b`, read-only. Empty on a new card, until the first update | 1 GB |
| 2052 MB | `data`. The radio makes it at its first start, as big as the card allows | the rest |
| The end | The list of partitions once more. The startup code and Linux use this one when the first is damaged | 16 KB |

`genimage.cfg` makes all but the last. `repart.d/data.conf` makes that one: systemd has a part for exactly this, so there is no script
of ours that changes partitions.

## The startup code

It is what runs before Linux. It has two stages:

1. **The first stage** sets up the processor and its memory. It is the one Xiegu uses, U-Boot 2017.11 without a change, because some
   X6200s stay dark with a newer one. `package/x6200-spl` builds it, and stops if a single byte is different.
2. **The second stage** is a new U-Boot. It shows the splash, chooses System A or System B, and starts the Linux in it. All it does is
   in `board/x6200/u-boot/start.env`.

What belongs to a version is in the system copy itself, in `/boot`: Linux, the list of the radio's parts (`dts`), the splash, and
`extlinux.conf`, which says how to start them. So an update changes them together. The build writes the version and "for Xiegu X6200"
under the splash (`board/x6200/splash.py`).

- Each start uses up one of the copy's three tries. The system gives them back when it works.
- When the first copy has none left, or can't be read, the other one starts.
- When neither has any left, both get three new ones. It never stops trying.
- **Holding the VOL knob in while you switch on starts the other copy**, just this once. Let go when you see the splash. Phones and
  the Steam Deck use a volume button for this too.
- What it remembers is on the card twice. Only the older of the two is written over, so a power cut leaves the other one.

`os/tests/boot/run` tries all of this on a pretend computer: normal starts, versions that crash or freeze, power cuts at the worst
moments, a damaged card, and the knob. It takes about a minute, and longer the first time.

Three parts of the X6200 aren't Linux's to look after, so there is nothing for them in the list of parts:

| Part | Why |
|---|---|
| The battery | The radio chip measures and charges it, and tells our Radio service |
| The DEV port | Its USB sound card and serial port are hardware, connected to the radio chip. Linux only has the serial line behind it |
| The memory with Xiegu's own system | OX62 never touches it. Without the card, the radio starts as it always did |

## What is kept, and where

The system is read-only. What has to be kept goes to the `data` partition, which is `/var`. `/data` is a short name for `/var/lib`.
Nothing is copied into `/etc`: each program is told where its files are.

| What | Where |
|---|---|
| Settings, memories, logbook, recordings and pictures | `/var/lib/ox62` |
| Fault reports, the last ten | `/var/lib/ox62/faults` |
| Settings put away for the other system copy | `/var/lib/system-copies` |
| Networks and their passwords | `/var/lib/NetworkManager/system-connections` |
| Bluetooth pairings | `/var/lib/bluetooth` |
| SSH's own key | `/var/lib/ssh` |
| Files of whoever uses SSH or Terminal | `/var/lib/home/ox62` |
| The radio's identity (machine-id) | With the startup code, which passes it to Linux. systemd needs it before `/var` is there |
| The log, 50 MB at most | `/var/log/journal` |
| Time zone, name of the radio, time server | In the settings. The System service passes them on at each start |

The format is ext4 with its journal on. After a power cut it is repaired by itself at the next start, whatever the damage is. What
can't be put back in its place goes to `/var/lost+found`.

If `data` can't be read even then, the radio restarts once. After that it starts without it: everything works, what you save is
only remembered until you switch off, and a message says so. The radio never formats `data` again by itself, so another computer
may still get your files off it.

Programs can't be run from `data`. The one exception is what you put in your own files with SSH or Terminal, and only from there.

## What starts, and in what order

1. **Settings**, **Radio**, **Sound** (with PipeWire) and **Display** come first. Together they are `ox62-ready.target`.
2. Everything else waits for those: the other services and Wi-Fi.
3. The clock's time server, Bluetooth, the tunnel and SSH only run while they are turned on. The System service starts and stops them.

The two targets are in `system/`, and each service's own file is next to its source code. What is here is around them:

- **A service that stops or freezes is started again**, and a fault report is saved. This is in
  `ox62-.service.d/10-every-service.conf`, which systemd adds to every service whose name begins with `ox62-`.
- **After three times within five minutes it is left off** until the next start, because it would only go on failing.
- **The radio can't do without Radio, Settings and Display.** For those three the whole radio restarts instead. If that doesn't help
  either, it stays on with what does work, and tries the part again every minute (`keeps-stopping`).
- **If Linux itself freezes**, a timer in the processor restarts the radio.

## Updates, and going back

RAUC installs updates. It checks the signature, writes the new system over the copy that isn't running, and tells the
startup code to try that one first.

1. The startup code gives a system copy three tries.
2. **A new version works when Radio, Settings, Display and Sound have all run for one minute without stopping.** The System service
   watches this (`src/system/trial.hpp`), and then tells the startup code.
3. One that still doesn't work after five minutes restarts the radio, which uses up a try (`version-works`).
4. After three, the startup code goes back to the old copy.
5. A version that has shown that it works doesn't have to again. It gets its three tries back at every start straight away, so
   switching off a few times in a hurry never brings the old version back.

Each copy that has shown that it works has a file in `/var/lib/system-copies`: `works-A` or `works-B`. Before RAUC writes the
first byte of an update, it takes away the file of the copy it writes to (`update-begins`). So a version that was only half written, or
that failed, still has to show that it works, however it comes to be started.

Settings follow the system copy (`settings-per-version`). When the other copy starts, today's settings are put away for the copy
that ran before, and its own are brought back. A new version has none, so it carries on with today's. The logbook is never touched.

The startup code isn't changed by an update. It was written with the card, and a mistake in it couldn't be undone.

## What is in it, and why

Asked for by name in `configs/x6200_defconfig`:

| Program | Why |
|---|---|
| Bootlin's toolchain | The compiler, ready-made, which saves an hour of building. The newer of its two, because systemd needs newer kernel headers than the other one has |
| Linux 6.18, U-Boot | See `board/x6200/linux` and `board/x6200/u-boot` |
| systemd | Starts services in order, restarts them, keeps them apart, and keeps the log |
| D-Bus | How the services talk to each other |
| BusyBox | The small everyday commands that a few start-up scripts use, and the only shell |
| RAUC | Installs signed updates |
| U-Boot tools (`fw_setenv`) | How RAUC tells the startup code which system copy to use |
| e2fsprogs | Makes the `data` partition at the first start, and repairs it after a power cut |
| Mesa, only for the Mali-400, and libdrm | Drawing with the graphics chip |
| PipeWire, WirePlumber, alsa-lib, Lua, SBC | Sound, shared between speaker, decoders, Bluetooth and web page. WirePlumber is written in Lua. SBC is the sound format every Bluetooth headset has |
| `amixer` | Sets the sound chip's levels once, before PipeWire opens it |
| NetworkManager, wpa_supplicant | Wi-Fi: passwords, hidden networks, the WPS button and the hotspot. NetworkManager also looks after a network cable, and decides which of the two gets the internet |
| dnsmasq | Gives a phone on the hotspot its address |
| wireless-regdb | Which Wi-Fi channels each country allows |
| linux-firmware | Three files for the X6200's one Wi-Fi and Bluetooth chip (RTL8723DU), and seven small ones for Realtek's network adapters, nothing else |
| BlueZ | Bluetooth: headsets, speakers and keyboards |
| Dropbear | SSH, for developers, and for logging in to other computers from Terminal. Smaller than OpenSSH |
| cloudflared | The tunnel for away from home. Built in, so it is signed and updated with OX62 |
| SQLite, with its command | Settings, memories and logbook. The command makes a safe copy when the system copy changes |
| libcurl, CA certificates | Fetching updates and lists from the internet, and knowing that a web address is the real one |
| JSON for Modern C++ | What the services say to each other is JSON |
| FFTW, liquid-dsp, Boost | The mathematics in the decoders. Boost is only used while building |
| WSJT-X, one program of it | Reads and writes FT8, FT4, FT2 and WSPR. Its window and everything else in it stay out |
| JS8Core | The same for JS8. Only its source is fetched here, and Digital builds it into itself |
| dumphfdl | Decodes HFDL, the shortwave data link of aircraft |
| LVGL | Buttons, lists and text on the screen. Only its source is fetched here, and Display builds it into itself |
| libtsm | Understands what programs write in Terminal. Its source, too, is built into Display |
| libpng, libjpeg | Screenshots, SSTV and weather fax pictures, and the flags. Pictures that somebody wants to send by SSTV are often JPEG |
| libxkbcommon, xkeyboard-config | USB and Bluetooth keyboards: which letter is on which key, in each country |
| `nmcli`, `bluetoothctl`, `systemd-analyze` | For developers over SSH. Our own programs don't use them |

Everything else is there because one of these can't work without it: OpenSSL, GLib, zlib, Expat, PCRE2, readline, ncurses,
libnl and libndp (network), kmod (loads drivers), util-linux, libxcrypt (passwords), libffi, libsndfile (PipeWire), libacars
and libconfig (dumphfdl), tzdata (time zones) and SquashFS (the format of an update).

Left out on purpose: Python, any second shell, PulseAudio, a display server, polkit (without it, NetworkManager and systemd only let
root change anything, and that is System), a firewall (only the answer to `x6200.local` is always on. Everything else that listens
is turned on in Settings), Avahi (systemd-resolved already looks after name servers, and answers to `x6200.local` as well), gpsd (the System
service reads a GPS itself, and two programs can't read one), and a login on the serial line of the USB cable.

## What has been tried

All of it on a computer, on 31 December 2026 and 1 January 2027, with a pretend processor of the same family (QEMU's Orange
Pi PC). It has no X6200 screen, radio chip or Bluetooth, so stand-ins took the places of Radio and Display. Its Wi-Fi is pretended
by Linux, and finds no networks.

`tests/system/run` starts the finished card image, with the startup code, Linux built for that processor, and everything else as
people download it. Nothing in it runs out of time because the computer is slow: time in the pretend radio goes by the work it
gets done. It prints how long a start took in there, how much memory is in use and how big the files are. All of it took 27
minutes on a computer with four cores that was busy with other work.

Figures from the pretend radio, which an X6200 will not match: radio, sound and screen had started 4.5 seconds after Linux
began, Wi-Fi could join a network after 6, and 66 MB of memory was in use, with stand-ins for Radio, Display and seven others.

| Tried, and it works | With |
|---|---|
| Building everything from nothing. The system takes 203 MB of its 1 GB, the download for a card is 53 MB, an update 68 MB | `build.sh` |
| A release is only signed with the right key, the key ends up in no file, and the build doesn't start with it | `tests/sign/run`, with throwaway keys and a tiny system |
| A release is refused while a stand-in is in it, and a program takes its stand-in's place as soon as CMake installs it | `package/ox62/ox62.mk`, with a throwaway program |
| A new card: Data fills it, everything starts, and the radio keeps its identity and its log | `tests/system/run` |
| Linux gets all four cores from the startup code, each with its own clock | the same |
| Data is damaged so badly that a repair would normally wait for a person: it is repaired | the same |
| Data can't be read at all: the radio restarts once, then works without it, says so, and doesn't format the card | the same |
| The first list of partitions is damaged: the second one is used | the same, and `tests/boot/run` |
| A program that crashes or freezes starts again, with a report. After three times it stays off | the same |
| Radio keeps crashing: the radio restarts once, and then stays on | the same |
| Linux freezes: the timer restarts the radio, and the log says what came before | the same |
| An update, going back, and forward again: settings go along each time, the logbook stays | the same |
| An update that doesn't work gets three tries, and then the old version is back. Chosen again by hand, it gets three tries again | the same |
| An update without a signature, with another key, damaged, or older than what runs is refused | the same |
| Power cuts, four times while the card was being written to, and once during an update: it started each time, and what was saved was there | the same |
| A backup on a USB stick | the same |
| FT8's decoder makes a message and reads it again, with no more rights than Digital has | the same |
| SSH is closed until it's opened, and lets in only the right user with the right password. Nothing else can be reached from the network, except the answer to `x6200.local` | the same |
| A program on Data doesn't run, except your own in your own files | the same |
| Whoever uses SSH or Terminal, and the web page, can't start a service, restart the radio or change a network | the same |
| Switching off ends, also when something in there hangs | the same |
| The rules for two programs that aren't written yet: MCP can't transmit or change a setting, and the web page can't update the system or open SSH | the same |
| Choosing between the two copies, power cuts in the middle of an update, a damaged card, the VOL knob | `tests/boot/run` |
| A network cable goes before Wi-Fi, and Wi-Fi takes over when the cable or its internet is gone | `tests/cable/run`, with the real NetworkManager and our settings on this computer. It has no IPv6, so a computer that gives no address wasn't tried |

| Not tried, because it takes a real X6200 |
|---|
| That it starts at all: the first stage, the X6200's own list of parts, the splash |
| That Linux gets all four cores from its own processor. At the first start, look for `Brought up 1 node, 4 CPUs` in `journalctl -k`, and that `inconsistent modes` isn't there |
| The screen, the graphics chip, the knobs and buttons. Look whether 100 % really is the brightest, and 1 % the darkest |
| The sound card and its levels, and whether PipeWire is light enough |
| Wi-Fi (channel 11, WPS, the hotspot, `x6200.local`), a network adapter in the USB port, Bluetooth, the tunnel |
| How long a start takes, and whether the processor's timer always restarts a frozen radio |
| Real cards: how fast an update goes, and what a power cut does to a cheap one |

## For the other programmers

A new service needs:

- its own file `ox62-NAME.service`, next to its source code, which names its user, its program and what it may reach;
- a user with a new number in `system/ox62.sysusers`. The numbers never change, because files on the `data` partition belong to them;
- its row under "Who may ask whom" in `docs/services.md`, the same in `system/org.ox62.conf`, and its place in `system/ox62.target`;
- for each `DeviceAllow=char-...` or `block-...` in it, the driver that gives this kind its name built into Linux (`=y` in
  `board/x6200/linux/x6200_defconfig`). systemd looks the kind up once, when the service starts.

The tests in `system` fail until all of that is there, and until `limits_test.sh` says what it can reach.

One that isn't written yet is replaced by `package/ox62/stand-in.c`, which only says that it is alive, so the image always starts.
There is nothing to change when it is: as soon as CMake installs `ox62-NAME`, the next build takes that one. The build names the
stand-ins it uses, and it refuses to make a release with one in it.

What the services count on here, besides what `docs/services.md` says:

| Who | What |
|---|---|
| Radio | `/dev/i2c-0`, `/dev/ttyS1` and `/dev/gpiochip*` belong to `ox62-radio`, and so does a `/dev/ttyACM*` with the WR12's USB id, 0483:5740 |
| Display | The brightness files in `/sys/class/backlight` belong to `ox62-display` |
| USB cable | `/dev/ttyS2` belongs to `ox62-usb` |
| Web server, MCP | systemd opens their ports, and `/run/ox62/web-away` and `/run/ox62/mcp-away` for the tunnel, and hands them over with the names `home` and `away`. What comes in at `away` is from away |
| System | Starting `dropbear.service` turns SSH on, for the user `ox62`. That makes a new password each time and puts it in `/run/ssh/password`. For **Root access**, make the file `/run/ssh-root`, or take it away, and restart the service: the password stays the same. For the tunnel, the key goes in `/run/tunnel-key` before `tunnel.service` is started. Updates go in `/var/lib/ox62/updates` before RAUC is asked to install them |
| Startup code | It passes `rauc.slot=A` (or `B`), and `systemd.machine_id=` once there is one |

### A root shell, when a start goes wrong

1. Put the card in a Linux computer, and open the partition `system-a` or `system-b`, whichever you want to start.
2. In `boot/extlinux/extlinux.conf`, add `systemd.debug_shell=ttyS0` at the end of the line that begins with `APPEND`.
3. Connect a serial adapter for 3.3 V to the line `ttyS0` on the board inside the radio, at 115200 baud. It isn't on the USB cable.
4. Take the word out again when you're done: whoever is connected there is root, without a password.

