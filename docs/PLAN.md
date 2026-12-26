# Samsung Galaxy A51 (SM-A515F): port plan

The way from stock Android to postmarketOS Duranium with every block
working. docs/STATUS.md says what is verified, this file says what comes
next. Research of 2026-12-22, with every source:
[identity](research/2026-12-22-identity.md),
[mainline](research/2026-12-22-mainline.md),
[trees](research/2026-12-22-trees.md),
[hwmap](research/2026-12-22-hwmap.md). "Works" in those trees is their
authors' claim; nothing of it has run on our device yet.

**Direction (owner, 2026-12-22): mainline, as this repo is designed.** The
Android-kernel route of sailfishos-a51 (4.14 + libhybris + Android blobs)
is a reference for behaviour, not a base.

## Risks first

| Risk | What we know (source) | What it means for the plan |
|---|---|---|
| Bootloader unlock on the current firmware | **Solved**: unlocked, boots a modified BOOT today (HARDWARE.md, this unit) | nothing to do; never flash vbmeta |
| KnoxGuard / carrier lock | CSC XXV; KG STATE: Checking (2026-12-22), Odin writes a custom BOOT and it runs | look at it again if a flash is refused |
| **Hypervisor memory** | S-Boot reserves two uH regions only in its own DT. linux-a51 boots a static DT and reserves neither (checked in our clone at 7961f7399). On a 4 GB unit that gave silent resets, cured by reserving them (galaxy-a51-mainline docs/port-notes.md). Probably also linux-a51's unsolved "instant reboot" (our inference) | in our branch; 5376 MiB `memtest` passed on 2026-12-22. Reserved: 0x87000000 + 0x200000 and **0x9_7de00000 + 0x2200000**. The published patch has the 4 GB address: do not copy it |
| **Boot chain to systemd-boot** | Duranium needs EFI. uniLoader gives none; the vendored U-Boot now starts systemd-boot and a UKI from RAM and reads the UFS (STATUS.md); left: an ESP on the UFS. A troika U-Boot stops at "no ufs yet" (mainline research). An EDK2 port for the A51 exists, never shown to start Linux (trees research) | the largest gap before a first Duranium image: phase 6, started early and in parallel |
| Base tree is abandoned and squashed | linux-a51: author's phone broke, 6.18.58 imported as one commit, 120 commits | we own the kernel; split into reviewable patches when rebasing |
| Kernel base | the owner wants the latest stable (2026-12-22). linux-a51 merged onto 7.3.10 builds completely, nothing booted yet; dw_mmc, ACPM/mailbox and the display, Wi-Fi and audio glue had to be adapted | bring up on 7.3.10; keep the untouched 6.18.58 tree to compare when a block fails. The aport's `_base` downloads from torvalds/linux, which has no stable tags: change its source before the first export |
| Upstream pin table is wrong | 7.3's exynos9610 pinctrl puts the `gpa2` filter register at 0x0c; Samsung's source has 0x10 (LineageOS kernel, `pinctrl-exynos.c:434`), and it lacks the wake-up mask data | our branch keeps linux-a51's tables; check this on every kernel update |
| Charger driver | from Samsung's 4.14 driver, no datasheet. It re-armed charging without looking at a temperature; the gauge's TEMP is the gauge chip, not the pack. Since 2026-12-22 our branch charges only by the pack's thermistor (HARDWARE.md, Battery); not tried on a phone. linux-a51's development phone broke for a cause its README does not state | not in the bring-up image at all. Before the first charge under our kernel: compare the thermistor with Android's reading, then charge watched |
| **DTBO trap** | S-Boot overlays the DTB in BOOT with the board's DTBO entry; a mainline DTB there may fail ("DT_LOAD fail", Download mode) (HARDWARE.md, Boot) | keep the stock `dt_table` in BOOT and leave `recovery_dtbo` empty; our DTB travels inside uniLoader |
| Inherited display link | the working trees keep the bootloader's DSIM link; a cold start is rated L (mainline research) | loader, U-Boot and suspend must leave the link up |
| CPU idle | a wrong per-core PMU setup before PSCI corrupts memory (mainline research); without bit 28 of its OPTION register a core may not wake | right sequence proven in RAM and on postmarketOS (2026-12-24, `logs/test-runs/2026-12-24-cpuidle/`), suspend included (2026-12-25, same log); left: days of use |
| Bluetooth address | linux-a51 reads a file its README copies from EFS, which our rules never read | set the `bt_addr` parameter another way |
| Hang without a way back | a rare halt in MMC init is reported (galaxy-a51-mainline README) | our uniLoader board arms both before Linux starts (reset within ~82 s), the kernel takes the watchdog over; to be proven on the first boot |
| Upstreaming | postmarketOS refuses AI-generated contributions (trees research) | the port lives in this repo; do not submit agent-written aports |

