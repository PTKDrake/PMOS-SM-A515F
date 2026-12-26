# Samsung Galaxy A51 (SM-A515F): hardware map

Sources, short names used below:

- **[snap]** this device, `firmware/snapshot/SM-A515F_A515FXXU5GVK6/`
  (2026-12-22, local only): `system/device-tree.dts` (live DT), `dmesg.txt`,
  `cmdline.txt`, `i2c.txt`, `by-name.txt`, `sensors.txt`, `partitions/`
- **[hwmap]** [research/2026-12-22-hwmap.md](research/2026-12-22-hwmap.md):
  the public GPL kernel DTs, with path and SHA per row
- **[id]** [research/2026-12-22-identity.md](research/2026-12-22-identity.md)
- **[main]** [research/2026-12-22-mainline.md](research/2026-12-22-mainline.md)

"?" = not verified. Other A51 units differ (panel, RAM, speaker amplifier):
the values here are for the unit in "This unit".

## Identity

| | | Source |
|---|---|---|
| Models | SM-A515F (sold as /DSN, dual SIM), codename `a51` | [snap] props |
| SoC | Exynos 9611: 4x Cortex-A53 + 4x Cortex-A73, Mali-G72 MP3 | [snap] cpuinfo (0xd03, 0xd09); [main] |
| Stock firmware tested | none yet. Snapshot taken on A515FXXU5GVK6 (Android 13, CSC XXV) | [snap] props |
| Bootloader revision | binary 5 (U5). Newer firmware is U8; going up cannot be undone | [snap]; [id] 2 |
| Samsung GPL source | opensource.samsung.com, SM-A515F; mirrors: ianmacd/a51xx 0e8948ae (Android 11, U4DUB1), batuhantrkgl/android_kernel_samsung_a51 374c980f (Android 13, U7HWF1) | [hwmap] |

## This unit

| What | Value | Why it matters | Source |
|---|---|---|---|
| Bootloader | unlocked: `verifiedbootstate=orange`, `flash.locked=0`, warranty bit 1 | custom BOOT images are accepted | [snap] props, cmdline |
| Root | Magisk, `su -v` says 30.7 (BOOT is patched, not stock) | `partitions/boot.img` is the way back to today's Android, not a stock image | [snap] |
| Board | hw_rev 6 = "A51 EUR OPEN REV01", `dtbo_idx=2` | selects the amplifier and pin variants | [snap] cmdline |
| Panel | **EA8076** (`lcdtype=0x800083`, read back from the DDI) | S6E3FA9 is the other A51 panel: its patches do not apply | [snap] dmesg `ea8076_read_id` |
| Camera hole | round, centre 60 px below the top edge in the middle (x 540), radius 28 px; corners 60 px | the notch path in LineageOS's universal9611-common is the teardrop of other models | pascua28/MintOS `target/a51/overlay` and phhusson/vendor_hardware_overlay `Samsung/a51x` agree; corners: LineageOS android_device_samsung_universal9611-common dbc7da265 |
| Speaker amplifier | **RT5510** at i2c-7 0x34, UAIF2 | TAS2562 (0x4c) is only on hw_rev 7+ | [snap] dmesg, i2c.txt; [hwmap] revisions |
| RAM | 6 GB | the memory map and the hypervisor heap differ from 4 GB units | [snap] cmdline `dram_info` |

## Memory map

| Block | Base | Size | Stock driver | Mainline driver |
|---|---|---|---|---|
| RAM, bank 1 | 0x80000000 | 0x3ab00000 | - | - |
| RAM, bank 2 | 0xc0000000 | 0x20000000 | - | - |
| RAM, bank 3 | 0xe1900000 | 0x1e700000 | - | - |
| RAM, bank 4 | 0x8_80000000 | 2 GiB | - | - |
| RAM, bank 5 | 0x9_00000000 | 2 GiB (6 GB units only) | - | - |
| **uH hypervisor code** | 0x87000000 | 0x200000 | `el2,uh` | reserve, no-map |
| **uH hypervisor heap** | **0x9_7de00000** | 0x2200000 | `el2,uh` | reserve, no-map (4 GB units: 0x8_fe600000) |
| Boot framebuffer | 0xca000000 | 0x9e3400 | s3cfb | simple-framebuffer |
| ramoops (log_pstore) | 0xf9d10000 | 0x200000 | debug-snapshot | ramoops |
| Modem / CP log | 0xed000000 / 0xf5a00000 | 0x8a00000 / 0x1e00000 | modem_if | none |
| GNSS / CHUB / ABOX | 0xfb000000 / 0xfd000000 / 0xe9400000 | 0x800000 / 0x80000 / 0x2800000 | gnss_if, nanohub, abox | see PLAN.md |
| Secure camera / camera | 0xe1900000 / 0xdb900000 | 0x2000000 / 0x700000 | ion | none |
| seclog | 0xc0000000 | 0x80000 | exynos,seclog | linux-a51 does not reserve it: decide with the uH rows |
| sec_debug magic / debug-snapshot | 0x80000000 / 0xf9000000 | 0x1000 / 0x1710000 | debug-snapshot | only ramoops used |
| WLBT (Wi-Fi/BT) | dynamic | 16 MiB | scsc_wifibt | reserved by our DT |

