# Agent handoff: Samsung Galaxy A51 (read this first)

A coding agent keeps this file current: what is true now, what is next.
Newest state on top; trim history that no longer matters. Facts that live
elsewhere (config.toml, docs/STATUS.md, git log) are linked, not copied.

## State 2026-12-22 11:50 +07 (Claude)

- Device: Android 13 A515FXXU5GVK6, Magisk, bootloader unlocked, on the
  Windows adb server of the owner's PC (WSL2 shares it; the phone is not
  attached to WSL itself). **Nothing of ours is installed, nothing was
  written to it.**
- Incident: `firmware-snapshot --root` read debugfs `clk_summary` and the
  stock kernel panicked and rebooted; Android came back by itself. Debugfs is
  now behind `--debugfs`; the second run was clean.
- Done: research (docs/research/), `scripts/init-device`, config.toml,
  HARDWARE.md, PLAN.md, STATUS.md; committed and pushed on the owner's word.
- Local only: `firmware/snapshot/SM-A515F_A515FXXU5GVK6/` (live DT, dmesg,
  boot/dtbo/recovery/vbmeta images, vendor tree). Its boot.img is the
  Magisk-patched one.
- Trees: `src/linux-a51`, origin github.com/baoanh1123/linux-a51, HEAD
  7961f73996236609f4a063e79384efaaa22a9b9f, unmodified, not built.
- Kernel (owner's wish: latest stable, functions kept): `src/linux-a51-7.3`,
  a git worktree of that clone, branch `a51-7.3`, HEAD 09486e37d. Published
  on the owner's word at https://github.com/PTKDrake/linux-a51 (remote
  `ptkdrake`, default branch `a51-7.3`, full upstream history).
  `src/linux-full.git` is the full bare clone; the worktree is shallow. No
  kernel aport export yet, because an export makes CI publish dev images. c1ef08e7a merges linux-a51 into v7.3.10 with both histories; on top:
  Exynos 9610 ADC, charger temperature window, hypervisor and seclog
  reservation, reboot modes, watchdog takeover, RT5510 (driver from
  samsung-gtactive3), defconfig. Everything builds (gcc 14.2, output
  `build/work/kbuild-a51-7.3`). **Never booted.** Rewritten by hand in the
  merge: exynos-mailbox, exynos-acpm, dw_mmc. Look there first if power, CPU
  frequency or microSD misbehave.
- Bring-up loader: `bootchain/bringup.sh src/linux-a51-7.3 OUT` builds
  uniLoader + kernel + `initramfs/init.c`, RAM only; last output in
  `build/work/bringup-out`. No driver for storage, PMIC, charger, CPU clocks
  or panel is in it (checked in System.map). The console was tried on the PC
  (upload, run, memtest), USB and the watchdog were not. The BOOT
  image, packed with the stock boot.img, is `build/work/bringup-boot.img`,
  **never flashed**.
- Stock firmware: `firmware/stock/A515FXXU5GVK6-XXV/` (CSC A515FOLM5GVK6),
  images in `img/`. Checksums and AVB signatures are good; dtbo and recovery
  are identical to the phone's, vbmeta too apart from a 64-byte trailer; boot differs only by the Magisk patch (kernel and
  ramdisk), its DTB section is the same. `bootchain.enabled` stays false.
- CI after the push of 2026-12-22: check, images (nothing to build) and
  bootchain pass; pages fails because `pmos/sysupdate-public-key.asc` does not
  exist until `scripts/new-signing-key` is run (the owner's step).
- The author's defconfig never enabled SND_SOC, which silently drops ABOX and
  with it the Wi-Fi/Bluetooth driver, on 6.18.58 too. Fixed in our branch.
- Defaults left in config.toml, on purpose: `android.tested_*`,
  `userdata_f2fs_*`, `installer.required_firmware` (decide with the Wi-Fi
  and audio drivers), `project.maintainers`, `update.fingerprint`
  (`scripts/new-signing-key`). docs/INSTALL.md keeps its placeholders until phase 6.
- Offline tests (2026-12-22): config 9, firmware 8, installer 51, all pass.
  Debian packages neither lpmake nor avbtool: both are in `/usr/local/bin`,
  from the android-tools 37.0.1 source (github.com/nmeum/android-tools; needs
  `-DANDROID_TOOLS_USE_BUNDLED_FMT=ON`, Debian 13's fmt is too old). The owner
  does not want Docker used.
- Open: [PLAN.md](PLAN.md), next steps 1 and 3: prove the way back, then
  flash BOOT and test (step 2, packing, is done).
- Waiting for the owner: a yes to restart into Download mode; usbipd in an
  Administrator PowerShell (`bind --force`, then `attach --wsl`) once the
  phone shows up as 04e8:685d; later, a separate yes for the first flash.

## Who / what

- Device: Samsung Galaxy A51 (SM-A515F), Exynos 9611
- Repo: https://github.com/PTKDrake/PMOS-SM-A515F (config in `config.toml`)
- Mission: postmarketOS Duranium with every piece of hardware working and
  verified on the device; signed images per UI, rebuilt automatically on
  postmarketOS publishes; the port maintains kernel, drivers and device
  packages only.

## Standing rules

See `CLAUDE.md` and `.claude/rules/`. Device rules from the owner go here,
in their words, with the date.

- 2026-12-22, owner: mainline is the goal; erasing all of Android is allowed
  if needed ("cho phép xóa toàn bộ android nếu cần"). Protected partitions
  are not part of that.