## Starting points

| Tree (URL) | Kind | Match | Commit / SHA-256 | License | How we use it | What it gives us |
|---|---|---|---|---|---|---|
| github.com/baoanh1123/linux-a51 | mainline 6.18.58, ours on 7.3.10 | **this unit's variant**: 6 GB, REV01, EA8076 | 7961f73996236609f4a063e79384efaaa22a9b9f | GPL-2.0 | `src/linux-a51` clone; our branch `a51-7.3` is at github.com/PTKDrake/linux-a51 | nearly everything in "Blocks" |
| github.com/baoanh1123/uniloader-a51 | loader | this device | 69eec0ec086e3e8387b602e73f35dd6bec3d1e07 | GPL-2.0 | raw files: the a51 board into `bootchain/uniLoader` | S-Boot to Linux |
| github.com/YvesKindelD3v/galaxy-a51-mainline | 7 patches + 1 dev patch, all on linux-a51 1596c048 (older than our HEAD) | 4 GB, S6E3FA9 unit | 30ebc4d347e49bce5e6fcf223554967afc526eea | none stated | facts only | hypervisor regions, charge window, Wi-Fi limits, Download mode on reset, CPU capacities |
| github.com/XDify01/archlinuxarm-a515f-exynos9611 | 1 patch on linux-a51 1596c048 (older than our HEAD) | this device | 1af5a8f040ec5f49c6e4499fe5f58ed4aa240cd6 | none stated | facts only | NFC, vibrator, torch, OTG, panel cold start |
| github.com/arhammahajan/gta4xl-linux | mainline 7.3 | sibling, same SoC (SM-P615) | 4d4f1fdba48b | no file; its CHUB patch says GPL-2.0-or-later | that patch, with credit; the rest facts only | CHUB sensors, raw camera capture, cpuidle |
| github.com/Fabio-San/gta4xlwifi-mainline-pmos | mainline 7.3 | sibling, same SoC (SM-P610) | 340ed6ddda4ae9b85b366b1f0cecd5b20ee45e7e | MIT | raw files | the same patches, licensed |
| github.com/exynos-linux/samsung-gtactive3 | first port of this template | sibling SoC (9810) | 71cfecded34baf6a66b250fba55090254ba5565f | GPL-2.0 | raw files | RT5510, A96T3X6, GC5035, DW9808 drivers; boot chain, installer |
| github.com/map220v/kernel_samsung_a51-linux | downstream 4.14 | this device | 9941c7a0f25cb343b99f8d453c0c11428fd67b38 | GPL-2.0 | raw files | sensor hub clocks, NFC clock, the GNSS interface |
| github.com/LineageOS/android_kernel_samsung_universal9611 | downstream 4.14 | this device | 18e224450caf08035c95e232a051c10a34f519a7 | GPL-2.0 | raw files | reference for every block |
| github.com/deadman96385/linux_exynos_uboot | U-Boot | sibling SoC board (9610, troika) | fe2d4105dfa52518a641f93cc5ca9ef603918653 | ? | facts only until the license is checked | 9610 clocks, pinctrl, USB, unfinished UFS |
| github.com/AnkitChoudhary-1/Hakios-Galaxy-A515F | EDK2 UEFI | this device | d75f0b77e7ea | ? | facts only | UEFI on the A51; sister repo speedyg2200/hakios-device-a51 reports UFS and USB fastboot |
| github.com/IlyaKotomin/sailfishos-a51 | Android kernel + userland | this device | adf7a8c782c43d3370dd93031a17a96783cb7b87 | mixed | facts only | audio routing, sensor and Bluetooth behaviour |

## Phases

