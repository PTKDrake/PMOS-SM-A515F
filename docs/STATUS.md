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
| **CPU** 4x A53 + 4x A73 | 7.3.10, PSCI; the four A53 at the boot clock (2026-12-22, `logs/test-runs/2026-12-22-first-boot`). The A73 are off on purpose (`maxcpus=4`) | ◐ | — | [PLAN.md](PLAN.md) |
| **CPU frequency** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **CPU idle, suspend** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Clocks (CMU)** | enough for USB, timers and the watchdog, with `clk_ignore_unused` (2026-12-22) | ◐ | — | [PLAN.md](PLAN.md) |
| **Pinctrl, GPIO** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **UART, I2C, SPI (USI)** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **RAM** 6 GB | 5.8 GB seen; 5376 MiB written and read back without an error, with the hypervisor's regions reserved (2026-12-22, `logs/test-runs/2026-12-22-first-boot`) | ✔ | — | [PLAN.md](PLAN.md) |
| **Storage (UFS)** 128 GB | read only (`SCSI_UFS_READ_ONLY`): all partitions listed, BOOT (sda12) read twice, both identical to the image flashed, 42 MB/s, no link errors; a write to BOOT was refused by the driver. Writing never tried (2026-12-22, `logs/test-runs/2026-12-22-ufs-read-only/`) | ◐ | — | [PLAN.md](PLAN.md) |
| **microSD** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **USB-C: gadget** | DWC3 + PHY, NCM network and the console on Windows 11, seen after 11 s, C-C cable (2026-12-22) | ✔ | — | [PLAN.md](PLAN.md) |
| **USB-C: host, power delivery** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **PMIC, regulators** S2MPU09 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Display** EA8076, 1080x2400 | DECON, DSIM and panel drivers as modules, taking over from S-Boot: test pattern right in colour and geometry (owner's photo), three off/on cycles with a panel reset, no vblank timeouts. Three bright vertical lines on the right are in the bootloader too: panel damage (2026-12-22, `logs/test-runs/2026-12-22-touch-display/`) | ◐ | — | the TE interrupt counts 0 (the hardware trigger works without it); built-in probe order and suspend untested |
| **Backlight** | DCS 0x51; levels 10, 128 and 255 read back from the panel (0x52); the change was not judged by eye (2026-12-22, `logs/test-runs/2026-12-22-touch-display/`) | ◐ | — | [PLAN.md](PLAN.md) |
| **GPU** Mali-G72 MP3 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Touch** MSS100 | module over I2C, interrupt driven: all four corners, swipes and three fingers at once give the right coordinates (2026-12-22, `logs/test-runs/2026-12-22-touch-display/`) | ✔ | — | [PLAN.md](PLAN.md) |
| **Keys, hall** | gpio-keys: Volume Up restarts into Download mode (2026-12-22, seen by the owner); the other keys and the hall sensor not tried | ◐ | — | [PLAN.md](PLAN.md) |
| **Vibrator** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Wi-Fi** SCSC mx140 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Bluetooth** SCSC mx140 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Audio: headphones, speaker** ABOX, RT5665, RT5510 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Audio: microphones** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Battery, charger** SM5713 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Flashlight** SM5713 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Thermal** | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Sensors** accel, gyro, magnetometer, light behind CHUB | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Grip sensors** A96T3X6 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Cameras** IMX582, HI1336, 2x GC5035, IMX616 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Video codec** MFC | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **NFC** PN547 | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Fingerprint** Egis, TrustZone-owned | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **Modem** Shannon | none run on this device | — | — | [PLAN.md](PLAN.md) |
| **GNSS** | none run on this device | — | — | [PLAN.md](PLAN.md) |

First boot of ours: 2026-12-22, the RAM-only bring-up Linux from BOOT, up for
6 minutes without a reset. Results other trees report for this phone are in
PLAN.md, not here.

## postmarketOS (Duranium) integration

| Piece | State |
|---|---|
| Boot chain (S-Boot → loader → U-Boot → systemd-boot → UKI) | — |
| Immutable /usr (EROFS + dm-verity), A/B slots, LUKS root | — |
| USB debug layer in dev images | — |
| Updates from the channels (systemd-sysupdate, boot counting) | — |
| Suspend | — |
| Hang recovery (watchdog, fallback) | — (bring-up: the loader's watchdog is taken over and fed, an orderly restart reaches Download mode, 2026-12-22; no watchdog reset provoked yet) |
