# Samsung Galaxy A51: hardware status, strictly

"Works" means **tested on the device** at that level. Two levels:

- **Bring-up**: the bring-up Linux (nolibc init, drivers loaded by hand,
  console tools).
- **Duranium**: postmarketOS Duranium as users run it, driven by the normal
  userspace (udev, NetworkManager, PipeWire, the compositor).

Only a **Duranium ✔** counts as done. Everything else is work.

Legend: ✔ verified · ◐ partly / with caveats (stated) · ✘ broken ·
— not built yet · ? not tested at that level.

| Block (stock spec) | Driver / state | Bring-up | Duranium | What is left |
|---|---|---|---|---|
| **CPU** 4x A53 + 4x A73 | 7.3.10, PSCI: all eight cores from boot (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`). The A73 cannot be brought up later (Spectre-v2 capability conflict). Up to ~test7 the scheduler takes all cores for equal and leaves busy threads on the A53, three times slower (2026-12-24, `logs/test-runs/2026-12-24-test7-youtube/`); since ~test8 they go to the A73: 2.9 to 3.0 s instead of 8.0 to 8.8 s (2026-12-24, `logs/test-runs/2026-12-24-test8-mfc/`) | ✔ | ✔ | [PLAN.md](PLAN.md) |
| **CPU frequency** | exynos9610-cpuclk: 403-1742 MHz and 936-2314 MHz with this chip's own voltages from the bootloader's table; 24 s of load on eight cores throttles at about 90 °C and recovers (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`) | ◐ | ◐ | a longer soak, the idle power it saves |
| **CPU idle, suspend** | s2idle: three real sleeps (67, 39 and 75 s), each woken by the power key; USB and the system came back. The picture came back after the last two but not after the first (flickering, cause unknown, not reproduced). UFS comes back without an error (tar 16, 7 platform-stage suspends in a row, 256 MB identical before and after, about 220 MB/s; 2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`). No PSCI suspend offered, no CPU idle states yet | ◐ | ? | the panel failure seen once after a sleep, UFS after a real sleep with the fix, idle states, the power it saves |
| **Clocks (CMU)** | enough for USB, timers and the watchdog, with `clk_ignore_unused` (2026-12-22) | ◐ | — | [PLAN.md](PLAN.md) |
| **Pinctrl, GPIO** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **UART, I2C, SPI (USI)** | the I2C buses of touch, SM5713, RT5665 and, with the USI v2 timing, RT5510 (HSI2C) work (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`) | ◐ | — | the rest |
| **RAM** 6 GB | 5.8 GB seen; 5376 MiB written and read back without an error, with the hypervisor's regions reserved (2026-12-22, `logs/test-runs/2026-12-22-first-boot`) | ✔ | ✔ | [PLAN.md](PLAN.md) |
| **Storage (UFS)** 128 GB | read only (`SCSI_UFS_READ_ONLY`): all partitions listed, BOOT (sda12) read twice, both identical to the image flashed, 42 MB/s, no link errors; a write to BOOT was refused by the driver. Writing never tried (2026-12-22, `logs/test-runs/2026-12-22-ufs-read-only/`). Duranium: root, /usr and the ESP lie in userdata, the only partition written (2026-12-23, `logs/test-runs/2026-12-23-duranium/`) | ◐ | ◐ | months of use, a sleep with the root mounted |
| **microSD** | the host controller comes up and gets its rails; no card seen, none known to be in (2026-12-22, `logs/test-runs/2026-12-22-wifi/`). Duranium: loaded at every start, no hang (2026-12-23, `logs/test-runs/2026-12-23-duranium/`) | ◐ | ◐ | a card |
| **USB-C: gadget** | DWC3 + PHY, NCM network and the console on Windows 11, seen after 11 s, C-C cable (2026-12-22) | ✔ | ✔ | [PLAN.md](PLAN.md) |
| **USB-C: host, power delivery** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **PMIC, regulators** S2MPU09 | ACPM answers; LDO2, 12, 13, 14, 35, 40, 42 and BUCK5 read, set and read back (2026-12-22, `logs/test-runs/2026-12-22-wifi/`) | ◐ | — | the other rails |
| **Display** EA8076, 1080x2400 | DECON, DSIM and panel drivers as modules, taking over from S-Boot: test pattern right in colour and geometry (owner's photo), three off/on cycles with a panel reset, no vblank timeouts. Three bright vertical lines on the right are in the bootloader too: panel damage (2026-12-22, `logs/test-runs/2026-12-22-touch-display/`). Duranium: Phosh by the owner's use (2026-12-23) | ◐ | ✔ | the TE interrupt counts 0 (the hardware trigger works without it); built-in probe order and suspend untested |
| **Backlight** | DCS 0x51; levels 10, 128 and 255 read back from the panel (0x52); the change was not judged by eye (2026-12-22, `logs/test-runs/2026-12-22-touch-display/`) | ◐ | ◐ | [PLAN.md](PLAN.md) |
| **GPU** Mali-G72 MP3 | panfrost through the G3D power domain, Mesa 26.3.2: kmscube draws on the panel at 61.7 fps, no error (2026-12-22, `logs/test-runs/2026-12-22-wifi/`). Duranium: Phosh and Firefox drawn by panfrost, the domain goes off when idle (2026-12-23, `logs/test-runs/2026-12-23-duranium/`). All 33 glmark2 scenes full screen up to 1053 MHz without a GPU timeout, score 413, with this chip's voltages set by a test module (2026-12-23, `logs/test-runs/2026-12-23-gpu-voltage/`); from ~test7 the kernel sets them itself, equal to stock (`logs/test-runs/2026-12-24-test7-youtube/`). Debian 13's Mesa 25.0.7 hangs the GPU (black screen) unless `PAN_MESA_DEBUG=nocrc` | ◐ | ◐ | the rate change on a sleeping GPU that crashed 7.3.10-r1 (fixed in 2bd032ec1, not repeated) |
| **Touch** MSS100 | module over I2C, interrupt driven: all four corners, swipes and three fingers at once give the right coordinates (2026-12-22, `logs/test-runs/2026-12-22-touch-display/`) | ✔ | ✔ | [PLAN.md](PLAN.md) |
| **Keys, hall** | gpio-keys: Volume Up restarts into Download mode (2026-12-22, seen by the owner); the other keys and the hall sensor not tried. Duranium: power and both volume keys (2026-12-23, the owner) | ◐ | ◐ | the hall sensor |
| **Vibrator** | gpio-vibrator, three rumble effects through evdev, felt by the owner (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`, tar 11). Duranium: a key press is 60 ms through feedbackd, felt by the owner (2026-12-23, `logs/test-runs/2026-12-23-duranium/`) | ✔ | ✔ | strength: the motor is only on or off |
| **Wi-Fi** SCSC mx140 | the driver loads the owner's own firmware (Android's, S620 2022-11-23); WPA2 join, DHCP, 10 of 10 pings, 13 MB downloaded twice at 0.5-1 MB/s on 2.4 GHz (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`). Needs `rx_chain_frame=1 send_pmk=0`. Duranium: NetworkManager, WPA2, by itself at every start (2026-12-23) | ◐ | ◐ | roaming between access points (a338c5622, not seen on the device), speed, WPA3, suspend |
| **Bluetooth** SCSC mx140 | hci0 powers on; discovery finds LE and BR/EDR devices (2026-12-22, `logs/test-runs/2026-12-22-wifi/`). The address follows the random Wi-Fi one. Duranium: tested by the owner, works (2026-12-23) | ◐ | ◐ | which profiles; a lasting address per phone |
| **Audio: headphones, speaker** ABOX, RT5665, RT5510 | speaker: through the ABOX DSP and the RT5510, clean to the end by the owner's ear, 48.0 kHz (tar 10 and 11; heard again after the headphone changes). Headphones: through the RT5665, three 10 s files in a row without a click by the owner's ear, at the lowest volume (tar 13 with the modules of kernel 2e3c5df35). One of them plays at a time (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`). Quiet test tones only. Unloading the card oopsed once on tar 9. Duranium: the speaker through PipeWire, heard by the owner; the interrupt storm of 7.3.10-r1 after a dropout is masked (dc326d9d4; 2026-12-23, `logs/test-runs/2026-12-23-duranium/`). Plug detection on ~test7: the output follows the plug out and in, seen in the log (2026-12-23, `logs/test-runs/2026-12-24-test7-youtube/`) | ◐ | ◐ | left and right, headphone sound on Duranium by ear, headset mic and buttons, louder and longer playback, the vendor's speaker protection |
| **Audio: microphones** | both built-in microphones record through the RT5665 and the ABOX DSP (hw:0,1, 48 kHz stereo) and pick up a tone from the phone's own speaker: 4 s give 768000 bytes, main level 4 to 1838, second 11 to 123 (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`, tar 14). The first half second of a recording holds a jump. Duranium: levels through PipeWire only (2026-12-23) | ◐ | ◐ | a voice by ear, the jump at the start, recording while the headphones play, the headset microphone |
| **Battery, charger** SM5713 | gauge, cable type (SDP) and charger: 95 %, 4.13 V, 31 °C, charging at the 500 mA USB limit, float 4.35 V as in the stock DT (2026-12-22, `logs/test-runs/2026-12-22-wifi/`). At 500 mA the battery falls with the screen on; with the 3 A that the PC's USB-C port offers and the charge current raised by a test service it gains about 1000 mA at 95 % (2026-12-23, `logs/test-runs/2026-12-23-duranium/`) | ◐ | ◐ | a full charge, a wall charger, the port's current in the driver (a test service does it), 2000 mA into a low battery, the temperature limits |
| **Flashlight** SM5713 | torch LED in sm5713_charger, levels 1 and 5 of 5 on USB power, seen by the owner (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`, tar 11) | ◐ | ? | on battery; the camera flash |
| **Thermal** | TMU and battery sensors; the CPU cooling devices hold eight loaded cores at about 90 °C (2026-12-22, `logs/test-runs/2026-12-22-8cpu-audio/`) | ◐ | ? | the GPU as a cooling device, the case temperature |
| **Sensors** accel, gyro, magnetometer, light behind CHUB | exynos9610-chub with the stock hub firmware: all four report, the screen follows the orientation (2026-12-23, `logs/test-runs/2026-12-23-sensors-nfc-gps/`). ~test5 loads the hub by itself once the root is mounted, all four sensors appear (2026-12-23, `logs/test-runs/2026-12-23-modem-gps/`) | — | ◐ | automatic brightness, compass calibration, sleep |
| **Grip sensors** A96T3X6 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Cameras** IMX582, HI1336, 2x GC5035, IMX616 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Video codec** MFC v12.2 | H.264 and HEVC encode and decode up to 4K. H.264, HEVC, VP8 and VP9 clips up to 1080p60 decode to the same pixels as on the CPU. ~test10 plays YouTube at 1080p60 in Firefox with no frame on the CPU, nothing set up by hand (2026-12-24, `logs/test-runs/2026-12-24-test9-codec/`). Firefox ESR 153 uses it for one format per session, so VP9 is off for streaming sites. Not tested: VP8 encode, 10 bit, more than one video at once. Its power domain stays on | — | ✔ | [PLAN.md](PLAN.md) |
| **NFC** PN547 | nxp-nci, as a test module: a card read over netlink; ~test3 brings up nfc0 from its own device tree, no card tried there (2026-12-23, `logs/test-runs/2026-12-23-sensors-nfc-gps/`) | — | ◐ | a card on the image's own driver; a user space (neard) and an app |
| **Fingerprint** Egis, TrustZone-owned | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Modem** Shannon | exynos9610-modem starts the stock firmware in 1.5 s without data from EFS; it keeps running and sends messages on the call and file channels (2026-12-23, ~test5, `logs/test-runs/2026-12-23-modem-gps/`, [re/modem.md](re/modem.md)). Started by hand; radio never turned on | — | ◐ | calls, SMS and data: no user space, and no calibration without EFS |
| **GNSS** | no position. exynos9610-gnss starts the receiver, Samsung's gpsd loads its firmware, and the receiver answers with its version; with the modem running it searches without a fault (170 s twice, indoors, no satellite; 2026-12-23, ~test5, `logs/test-runs/2026-12-23-modem-gps/`). Without the modem it stops at once ([re/gnss.md](re/gnss.md)) | — | ✘ | a search under open sky; then starting modem and gpsd by themselves, and geoclue |

First boot of ours: 2026-12-22, the RAM-only bring-up Linux from BOOT, up for
6 minutes without a reset. Results other trees report for this phone are in
PLAN.md, not here.

## postmarketOS (Duranium) integration

| Piece | State |
|---|---|
| Boot chain (S-Boot → loader → U-Boot → systemd-boot → UKI) | ✔ from BOOT and the ESP in userdata; boot counting: the counter was removed after a good start (2026-12-23, `logs/test-runs/2026-12-23-duranium/`). Not tried: a version that fails, the keys in the menu |
| Immutable /usr (EROFS + dm-verity), A/B slots, LUKS root | ✔ (2026-12-23, `logs/test-runs/2026-12-23-duranium/`) |
| USB debug layer in dev images | ✔ console and SSH (2026-12-23) |
| Updates from the channels (systemd-sysupdate, boot counting) | ◐ an update from local files into the other slot, root kept (2026-12-23, `logs/test-runs/2026-12-23-duranium/`); nothing is published yet |
| Suspend | ? |
| Hang recovery (watchdog, fallback) | ◐ after a kernel panic the phone came back to the bring-up Linux and the start after it to postmarketOS (2026-12-23, `logs/test-runs/2026-12-23-a51cast/`); no hang provoked |