RAM, hypervisor and reserved rows: [snap] `device-tree.dts` (`memory@*`,
`/reserved-memory`). S-Boot adds the two hypervisor regions only to the DT it
builds itself; a loader that starts our static DT loses them (PLAN.md,
risks). Registers (UART, CMUs, pinctrl, UFS, USB, DECON, DSIM, GPU, ABOX,
FIMC-IS, watchdog, TMU, mailboxes), with IRQs: [hwmap] section 1; checked
against [snap] `iomem.txt` for UART, UFS, USB, DECON, DSIM and GPU.

## Buses and peripherals

One row per block of STATUS.md and PLAN.md (RAM: the memory map above).
Bus numbers are the stock kernel's: i2c-7 = 0x11d10000, 8 = 0x11d40000,
9 = 0x138a0000, 10 = 0x138b0000, 11 = 0x138c0000, 12 = 0x138d0000,
13 = 0x13920000, 14 = 0x13930000, 16 = i2c-gpio; a mainline DT numbers them
its own way. IRQ and GPIO: [hwmap] section 2
unless noted. Present on this unit = seen in [snap] `i2c.txt` or `dmesg.txt`.

| Peripheral | Bus / address | IRQ / GPIO | Supplies | Firmware file | Notes |
|---|---|---|---|---|---|
| CPU; CPU frequency; CPU idle, suspend | - | PSCI | BUCK3 (LITTLE), BUCK2 (big) | - | the kernel switches each core's power gate itself (PMU 0x11860000: CONFIGURATION 0x2000 / 0x2200 + 0x80 n; OPTION at +8 needs bit 28; `logs/test-runs/2026-12-24-cpuidle/`); kernel is entered at EL1: no KVM ([snap] dmesg); relative speed at one clock A53 230, A73 480 ([snap] device tree, `energy-data`) |
| Clocks (CMU) | [hwmap] 1 | - | - | - | reading `clk_summary` panicked the stock kernel (2026-12-22) |
| Pinctrl, GPIO | [hwmap] 1 | - | - | - | |
| UART, I2C, SPI (USI) | UART0 0x13820000 | - | - | - | USB-C debug-cable pinout ? |
| Storage (UFS) | 0x13520000, 1 lane | SPI 157 | gpg4-0 | - | Samsung KLUDG4U1EA-B0C1, 128 GB, 4096-byte sectors, HS gear 3 series B ([snap] dmesg; our dmesg 2026-12-22) |
| microSD | dwmmc2 0x13550000 | CD gpa2-4 | LDO35, LDO2 | - | |
| USB-C: gadget; USB-C: host, power delivery | DWC3 0x13200000; SM5713 PD i2c-0 0x33 | gpa2-3 | LDO12-14 | - | USB 2.0 only. The current the port offers: PD register 0x28, bits 0-2 = 1 attached to a source, bits 3-4 = 0 default, 1 1.5 A, 2 3 A (Samsung's GPL sm5713_typec.c; 0x11 read on a PC port, 2026-12-23). Data switch: MUIC 0x25, position in 0x06 (0x09 USB, 0 open), held while bit 2 of 0x68 is set (Samsung's GPL sm5713-muic.c `set_manual_sw`; measured 2026-12-25) |
| PMIC, regulators | S2MPU09, speedy 0x00; S2MPB03 (camera) i2c-3 0x56 | gpa2-0 | - | - | present |
| Real time clock | in the S2MPU09, speedy 0x02 (time 0x05-0x0b, alarm 0x0c-0x12); alarm interrupt: INT2 bit 2 | gpa2-0, level low | - | - | keeps the time while the phone is off. The SoC's own RTC (0x11a20000) is the sensor hub's ("use-chub-only", [snap] device tree): no alarm interrupt at the CPUs. Vendor `rtc-s2mpu09.c`, `s2mpu09-irq.c` (map220v/kernel_samsung_a51-linux 9941c7a0f25c) |
| Display | EA8076 on DSIM0, 4 lanes, command mode, 1080x2400 | rst gpg1-3, TE gpc2-3 | gpg1-2 (1.8 V), gpg2-4 (3.0 V) | - | present; HS clock 1200 MHz ([snap] DT `ea8076`) |
| Backlight | panel command over DSI (AMOLED) | - | - | - | |
| GPU | Mali-G72 MP3 0x11500000 | 65-67 | BUCK5 | - | voltages per chip: ECT `dvfs_g3d` at 0xa0000000, group in the fuse word 0x10009004, table version in 0x1000900c (Samsung's `asv_exynos9610.h`); this unit is group 3, equal to [snap] dmesg |
| Touch | Melfas MSS100, i2c-4 0x48 | gpa0-0 | gpg3-1 (3.0 V) | (flashed in the chip) | present |
| Keys, hall | GPIO | Vol+ gpa1-5, Vol- gpa1-6, Power gpa1-7, hall gpa0-3, second hall (certify) gpa0-2 | - | - | |
| Vibrator | DC motor | gpg2-5 | - | - | on/off only |
| Wi-Fi; Bluetooth | Samsung SCSC "mx140", mailbox 0x119c0000 | 42, 28, 72, 73 | - | `vendor/etc/wifi/mx140*` | not Broadcom |
| Audio: headphones, speaker; Audio: microphones | ABOX 0x14a50000; RT5665 i2c-6 0x1b (UAIF0), its 26 MHz MCLK is XCLKOUT0 on gpq0-1, switched at PMU 0x11860a00 (Samsung GPL `clkout_exynos9610.c`); RT5510 i2c-7 0x34 (UAIF2). The socket is on the codec's JD1 (register 0xf0 bit 4, 0 = plug in) and JD2 (bit 12, 0 with and without a plug; measured 2026-12-23) | codec gpa1-2 | LDO40, LDO42 | `calliope_{sram,dram}.bin`, `rtdsp*.bin`, `AP*_AUDIO_SLSI.bin` | present |
| Battery, charger | SM5713 i2c-1: charger 0x49, gauge 0x71, MUIC 0x25; pack thermistor on ADC 0x11c30000 channel 1 (IRQ 271) | gpa2-2 | - | - | present, rev 6; 4000 mAh. Stock window: no charging from 50 or at 0 degC, reduced from 41 and below 15 degC, 4.35 V ([snap] `device-tree.dts`, `battery,*`). Fast charging in stock: AFC and PD up to 9 V, 15 W (9 V input 1650 mA, charge current up to 2400 mA; `battery,max_input_voltage`, `battery,pd_charging_charge_power` in [snap] `device-tree.dts`); AFC asks for 9 V with 0x46 in the MUIC's AFCTXD, PD messages are at 0x40-0x7e of the PD chip (Samsung's GPL sm5713 drivers, map220v/kernel_samsung_a51-linux at 9941c7a0f25c). PD interrupt gpa2-3, charger thermistor on ADC channel 3. Ours takes PD up to 9 V 1650 mA, else 5 V 2400 mA, up to 2400 mA into the battery; no AFC |
| Flashlight | SM5713 flash LED | torch gpa1-3, flash gpg0-6 | - | - | |
| Thermal | TMU 0x10070000 | 231 | - | - | |
| Sensors | LSM6DSL (SPI), AK09918C 0x0c and TCS3701 0x39 (I2C on gpm4-0, gpm5-0, USI01), all behind the CHUB hub | mailbox 0x11980000, 39 | gpm24-0 | `shub_bl.fw`, `shub_exynos9611_a51.fw` (in the kernel image, not in vendor) | no proximity chip: Android emulates it from touch ([snap] sensors.txt). The I2C clock has to be 30 MHz, S-Boot leaves 100 MHz: too fast for the AK09918 (measured 2026-12-23) |
| Grip sensors | A96T3X6, i2c-16 0x20, 0x21 | gpa2-5, gpa2-7 | gpg2-1 | `abov/a96t356_a51*.fw` (in the kernel image, not in vendor) | present |
| Cameras | IMX582 i2c-10 0x1a, its AF DW9808 i2c-14 0x0c; IMX616 (front) i2c-9 0x1a; HI1336 i2c-12 0x21; GC5035 i2c-11 0x37 and i2c-12 0x3f; EEPROMs i2c-13 0x52, 0x54, i2c-14 0x51, 0x58 | rst gpg1-1, 1-7, 1-4, 0-7, 4-1 | S2MPB03 | `fimc_is_*.bin`, `setfile_*.bin` | all five present |
| Video codec | MFC v12.2 0x12c30000, SysMMUs 0x12c70000 and 0x12c90000 (SPI 181, 183), power domain PMU 0x40a0 (exynos9610-mfc.dtsi, exynos9610-sysmmu.dtsi); H.264, HEVC, VP8, VP9, MPEG-4, no AV1 | 175 | - | `mfc_fw.bin` | |
| NFC | PN547, i2c-8 0x2b (USI02: gpm8-0, gpm9-0) | gpa1-0 (level), VEN gpg0-0, firmware mode gpg1-0, clock request gpa2-6 | LDO39 | `nfc/libpn553_fw.so` | NCI 1.0; 26 MHz reference from XCLKOUT1 on gpq0-0, switched by PMU 0x0a0c ([snap] device-tree.dts, tested 2026-12-23) |
| Fingerprint | Egis ET715, SPI | gpg3-0 | LDO38 | TrustZone | |
| Modem | Shannon, shared memory 0xed000000, mailbox 0x11920000, start 0x14000000 | 40; 75 watchdog | - | `modem.bin` of the stock package (RADIO partition) | dual SIM; start sequence in [re/modem.md](re/modem.md) |
| GNSS | shared memory 0xfb000000, mailbox 0x11a00000, windows 0x13ed0000 and 0x13ee0000 | 43; 27, 79, 81 | - | inside `vendor/bin/hw/gpsd` | the daemon loads 914904 bytes through /dev/gnss_ipc ([snap] dmesg.txt); the radio is in the modem's RF chip ([re/gnss.md](re/gnss.md)) |

