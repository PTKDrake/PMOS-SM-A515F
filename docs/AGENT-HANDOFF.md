# Agent handoff: Samsung Galaxy A51 (read this first)

A coding agent keeps this file current: what is true now, what is next.
Newest state on top; trim history that no longer matters. Facts that live
elsewhere (config.toml, docs/STATUS.md, git log) are linked, not copied.

## State 2026-12-22 09:45 +07 (Claude, setup session)

- Device: Android 13 A515FXXU5GVK6, Magisk, bootloader unlocked, on the
  Windows adb server of the owner's PC (WSL2 shares it; the phone is not
  attached to WSL itself). **Nothing of ours is installed, nothing was
  written to it.**
- Incident: `firmware-snapshot --root` read debugfs `clk_summary` and the
  stock kernel panicked and rebooted; Android came back by itself. Debugfs is
  now behind `--debugfs`; the second run was clean.
- Done: research (docs/research/), `scripts/init-device`, config.toml,
  HARDWARE.md, PLAN.md, STATUS.md. Nothing is committed yet.
- Local only: `firmware/snapshot/SM-A515F_A515FXXU5GVK6/` (live DT, dmesg,
  boot/dtbo/recovery/vbmeta images, vendor tree). Its boot.img is the
  Magisk-patched one.
- Trees: `src/linux-a51`, origin github.com/baoanh1123/linux-a51, HEAD
  7961f73996236609f4a063e79384efaaa22a9b9f, unmodified, not built.
- Kernel update (owner's wish: latest stable, functions kept):
  `src/linux-a51-7.3`, a git worktree of that clone, branch `a51-7.3` at
  v7.3.10 with the merge of linux-a51 **in the working tree, not committed**
  (commit it with both parents, v7.3.10 and origin/main, to keep the
  authors' history). `Image`, modules and dtbs build without errors
  (gcc 14.2, output `build/work/kbuild-a51-7.3`). **Built only, never
  booted.** 12 files conflicted; rewritten by hand: exynos-mailbox,
  exynos-acpm, dw_mmc. Look there first if power, CPU frequency or microSD
  misbehave.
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
- Open: the next three steps of [PLAN.md](PLAN.md): prove the way back;
  build the bring-up image; flash BOOT and test.
- Waiting for the owner: charge the phone (9 % at 09:43), download the stock
  firmware for A515FXXU5GVK6, a PC setup that can run heimdall (WSL needs
  usbipd with a forced bind because of UsbDk; a native Linux PC is simpler),
  then the Download mode keys.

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
