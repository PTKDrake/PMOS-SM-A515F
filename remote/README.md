# The phone in a window on the PC

"Galaxy A51.exe" shows and drives the phone over the USB cable: no network, no account, nothing to install on Windows
(it uses the WebView2 runtime that Windows 10 and 11 have).

| Part | What it is |
|---|---|
| `phone/a51-remote-screen.c` | port 5911: the screen as H.264 (x264), touches with up to ten fingers, keys, text of the clipboard |
| `phone/a51-remote-agent` | port 5912: files in the home directory, sound, screenshots, volume, brightness, rotation, typed text |
| `phone/build` | compiles the first in the chroot of `debian/neard/build`; `debian/build` puts both into the device package |
| `pc/` | the Windows program (Go, one file) and its page (`pc/web`); `pc/build.sh` makes it on Linux |

Left button: a finger (drag to swipe). Right: a long press. Middle: the overview. Wheel: a dragging finger; with Ctrl, two that
pinch. The rest is in the program under "Cài đặt" (settings). Files from the phone go to `Downloads\Galaxy A51`.

Who can use it: both services accept only link-local peers on `usb0`, so whoever has the cable, without a password, like the
root console (debian/README.md). Turn it off with `systemctl disable --now a51-remote-screen a51-remote-agent`. On the PC, the
page is served on 127.0.0.1 under a random path and to its own origin only.
