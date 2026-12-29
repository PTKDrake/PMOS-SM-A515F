# Mobian 13 (Debian stable) on the Galaxy A51

An ordinary, writable Debian: `apt`, `sudo`, no A/B images. Packages come from Debian 13 and Mobian;
ours are only the kernel and the device package. Mesa comes from trixie-backports, because
Mesa 25.0's transaction elimination hangs this GPU; it is off for Mesa 26 too (`files/gpu.conf`, `files/gpu.sh`).
`sac` in a terminal shows the charger's offer and the current into the battery.
Firefox comes from Mozilla's repository, whose build loads pages a third faster here (`files/mozilla.*`).

- `debian/build`: on the PC, makes `build/work/debian/out/mobian-a51.tar.zst` (root, Debian 13 host, arm64 binfmt)
- `debian/install-on-device`: on the phone as root, unpacks it into a directory of the encrypted root file system,
  takes the vendor firmware the phone already has, writes a boot entry with boot counting

How it starts: S-Boot, U-Boot, systemd-boot, a unified kernel image named `mobian-a51_*.efi`, then
`files/initramfs-boot`: it opens the GPT disk inside `userdata`, unlocks the root with the empty passphrase and
uses the directory from `a51.dir=` as the root. A start that does not reach the desktop is never confirmed,
and systemd-boot goes back to the previous entry.

Login: the user named at installation, PIN 1234 until changed (`passwd`), `sudo` without a password.
SSH is installed but off. While USB is attached to a PC, a root console without a password listens on the cable
(port 2323); turn it off with `systemctl disable --now a51-usb-console.socket`.

The program for the PC in `remote/` uses two more ports on the cable.

**Remote desktop** (package `samsung-a51-rdp`, `files/rdp/`): Windows Remote Desktop, or any RDP program, to the phone's
address (port 3389) with the user's name and password gives a full Xfce desktop beside Phosh on the phone's screen
(dark, one bar at the bottom with menu and windows in the middle: `files/rdp/xdg/`; a changed look needs a higher `look` in `files/rdp/session`).
xrdp comes from trixie-backports for its H.264. TLS only, no root. The desktop goes on when the PC disconnects.
The PC decides the resolution, also when its window is resized; text, panels and icons follow the size of the screen, and
*Display* in the settings takes another size (`files/rdp/scale`, in place of Xfce's dialog, which does nothing here).
KWin manages the windows (`files/rdp/wm`, `files/rdp/xdg/kwinrc`): Win+arrows or dragging to an edge halve and quarter the screen, Alt+Tab. It runs without its
compositor, which costs a video up to half of its frames; *Window effects* in *Display* turns it on from the next login (overview with Win+W, tiles with Win+T, shadows, previews).
If KWin is missing or fails, Xfce's xfwm4 takes over; to go back to it for good:
`touch ~/.config/a51-rdp-xfwm4`, then log out.
Members of `sudo` may change the Wi-Fi from it (`files/rdp/polkit.rules`); while connected only the network in use is listed, as the driver cannot scan then.
*Wi-Fi networks* in the menu (`files/rdp/wifi`) interrupts the connection for about 15 seconds to find the others, joins one, and goes back when that fails or nobody confirms it.
Its sound goes to the PC, the phone keeps its speaker. Firefox opens in one of the two desktops at a time (one profile).
To turn it off: `sudo systemctl disable --now xrdp xrdp-sesman`.

**Remote only** (app, or `sudo systemctl start a51-phone-ui@off` and `@on`; `files/a51-phone-ui`): no Phosh and no login screen, the panel off or,
with *Desk clock* in the app (`a51-phone-ui@clock-on`, `@clock-off`), showing the time (`files/a51-clock`: turns with the phone, as bright as the room asks for),
also after the next starts; xrdp, SSH and Tailscale go on. It saves about 900 MB. The power key brings Phosh back until the next start.

**Tailscale** is on the owner's phone from its own repository (pkgs.tailscale.com), not in the image. Where it is installed, the
app *Tailscale* (`files/apps/tailnet`) keeps several accounts (also at a server of one's own like Headscale, and with an auth key), switches
it on and off and copies addresses. It gives its orders with `sudo`, so it needs the `sudo` without a password.

**Home screen** (`files/apps/home-screen`) is an app that puts programs on Phosh's home screen or hides them, fills the dock, and
makes entries for programs built by hand, scripts and websites. Phosh hides everything that does not say it fits a phone.

Six builds of ours come first, each done once:

- `debian/ffmpeg/build`: Debian's ffmpeg with the V4L2 patches that let Firefox and ffmpeg use the phone's video codec
  (origins in `debian/ffmpeg/patches/README`). A newer ffmpeg from Debian replaces it: set `version` there and build again
- `debian/neard/build`: the NFC daemon, which Debian 13 does not have, from the next release's source
- `debian/phosh/build`: Debian's phosh with a home bar that stays high enough for a finger at a low display scale
- `debian/gnome-control-center/build`: Debian's Settings with a Wi-Fi list that notices the end of connecting
- `debian/btop/build`: Debian's btop with the load, clock and temperature of the Mali GPU
- `debian/xorgxrdp/build`: the Xorg part of xrdp from backports, with colour conversion on the GPU and overlapping capture for faster video
- `debian/xrdp/build`: xrdp from backports, which encodes the picture with the phone's video codec
- `remote/phone/build`: the phone's side of the remote control (`remote/README.md`)

The rebuilds of Debian packages go through `debian/rebuild`. An update from Debian replaces them: set the version and build again.

`debian/theme/apply` gives the desktop the look of Orchis (Material); `apply undo` takes it back.

What runs on the phone: docs/AGENT-HANDOFF.md, section Mobian.