Out of scope for now: FM radio (`fm@14ac0000`) and MST (`sec-mst`), both in
the live DT.

## Partitions (GPT)

LUN 0 is `sda`; `sdb` and `sdc` are bootloader LUNs, `sdd1` is `cpefs`,
`sde` (8 MiB, no partitions) ?.
No A/B slots, no fastboot. Order and sizes: [snap] `by-name.txt`,
`partitions.txt`.

| Name | LUN / device | Size | Contents | Installer |
|---|---|---|---|---|
| boot | sda12 | 60416 KiB | Android boot image v2 (Magisk) | **written** (the only one for bring-up) |
| recovery | sda13 | 69440 KiB | stock Samsung recovery (GVK6) | may be written |
| super | sda25 | 6676480 KiB | system, vendor, product, odm | reusable after install |
| metadata, cache | sda24, sda28 | 32768, 204800 KiB | Android | metadata: see INSTALL.md |
| userdata | sda32 | 116690944 KiB | Android data; Duranium's nested GPT goes here | **written** at install |
| efs, sec_efs, cpefs | sda1, sda2, sdd1 | 20480, 20480, 6144 KiB | **IMEI, calibration** | never |
| param, up_param, persistent, steady, misc | sda3, 4, 17, 7, 18 | - | bootloader settings, FRP, KnoxGuard | never |
| dtbo | sda10 | 8192 KiB | 4 board overlays; S-Boot applies one to the BOOT DTB | never |
| vbmeta, vbmeta_samsung | sda22, sda23 | 64 KiB each | signed: must stay stock | never |
| uh, uhcfg, bota, keystorage, blcmd, radio, cp_debug, nad_refer, nad_fw, keyrefuge, keydata, dqmdbg, prism, optics, omr, spu | sda5-31 | - | hypervisor, keys, modem, CSC | never |