| # | Phase | Done when | Depends on |
|---|---|---|---|
| 0 | Unlock, backups, firmware snapshot | unlock ✔, snapshot ✔; left: stock firmware package on the PC, Download mode proven to work from this PC | the owner |
| 1 | Downstream first boot | **skipped**: a mainline tree for this exact variant exists, and the live DT, dmesg and iomem are in the snapshot. Fallback if phase 2 fails: archived pmaports `samsung-a51` (trees research) | - |
| 2 | Bring-up kernel | linux-a51 + the hypervisor reservation + Download mode on reset + watchdog boots from BOOT, RAM only, and stays up through a memory fill test | 0 |
| 3 | USB console | root shell over USB, `put`/`get` | 2 |
| 4 | Storage | UFS partitions readable, read-only until proven; the installer's EFS backup is on the PC | 3 |
| 5 | Display + input | DRM on the EA8076, touch, keys, GPU | 3 |
| 6 | Boot chain + installer | EFI from BOOT (U-Boot with 9610 UFS, or EDK2) starts systemd-boot; installer tests pass | 4 |
| 7 | First Duranium image | Phosh on the panel, Wi-Fi, A/B update works | 5, 6 |
| 8 | The rest, block by block | docs/STATUS.md all ✔ or stated impossible | 7 |

Phase 7 erases Android. The owner allowed that on 2026-12-22 ("cho phép xóa
toàn bộ android nếu cần"); protected partitions stay untouched regardless.

## Blocks

Size is the work left: S (DT only), M (driver changes), L (new driver or
reverse engineering), XL (no known way). [A] = linux-a51. "Sailfish" = what
sailfishos-a51 reports on this phone.

| Block | Upstream state | Reference | Size | Depends on | Sailfish |
|---|---|---|---|---|---|
| CPU | generic | [A] | S | - | ✔ |
| CPU frequency | none for 9610 | [A] cpufreq + ACPM rails | M | clocks | ✔ |
| CPU idle, suspend | none for 9610 | our cpuidle-exynos9610 for single cores, on by default; cluster power-down and SICD open; gta4xl-linux | L | - | ? |
| Clocks (CMU) | patches v3 unmerged | [A] clk-exynos9610 | M | - | ✔ |
| Pinctrl, GPIO | **merged**, v7.0 | upstream | S | - | ✔ |
| UART, I2C, SPI (USI) | sibling SoCs | [A] | S | clocks | ✔ |
| RAM | - | [A] + the hypervisor rows of HARDWARE.md | S | - | ✔ |
| Storage (UFS) | other Exynos only | [A] | M | clocks | ✔ |
| microSD | sibling variants | [A], SDR104; keep its 400 MHz sdclkin, CLKDIV 0 upsets the Wi-Fi firmware | S | clocks | ? |
| USB-C: gadget | other PHYs | [A] | S | - | ✘ |
| USB-C: host, power delivery | none | archlinuxarm-a515f; PD as a sink is in our sm5713_typec since r35, from Samsung's GPL sm5713 drivers (HARDWARE.md); AFC in the MUIC driver only if a charger needs it | L | charger | host ✔, PD sink ✔ |
| PMIC, regulators | none for S2MPU09 | [A] | M | ACPM | ✔ |
| Display | none for DPU 2.0, EA8076 | [A], this panel | M | clocks | ✔ |
| Backlight | - | [A], panel command | S | display | ✔ |
| Real time clock | none for S2MPU09 | our rtc-s2mpu09, from the vendor driver | S | PMIC | ✔ |
| GPU | **panfrost and Mesa know the G72** | [A] power domain, OPPs | S | PMIC | ✔ |
| Touch | none | [A] MSS100 | S | - | ✔ |
| Keys, hall | gpio-keys | [A]; hall not in its DT | S | - | ✔ |
| Vibrator | gpio-vibra | HARDWARE.md | S | - | ✔ |
| Wi-Fi | none | [A] | M: reconnects | WLBT firmware | ✔ |
| Bluetooth | none | [A]: LE, A2DP; no calls | S; calls L | Wi-Fi | ✔ |
| Audio: headphones, speaker | rt5665 yes; ABOX, RT5510 none | **samsung-gtactive3 has the same RT5665 + RT5510 pair with an audible speaker**: its `docs/re/abox.md`, `patches/linux/0104`, `0108`, UCM; [A] for the 9610 clocks and power domain | L | clocks | ✔ |
| Audio: microphones | none | the same (internal mic verified there) | M after playback | speaker | ? |
| Battery, charger | none for SM5713 | [A] | M: safety review | - | ✔ |
| Flashlight | none; torch in our sm5713_charger | vendor driver | S-M | charger | ✔ |
| Thermal | none for 9610 | [A] | S | - | ✔ |
| Sensors | none; exynos9610-chub in our tree | gta4xl CHUB driver + A51 hub firmware, which the installer takes out of the stock kernel image | M | - | ✔ |
| Grip sensors | none | samsung-gtactive3 | S | - | ? |
| Cameras | none; no IMX582, IMX616, HI1336 drivers | gta4xl raw capture; GC5035, DW9808 from samsung-gtactive3 | L | - | ✔ |
| Video codec | s5p-mfc has v12 (Tesla FSD); ours is v12.2 and takes the stock firmware. Works, Firefox included through our FFmpeg copy. Left: clocks and power domain (always on), drop the VP9 setting when Firefox ESR is newer than 153 | vendor driver; omnipha/linux-samsung-s10-exynos9820 at 9eced5dd6 (v13, works) | S | - | ? |
| NFC | nxp-nci, with a supply and a clock added in our tree | [snap] device tree, map220v | S | user space: neard | ✔ |
| Fingerprint | none | TrustZone-owned | XL | - | ✘ |
| Modem | none; exynos9610_modem (remoteproc) in our tree | map220v drivers/misc/modem_v1, mcu_ipc ([re/modem.md](re/modem.md)) | XL | firmware from the owner's stock package; the NV data is in EFS: the owner allowed the phone to read that one file (2026-12-25) | ✔ registers in the network (3G) through ModemManager; next a real call and text, sound in calls, LTE with another SIM |
| GNSS | none; exynos9610-gnss in our tree | map220v drivers/gnss_if; the firmware only with Samsung's gpsd and a few Android libraries from the owner's stock files | L | the modem: the GNSS radio is in its RF chip ([re/gnss.md](re/gnss.md)) | searches once the modem runs; a position is still to be seen |

**What to expect against Sailfish.** Wi-Fi, Bluetooth, display, touch,
charging and USB have mainline code for this phone; USB is better than
theirs. Audio, sensors and cameras work there through Android blobs and need
real driver work here. Calls, SMS and fingerprint do not work there either.

**The speaker lead.** linux-a51 gave up on the speaker because a TAS2562 at
0x4c never answered. Its DT says REV01, and REV01 boards carry an RT5510 at
0x34: ours probes it there (HARDWARE.md, this unit). samsung-gtactive3 plays
through the same amplifier without the DSP firmware. That is a pattern, not a
drop-in: its ABOX is the 9810's, with other registers and the amplifier on
UAIF1 (ours is on UAIF2).

## Next three steps

On Mobian (branch `debian`) the phone becomes a home server (the owner, 2026-12-26): 1. the owner connects from Windows and logs in to
Tailscale; 2. server basics: charge limit, no sleep, SSH with keys, firewall; 3. a full charge at 9 V. SIM, 4G and cameras wait. What follows is the postmarketOS port's list.

Phases 1 to 7 are done: Duranium runs from userdata and took an A/B update
(2026-12-23, STATUS.md).

0. Before publishing: ask for a disk passphrase at the first start. Now the root opens with an empty one
   and docs/INSTALL.md promises otherwise (AGENT-HANDOFF.md). The fix belongs in the image recipe
   (the wizard skips when a password slot exists, and the empty one counts).
1. Publish: the owner decides about the signing key as a repository secret and
   the first push of `pmos/**` (it makes CI build and publish dev images).
   Until then updates come from local files.
2. Finish what is half done on Duranium: a wall charger, a microSD card, suspend,
   roaming, headset mic and buttons, grip sensors. First a long sleep on battery
   (what it costs per hour).
3. Modem: calls and texts tried for real, sound in calls (re/modem.md); the installer has to bring the ACPM plugins from the stock kernel; USB host
   and power delivery. Satellite GPS is dropped: the owner does not use it (2026-12-25).