The full list is `installer.protected` in config.toml.

## Boot

- BOOT image: header v2, page 2048, kernel 0x10008000, ramdisk 0x11000000,
  tags 0x10000100, DTB at 0x10000000 inside a `dt_table`; board name
  `SRPSG30B005KU` ([snap] `partitions/boot.img`).
- S-Boot ignores the command line in the header ([id] 7).
- vbmeta must stay stock: with BOOT alone modified the phone starts (this
  unit does so today). An unsigned one is reported to stop in Download mode on
  U8; sources conflict ([id] 4), so we never try.
- Download mode: powered off, Vol Up + Vol Down, plug USB in, then Vol Up.
  Recovery: Vol Up + Power. Forced reboot: Vol Down + Power for 7 s ([id] 5).
  Not tried on this unit yet.
- S-Boot applies the board's DTBO overlay to the DTB in BOOT; if that fails, or
  `recovery_dtbo` is set in BOOT, it stops with "DT_LOAD fail" in Download mode
  ([id] 5, 7). See the DTBO risk in PLAN.md.
- One heimdall command per entry into Download mode (one author's report,
  [id] 8; untested here).
- Reboot reason: 0x12345671 in PMU INFORM3 (0x1186080c), written early in boot,
  makes every reset land in Download mode (galaxy-a51-mainline
  `patches/dev/0008`; one author's report, untested here).
