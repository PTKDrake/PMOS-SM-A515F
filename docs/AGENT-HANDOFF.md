# Agent handoff: Samsung Galaxy A51 (read this first)

A coding agent keeps this file current: what is true now, what is next.
Newest state on top; trim history that no longer matters. Facts that live
elsewhere (config.toml, docs/STATUS.md, git log) are linked, not copied.

## Mobian, 2026-12-29 14:49 +07

- **Ghostty (the owner installed 1.4.0) cannot use the phone's GPU**: it wants OpenGL 4.3, panfrost has 3.1 on the Mali-G72, and with the version forced the shaders do not link
  (no storage buffers in vertex shaders). On the phone only, not in a package: `/usr/local/bin/ghostty` and a menu entry in `/usr/local/share/applications` let the CPU draw it (llvmpipe, 2 threads).
  Works in the RDP desktop, but it redraws all the time: about a quarter of a core at 755x435, **nearly two cores maximised at 2560x1600, also idle**; cursor blinking, vsync, shader animation and the
  title bar make no difference. For daily use another terminal is better.

## Mobian, 2026-12-29 13:46 +07

- **The phone's screen asked for a password again and again** (the owner): "System policy prevents Wi-Fi scans". With an RDP session open polkit counts the programs of the phone's
  own desktop to that session too, which has no seat; Settings, open on its Wi-Fi page since 11:38, asked for every scan, and 39 prompts from before 1.15 were left in Phosh's queue.
  Restarting NetworkManager cancelled them all, the page works; the rule of 1.15 answers Settings with yes, so they do not come back.
  Other actions that polkit allows only at the phone may still ask there once while an RDP session exists.

## Mobian, 2026-12-29 13:40 +07

- **"Wi-Fi networks" in the RDP desktop's menu finds and joins other networks** (`samsung-a51-rdp` 1.16, installed, `debian/files/rdp/wifi`), in place of the scan that the driver
  refuses while connected: it leaves the network, scans, joins again (17 and 18 s in two runs, 16 to 26 networks) and lists what it found. When a network cannot be joined it goes back to the one before
  (tried with a wrong password for the owner's network, the test profile is gone afterwards), and also when nobody chooses *Keep* within 3 minutes, as the PC may not reach the new address.
  The window was tried in the owner's desktop with invented networks. **Not tried**: really changing to another network, and whether a connected PC survives the interruption (nobody was connected).

## Mobian, 2026-12-29 11:55 +07

- **Wi-Fi could not be changed from the RDP desktop** (the owner): its session has no seat, so polkit wanted a password nobody asked for, or refused.
  `samsung-a51-rdp` 1.15 (installed) lets members of `sudo` scan, join, save networks and switch the Wi-Fi (`debian/files/rdp/polkit.rules`); switching off all networking stays refused.
  Checked with `nmcli` inside the owner's own desktop session: permissions, a scan, a connection added and deleted. The menu itself and a change of network were not tried.
  Leaving the Wi-Fi the client came through ends the remote connection.
- **While connected, the list shows only the network in use**, on the phone's screen as well: the driver refuses every scan then (`wlbt_cfg_scan`), as the firmware
  never runs such a scan and holds the data back meanwhile. Seen today: every scan since the join refused with -16. Another network can only be found after disconnecting,
  which a remote user cannot do (13:40 has a way). Open: why the firmware does not scan while associated, as it does under Android.

## Mobian, 2026-12-26 22:31 +07

- **Open, new and serious: the power firmware (ACPM) hung once**, 485 s after the start of 22:14 (`logs/test-runs/2026-12-26-acpm-hang/`, not in git). Its own log ends inside a read of PMIC
  register 0x1b of bank 1: `mfd0_ipc` without the `mfd_ipc-` that ends every other one. From then on channel 2 takes nothing (tx front 0, rear 1): CPU and GPU cannot change voltage, the CPU stays
  slow and the GPU loses jobs, the desktop stands still for 10 s at a time. Not in the two boots before. A restart cleared it (22:33). Why is not known;
  the readings before it were voltage changes of the CPU and GPU like thousands of others, during repeated logins with a test user.
- **Login to the RDP desktop took 40 s with KWin** (the owner, 22:15): KWin never reports to xfce4-session, which then waits 8 s for it and for each of the four parts after it.
  `rdp-session` now starts the window manager itself (`samsung-a51-rdp` 1.14, installed): after a restart the last part starts 2.9 and 3.5 s after the X server
  (two logins with a test user), the picture is complete 14 s after the client started at the latest.
- **Restart in Xfce's menu does nothing but log out**: polkit wants a password for a session without a seat and `pkexec` is not installed. Proposed to the owner: `systemctl soft-reboot` for that button,
  as a real restart waits for the power key at the bootloader warning. Not tried yet.

## Mobian, 2026-12-26 21:50 +07

- **KWin manages the windows of the RDP desktop** (`samsung-a51-rdp` 1.13, `debian/files/rdp/wm`), xfwm4 steps in when it fails (tried: KWin killed). Installed; the owner's desktop
  keeps xfwm4 until the next Log Out and login. New frames a second, YouTube at 60 a second, 2560x1600, FreeRDP over Wi-Fi with a test user, and the GPU at its highest clock all the while:

  | | maximised | full screen |
  |---|---|---|
  | xfwm4, as before | 49-54 | 19-20 |
  | KWin without its compositor (the default) | 53-60 | 27-30 |
  | KWin with it (*Window effects* in *Display*) | 28-39 | 17 |

  KWin's sync and refresh settings, EGL and the GPU timing make no difference with the compositor on; copying only the changed part (`KWIN_USE_BUFFER_AGE=0`) helps a little.
  Turning the compositor off and on while Firefox runs leaves its picture standing, so there is no automatic change for full-screen windows. KWin takes about 175 MB and
  kglobalacceld 40, xfwm4 took 41. Its packages want the QML modules of `kcmutils`, `kitemmodels` and `milou` without depending on them: without them overview and tiles do not open.
- **"Remote only" really turns the panel off now, or shows a desk clock** (device package 1.19). Before, the panel was black but on: whenever a program closed the display's DRM device last,
  the kernel lit it again with the empty console. `a51-power-key.service` now keeps the device open (not as its master); seen in the kernel's state: off, and still off after others closed the device.
  The clock (`debian/files/a51-clock`, switch *Desk clock* in the app) draws into the framebuffer once a minute, follows the light and the way the phone stands, and moves a little against burn-in.
  Read back from the framebuffer and from the kernel's state; Phosh came back after `@wake`. **For the owner**: look whether the clock stands upright when the phone does.

## Mobian, 2026-12-26 19:45 +07

- **The router's 5 GHz pauses are gone since the owner restarted it** (19:35): 5 of 9000 pings over 30 ms, the longest 40 (before: 27-58 of 1000, up to 180). Before that
  the owner had switched DFS off in the router; the page shows it off, yet the radio uses channel 60 with 160 MHz, a radar channel. The pauses were still there after saving and gone after
  the restart, so either the setting only took effect then or the restart itself helped: not told apart. If the stutter comes back, look at DFS and restart the router.
  RDP over this Wi-Fi has not been measured again.
- **The phone stayed off the Wi-Fi after that restart**: the router went away during the handshake, NetworkManager took the key for wrong and waited for somebody to type it.
  `a51-wifi-again.timer` (device package 1.18) looks every two minutes and joins again, except where the user disconnected. The script brought the phone back from exactly this state;
  the timer has not seen a real router restart yet.

## Mobian, 2026-12-26 18:50 +07

- **The GPU converts the RDP picture** (`debian/xorgxrdp/nv12-on-gpu.patch`, xorgxrdp `+a51.3`): it writes NV12 straight into the memory shared with xrdp
  (udmabuf over a sealed memfd; `/dev/udmabuf` now belongs to group `render`). Capturing a 2560x1600 frame takes 7 ms instead of 22. Without udmabuf the CPU does it
  as before. The same YouTube video (60 a second) in Firefox, FreeRDP: **57.6 new frames a second over the USB cable, longest answer 21 ms**. No frame is repeated to look faster.
- **What still stutters is the 5 GHz radio of the owner's router, not the phone.** Every 2.000 s it is slow for about half a second (30-58 % of the pings, up to 180 ms).
  The rhythm keeps its phase when the phone leaves and joins again, is not there on 2.4 GHz of the same router, and the PC's own Wi-Fi card on the same channel has it at the same moment.
  No difference: the phone's power save, one-antenna, idle-lite and roaming settings (tried live, put back), Bluetooth off, priority packets. The radio is
  busy 11-13 % and set to 160 MHz, which reaches into the radar channels; a scan by the router fits, but its settings have not been seen.
  **For the owner**: 80 MHz, a fixed channel (36-48 or 149-161) and no automatic channel search, then measure again.
- **Six frames on their way to the PC instead of two** (`XRDP_GFX_FRAMES_IN_FLIGHT`, `samsung-a51-rdp` 1.12): over that 5 GHz 49.5 instead of 45.8 frames a second (two runs each, alternating) and
  half as many pauses over 30 ms. 2.4 GHz with two: 48-53, longest answer 64 ms instead of 217.
- Odd widths and heights had a green last column or line: gone (xrdp `+a51.3`; 1501x901, 1916x1053).
- **Installed, on the normal port 3389.** Killing the main process of the real xrdp kept the owner's desktop and sesman. That desktop still has the old X server module:
  it is faster after the next Log Out and login. The test port 3390 goes away with the next start of the phone.

## Mobian, 2026-12-26 17:10 +07

- **The video codec encodes the RDP picture** (`debian/xrdp/`, xrdp `0.10.7-1~bpo13+1+a51.1`): 7 ms and 4 ms of processor time for 2560x1600, x264 took about
  47 and 93. YouTube at 2560x1600, FreeRDP over Wi-Fi, one run each: 37-43 frames a second against 21-25, xrdp at 25 % of a core against 149 %. 48-50 dB on test
  pictures up to 3840x2160. Odd sizes, reconnecting and x264 when the codec cannot be opened work. x264 also stays for slow lines, the codec is
  used without a bandwidth limit. ffmpeg's own `h264_v4l2m2m` crashes with raw input; the code here talks to the driver itself.
  The owner has seen it from Windows (smoother, not yet smooth); installed at 18:30, above.
- **xrdp can start anew without sesman** (`RestartMode=direct`): `systemctl kill --kill-whom=main -s KILL xrdp` cuts the
  connection but keeps the desktops (seen at 18:30). `systemctl restart xrdp` still loses them.
- **"Black after login"** (the owner, 16:30) was Xfce's start: 10-12 s in eleven logins, while other things ran. The root window now gets a colour at once
  (`samsung-a51-rdp` 1.11, not seen yet). A lost X server without a session is now closed too; it was tried on the one that was left.

## Mobian, 2026-12-26 16:45 +07

- **One RDP desktop for each user** (`samsung-a51-rdp` 1.9): the policy no longer looks at the client's colours; five connections with other sizes and
  16, 24 and 32 bits, one of them while another client was connected, all came to the same desktop. sesman (0.10.7) forgets its sessions when it
  is started anew: the next login then closes the lost desktop and its programs. So an update of xrdp ends the desktop.
- **`xrdp-sesrun` for a user who has a session crashes sesman** (`logout_pre_session` without a sesexec): do not use it for that. It happened in this test,
  so the owner's desktop of 16:17 (display :13) is a lost one: it lives as long as it stays connected. sesman now starts again by itself.

## Mobian, 2026-12-26 16:30 +07

- **No sound over RDP, two causes** (`samsung-a51-rdp` 1.8): the restart of xrdp fell into the owner's new login, sesman forgot that session and
  made a second one, and both had a sink called `xrdp-sink`: the sound went to the empty one. That session is closed, and the sinks
  now carry the number of their display (from the next login on). And Phosh, when it ends, restarts the user's D-Bus and PipeWire with it,
  Firefox then stays silent until the page is loaded again: skipped now while an RDP desktop runs (Phosh on and off again, PipeWire kept its process).
  A silent stream reaches the socket of the right session; nobody has listened yet. **Never restart xrdp right after a logout.**

## Mobian, 2026-12-26 16:20 +07

- **Video over RDP: from 9.5 to 26-30 frames a second** (YouTube, 2560x1600, FreeRDP over Wi-Fi; in the first half minute, while the page loads, 15-24).
  The stages waited for each other while the processor was two thirds idle. Four changes: the colour conversion of `xorgxrdp` in NEON
  (29 to 6 ms a frame, same bytes), a second buffer so that a frame is captured while the last one is encoded (both in `debian/xorgxrdp/`),
  three threads for x264, and X server and encoder on the fast cores only (`samsung-a51-rdp` 1.7). What is left: reading the frame back from the GPU.
  Not tried yet with Windows' client. The owner's session has it after the next logout (`a51rdpnew` then restarts xrdp once).
- **The panel in "Remote only"**, again: logind gave the display controller's node back to its group with every login, so now its group is taken
  away instead of the mode (device package 1.17). One new desktop started without lighting it. **The owner's finger on the power key** brought Phosh back (16:04).

## Mobian, 2026-12-26 13:55 +07

- **A new look for the desktop over RDP** (`samsung-a51-rdp` 1.6, installed; the owner found Xfce's own ugly): Orchis, Inter, the phone's wallpaper,
  one bar with Whisker menu and Docklike, shadows (xfwm4 takes 6 % of a processor during a video). Seen at 1920x1200 and 2560x1600 with a new user.
  Whoever has the old look gets it at the next login, the old files go to `~/.config/xfce4/old-look`. **The owner has not seen it yet.**
- **The panel stays dark in "Remote only"** (device package 1.16): every new RDP desktop opened the display controller and closing it lit the panel.
  Its device node is now closed to users in that mode; two new desktops started without lighting it, the power key's way back works.

## Mobian, 2026-12-26 13:35 +07

- **"Remote only"** (device package 1.15, `samsung-a51-rdp` 1.3, installed; the owner's question): switches Phosh, the login screen and the panel off
  and keeps that over starts. Memory in use with one RDP desktop: 1.8 to 1.9 GB with Phosh, 0.9 GB without. Off, on, and the power key (its event made
  up) tried several times with the owner's RDP connection up all the while; the unit for the start tried by hand, **not in a real start**.
  `a51-boot-ok` confirms such a start by NetworkManager and the power key's service. **Phosh is off now.**
- PipeWire stops with Phosh, which cut the sound over RDP; `rdp-sound` connects again.
- Killing `phosh` by hand saves little: greetd puts its login screen there, which is Phosh too.
- The program for the PC on the cable (`remote/`) needs Phosh and rests in this mode.

## Mobian, 2026-12-26 13:25 +07

- **The size of things over RDP** (`samsung-a51-rdp` 1.1, installed): the owner connected from Windows (2560x1600) and found that Xfce's Display
  dialog does nothing; xorgxrdp takes sizes only from the PC. Now text, panels and icons follow the screen (150 % there) and *Display* offers other
  sizes. Tried with FreeRDP: resizing its window changes the desktop at once, to 1500x1000, and the size of things with it. Resizing the window of
  Windows Remote Desktop is not tried.

## Mobian, 2026-12-26 13:20 +07

- **The Tailscale app has accounts like the one for Android** (device package 1.14, installed; the owner's wish): add another, an alternate server
  (Headscale) or an auth key, change between them, log out. Tried with Headscale 0.29.9 on the phone and a second `tailscaled` beside the owner's:
  login by key and by page, two accounts, back from a login that waits, off and on. Test parts removed.

## Mobian, 2026-12-26 13:05 +07

- **Two apps of ours** (`debian/files/apps/`, device package 1.12, installed): *Home screen* (what is on Phosh's home screen and in the dock, new
  entries for programs, scripts and websites) and *Tailscale* (log in, on and off, addresses). Python and libadwaita, no Flatpak: Trayscale and Pins
  exist only there. Checked in a headless phoc of the phone's size: showing, hiding, new entries; Tailscale with a made-up `tailscale`
  (login page, on, off). Not tried: a real login, the owner's finger, picking a file or an icon.
- **Firefox was not on the home screen** since the change to Mozilla's build (other name than `firefox-esr`): it is now, also in the dock.
- **Next**: as below.

## Mobian, 2026-12-26 12:10 +07

- **New direction: the phone becomes a home server** (the owner, today); SIM, 4G and cameras no longer matter much.
- **Remote desktop works** (`logs/test-runs/2026-12-26-rdp/`): xrdp 0.10.7 with Xfce, packages `samsung-a51-rdp` 1.0 and device package 1.10, installed.
  FreeRDP over Wi-Fi: H.264, reconnect, another size, sound sink, YouTube in Firefox; the GPU draws. Not tried: a Windows client, the clipboard,
  sound by ear, files from the PC. glamor logs 8 "program not linked" errors at every start, without visible effect.
- xrdp answers on every network the phone is in; there is no firewall yet.
- **The user was renamed** with home and data (uid 1000 kept). Tailscale is installed, the owner still has to log in.
- The partitions of the internal storage no longer show in file managers (`70-samsung-a51-partitions.rules`).
- **r36 runs and is confirmed**, r35 is the way back.
- **Next**: 1. the owner connects from Windows and logs in to Tailscale; 2. server basics: charge limit, no sleep, SSH with keys, firewall;
  3. a full charge at 9 V. A restart still waits for the power key at the bootloader warning.

## Mobian, 2026-12-26 11:55 +07

- **Fast charging works** with the owner's CUKTECH AD1404U: 9 V, 2.36 A into the battery, twice the PC's port
  (`logs/test-runs/2026-12-26-fast-charging/`). Power delivery is in `sm5713_typec` (r35), without the kernel's TCPM; no AFC.
- r35 runs and is confirmed (r33 was the way back). **r36** (a crash when unbinding the Type-C driver) and device package 1.9
  (`sac`, shows the charging) are installed and start with the next restart; r35 is then the way back.
- **Next**: 1. the GPU in the panel and btop, a sound; 2. a night asleep on battery; 3. a full charge at 9 V.

## Mobian, 2026-12-26 11:15 +07

- **The battery ran empty over the night; the cause is fixed on the phone** (`logs/test-runs/2026-12-26-night-battery/`): gsd-power's "Suspending soon"
  lit the screen every 7 min 45 s and started its own timer again, so the phone never slept. It keeps quiet on a handset, and nothing told it that
  this is one. Now `/etc/machine-info` does on the phone; `chassis-type` is in the device tree of `a51-7.3` for the next kernel (r34, not built).
- **Sleep by the idle timer works**: 4 of 4, the longest 5 min 22 s, woken by the clock and the power key. It comes 15 min after the last touch, on
  battery only. Not measured: hours of sleep and what they cost; the owner's next night shows it (UPower's history, the journal).
- **r33 runs and is confirmed** (r32 is the way back), with phosh a51.5 and btop a51.1. The real GPU counter is not checked yet.
- **Fast charging**: the owner's charger is an "AD1404U", nothing found about it. Its port and "Output" line are asked.
- **Next**: 1. the GPU in the panel and btop, a sound; 2. a night on battery; 3. fast charging (AFC or PD, by the charger).

## Mobian, 2026-12-25 23:50 +07

- **The load of the GPU can be seen** (the owner missed it in btop and in the panel). Kernel r33 (`a51-7.3` at 9224d704c) has a counter
  `/sys/bus/platform/drivers/panfrost/11500000.gpu/busy_time_ns`. Phosh a51.5 shows it in the panel's bar (`debian/phosh/usage-gpu.patch`), and
  btop a51.1 has a Mali backend (`debian/btop/panfrost.patch`; Debian builds btop without GPU support on arm64). In btop the GPU is in the
  processor's box, key 5 gives it its own.
- Both were checked with a made-up counter on r32 (panel on a virtual screen at scale 2 and 3, btop in a terminal), **not yet with the real one**.
- **Installed, not started**: r33 (r32 runs, is confirmed and is the way back) and phosh a51.5.
- **Next**: 1. after the restart: the GPU in the panel and btop, a sound; 2. the owner's swipes on the new home screen; 3. compass field strength.

## Mobian, 2026-12-25 23:10 +07

- **Firefox was slow for two reasons** (log `logs/test-runs/2026-12-25-firefox-speed/`, measured on r30):
  1. Debian's build has no profile-guided optimisation. Mozilla's Firefox 162 shows a YouTube page in 10 s instead of 15 s, and still decodes H.264 on
     the chip. It comes from Mozilla's apt repository (device package 1.8: source, key, pin for `firefox` only).
  2. The GPU hung for half a second at a time on heavy pages: Mesa's transaction elimination, **also in Mesa 26.1.6**. `PAN_MESA_DEBUG=nocrc` for the
     whole session (device package 1.8): 0 hangs in 8 runs, against 1 to 8 in each run without.
- **Kernel r32** (`a51-7.3` at af479767c) **runs and is confirmed** (`mobian-a51_20261225155750`; r30 is the way back): the display no longer maps
  buffers of the GPU just to refuse them (the `swiotlb buffer is full` lines). r31 was never started; its sound fix is in r32.
- **After the restart** (r32, device package 1.8, Firefox 162): vnexpress.net scrolls at 56 to 62 fps from the first pass (38 to 49 before), YouTube
  shows its list after 9.0 to 9.7 s, no GPU timeout and no swiotlb line in the journal. Not noted: whether the PC program was connected (it costs GPU).
- **`firefox-esr` is removed.** The owner's profile was copied to `a51.default-release` for 162; the old one (`kouauioy.default-esr`) and
  `profiles.ini.esr`, `installs.ini.esr` stay for a way back. They can go once the owner is content.
- The image build (`debian/build`) takes Firefox from Mozilla too; a whole image was not built with it yet.
- **Next**: 1. hear a sound on r32; 2. the owner's swipes on the new home screen; 3. compass field strength.

## Mobian, 2026-12-25 22:00 +07

- **Keyboard and mouse on the port work** (r30, the owner; log of 21:52 to 21:54: a mouse and a keyboard, both USB-C to USB-C and full speed, found within
  a second to five, with their input devices). r30 runs and is confirmed.
- **The audio DSP's page fault has a cause**: its firmware reads the Bluetooth mailbox (0x119d0000) by its physical address; Samsung's driver maps that
  page at probe (abox_bt.c), ours did not. Fixed in **kernel r31** (`a51-7.3` at e761c09d1), installed, not started
  (`mobian-a51_20261225145640+3`; r30 is the way back). The fault came once; days without it are the only proof.
- **Next**: 1. start r31 and hear a sound; 2. the owner's swipes on the new home screen; 3. compass field strength.

## Mobian, 2026-12-25 21:55 +07

- **Accessories on the port: two causes found, fixed in kernel r30** (`a51-7.3` at 25eaeec2e), installed, not started
  (`mobian-a51_20261225145052+3`; r29 runs, is confirmed and is the way back). Not tried with an accessory yet.
  1. The data switch never closed for an accessory: manual mode is bit 2 of CFG1 (0x68), the driver wrote it to CNTL (0x05). Shown with the PC on the
     port: "open" through 0x05 changes nothing, through 0x68 it cuts the link.
  2. `GUCTL1.DEV_FORCE_20_CLK_FOR_30_CLK` stayed on in the host role: "Host halt failed, -110". With the bit off the controller halts.
  The owner's keyboard and mouse are USB-C to USB-C, with the cable that also carries the PC link. r28 and r29 found neither (21:24, 21:31, 21:38).
- **The phone restarted three times during these tests**: two crashes were mine (a wrong address in a test module; a debugfs file the sm5713 drivers
  left behind, fixed in r30). **The third is a bug of its own, open**: `exynos-sysmmu 14920000: 14a50000.abox: [READ] PAGE FAULT at 0x119d0014`,
  then "Unrecoverable System MMU Fault!" (r29, 21:40:45): the audio DSP read an address that is not mapped, and the kernel panics on it.
- **Next**: 1. keyboard and mouse on r30; 2. the audio DSP's page fault; 3. the owner's swipes on the new home screen.

## Mobian, 2026-12-25 21:15 +07

- **Swipes failed because of a second finger that is not there**: the touch chip reports a contact at rest at x 1065 to 1069 (11 pixels from the side,
  y about 2100), for minutes. The filter of r26 only took the outer 4 pixels. Kernel r29 (`a51-7.3` at af937e8f1) holds back what starts within 20
  pixels until it moves 12 inwards. Measured with its module on the running r28: 84 interrupts a second, no contact on the desktop. A hand that holds
  the phone is not ruled out as the source. Taps in the outer 1.2 mm no longer count.
- **r29 is installed, not started** (`mobian-a51_20261225140731+3`); its touch module already runs. r28 is the way back.
- **A switch for the touch in the panel** (`debian/phosh/touch-switch.patch`, udev rule in device package 1.7). Checked: off, on, and back on by itself
  when the display goes off (power key).
- phosh a51.4 is installed; the session runs a build of the same source but for one icon.
- The new home screen, dock and resource bar run on the phone (session restarted 21:07).
- **Next**: 1. the owner's swipes on the new home screen; 2. keyboard and mouse on the port; 3. compass field strength.

## Mobian, 2026-12-25 20:50 +07

- **Phosh a51.3 is installed, not started** (needs a session restart; a Rust build of the owner may run in their terminal). New in
  `debian/phosh/switcher-home-resources.patch`: the running apps and the app grid are two pages (large cards with name and round corners; "close all";
  a button and a swipe on the dock change the page), favorites in a dock below both, and a bar in the panel with processor, memory, temperature and
  storage, read only while the panel is out.
- Checked on a virtual screen on the phone (headless phoc, upright and turned): both pages, the page button, "close all", typing to search, the panel.
  **Not checked: anything by touch** (swipe on the dock, pulling the page down, swiping a card away).
- **Next**: 1. look at these by touch after the restart; 2. keyboard and mouse on the port (r28 runs); 3. compass field strength.

## Mobian, 2026-12-25 20:30 +07

- **r28 runs and is confirmed**; r26 is the way back. Seen on the screen: the settings button opens Settings, Orchis in the panel, the overview and
  Settings; the scale (300 %) and the direction came back after a real restart. Waits for the owner: a keyboard or mouse on the port.
- The display logs `swiotlb buffer is full` a few times (2026-12-25 20:25, r28); nothing seen on the screen, not looked into.
- The owner asked for a better home screen and app switcher; the choice between changing Phosh's and another shell is with them.

## Mobian, 2026-12-25 20:25 +07

- **Installed, not started: kernel r28** (`mobian-a51_20261225132144+3`, `a51-7.3` at ac4f90e14) and phosh a51.2; r26 runs and is the way back. The
  restart waits for the owner (a Rust build runs in their terminal, and a start needs the power key).
- **A keyboard and a mouse on the port do not work on r26** (the owner; log of 17:59 to 18:10): the port becomes a host, 5 V is on, the root hub comes up,
  no device ever appears. The USB PHY had no pull-downs on D+ and D- for the host role and VBUS forced valid; Samsung's driver sets both per role
  (`phy_exynos_usb_v3p1_config_host_mode`). r28 does too. **Not tried yet.** One unplugging at 19:21 raised no accessory event at all; if that was an
  accessory, detection has a second problem.
- **The keyboard on the screen stays away while a PC is connected** (device package 1.6): `remote-screen` sets `ignore-hw-keyboards` to false for that
  time. The switch was seen to follow the connection; the button in the program still opens the keyboard.
- **A settings button in the panel** (`debian/phosh/settings-button.patch`), next to the power button; not seen yet, needs the session restart.
- **Next**: 1. after the restart: keyboard and mouse on the port, the button, Phosh's Orchis colours, the display scale; 2. compass field strength;
  3. fast charging, once the charger is known; 4. sleep on battery.

## Mobian, 2026-12-25 19:28 +07

- **Kernel r26 runs** since 19:23 (a8cfda144): desktop and USB console in about 40 s, no failed unit, confirmed to the boot loader; r25 is the way back.
- **The ghost touches are filtered**: in 40 s the chip raised 95 interrupts and one contact reached the desktop, which moved like a finger.
- **Compass calibration is kept over a restart**: saved at 19:23:44, loaded at the next start, read back the same. The compass itself is not
  right yet: the hub still reports accuracy 0, and the field reads 1.0 gauss where about 0.45 is expected (magnet or PC nearby, scale, or the
  calibration not applied: open).
- **A pulled cable is no problem**: the owner changed the cable (19:22), console and remote control came back by themselves; 33 MB/s to the
  phone, input limit 2.4 A, the port offers 3 A. The owner uses the new remote control.
- **The display scale is remembered** (device package 1.5, `debian/files/a51-display-scale`): Phosh applies the choice in Settings but forgets it with
  the session. Saved after 10 s, set again when the session starts; one that crashes the compositor is not tried twice. Tried by restarting the service (3, 2, back to 3);
  a real restart is still to come. 300 % stays the scale of a first start.
- The owner asked for something better than Phosh: Plasma Mobile 6.3.6 is in Debian 13 (350 packages), not installed, their choice.
- **The owner chose the Orchis look** (19:53, `debian/theme`): apps and icons have it; Phosh's own part (`phosh-material.css`, only parsed so far, never seen)
  shows after the next session start, which waits because the owner was compiling in the terminal.
- **Waits for the owner**: the charger (USB-A or C, its "Output" line).
- **Next**: 1. compass: the field strength, away from the PC; 2. fast charging, once the charger is known; 3. sleep on battery.

## Mobian, 2026-12-25 18:40 +07

- **Kernel r26 is installed, not started** (`mobian-a51_20261225103255+3`, `a51-7.3` at a8cfda144): it waits for the owner, a start
  needs the power key. r25 runs and is the way back.
- **The phone froze at 17:27 from ghost touches**: the panel presses by itself at x 0 to 3, y about 115, several times a second.
  r26 holds back a contact that starts within 4 pixels of a side until it has moved 24. The same module, loaded live: none in 10 s.
- **Do not swap the touch module live while it reports touches**: the compositor keeps them ("Touch point already tracked") and every swipe is
  dead until the session restarts (`rm -f /run/greetd.run; systemctl restart greetd`). That was the owner's "swipes do not work"; fixed.
- **Wi-Fi in Settings kept spinning after it connected: a bug of GNOME Settings 48, not of the driver.** The row shows the state of the
  *connection* but looks only when the *device* changes, and NetworkManager reports the device first (100, then 0.5 to 0.8 ms later
  ActiveConnection 2, measured twice at 18:32). `debian/gnome-control-center/wifi-row-state.patch`, installed; the row now ends at
  "Connected". Worth sending upstream.
- **New remote control** (`remote/`, replaces the viewer in `build/work/a51cast`, which is off the phone): tried through the page's own input
  at 18:35: swipe from the bar, wheel both ways, keys, Vietnamese text, copy and paste both ways, files both ways, screenshot, video with sound, sound,
  rotation, reconnecting. Not tried: pinch, dropping files, full screen, a pulled cable. The file is in the owner's Downloads; their own test is open.
- **The USB console comes back after usb0 was away** (an accessory in the port): that is a udev "move", not an "add"
  (`debian/files/75-samsung-a51-usb.rules`; tried twice by taking the gadget off its controller, before and after).
- **An accessory turned the port into a host by itself** (17:59, the owner's): usb0 went and came back. What the accessory did was not tested.
- apt uses `mirror.bizflycloud.vn`, the fastest from here (8.7 MB/s, 0.04 s), then two fallbacks.
- **Compass**: accuracy reached 3 at 17:59, but the driver has no calibration to keep yet.
- **Waits for the owner**: a restart into r26; which charger they have (USB-A or C, its "Output" line).
- **Next**: 1. r26: start, ghost touches, compass over the restart; 2. fast charging, once the charger is known; 3. sleep on battery.

## Mobian, 2026-12-25 17:22 +07

- **Kernel r25 runs** since 17:00 (`a51-7.3` at e077911d9, pushed to `ptkdrake`; confirmed to the boot loader; the way back is
  `mobian-a51_20261225092154`, r24). The IOMMU warning of the second start is gone: the IOMMU driver registered before the
  IOMMU core, so the codec got its IOMMU only when its driver bound. H.264, HEVC and VP9 decode like the CPU on r25 (100 frames each, 17:21).
- **Compass calibration: in the driver, not proven.** The hub's calibration is kept over a restart
  (`in_magn_calibration`, `a51-compass.service`, `in_magn_accuracy` 0 to 3). So far the hub reports accuracy 0 and no calibration:
  the phone has to be turned in figure-eights. `magwatch` (a transient unit, two hours from 17:06) logs changes.
  iio-sensor-proxy offers no compass, so no app uses it yet.
- **One unit failed at this start**, `NetworkManager-wait-online`: the office's DHCP server offered two addresses that other
  devices hold (they answer ARP), and the phone declined them, correctly. Wi-Fi then hung in "connecting" until the connection
  was started again by hand; why it did not try again itself is open.
- **The home bar is three times as high** at a scale of 100 % (Debian's phosh 0.46 rebuilt with `debian/phosh/home-bar-height.patch`,
  installed 17:18): 48 device pixels at any scale instead of 15 logical ones. Tried with injected touches: holding its upper edge
  opens and closes the keyboard; right at 100 % and 300 %. With a finger: ask the owner. An update of phosh from Debian replaces it.
- **The viewer on the PC follows a turned screen**, picture and touch, both landscape ways (17:00 at the latest; `build/work/a51cast`, not in git).
- The display scale is the owner's: they set 100 %. It was 200 % after this start; ask whether 100 % should be the default.
- **Fast charging, not started**: the facts are in HARDWARE.md. AFC or PD first depends on the owner's charger (asked).
- **Next**: 1. compass: figure-eights, then accuracy, field strength and a restart; 2. fast charging, once the charger is known;
  3. sleep on battery.

## Mobian, 2026-12-25 16:30 +07

- **The phone runs Mobian 13** (Debian 13, branch `debian`, directory `debian/`, how it works: `debian/README.md`) since 16:10. The first
  start reached the desktop in 41 s and was confirmed to the boot loader. Same kernel as ~test21 (r24). The owner wants full root and Debian
  stable; this branch is the one to work on, `main` stays the postmarketOS port.
- **Seen working**: display and GPU (Mesa 26.1.6 from backports), touch, Wi-Fi, apt, Bluetooth (19 devices in a scan), speaker (a message
  tone the owner heard), the four sensors, the charger's state, the USB console, the viewer on the PC (`a51-cast`, rebuilt for glibc). The
  codec: H.264, HEVC, VP8 and VP9 give the same frames as the CPU (200 each), and Firefox decodes 1080p60 H.264 through it.
- NFC works too (the owner, 16:23). The clock keeps clear of the camera since 16:24: Debian's gmobile looks for panels in another resource path.
- The microphone and playback: the owner heard their own voice with `mictest`, which makes it louder (16:27).
- **Not tried on Mobian**: headphones, sleep, the modem (its service is off, as before), playback in Firefox for
  longer, a fallback after a failed start.
- **Second start** at 16:28: 39 s, no failed unit, the entry `a51-uki` wrote was confirmed to the boot loader. The kernel log has one warning not
  seen at the first start: `drivers/iommu/iommu.c:654 __iommu_probe_device`, from the codec's driver binding before its IOMMU was
  ready (a race at boot). The codec still got its IOMMU and decodes like the CPU (H.264, HEVC, VP9, 200 frames each). The order is to be fixed in
  the kernel.
- **postmarketOS is deleted from the phone** (16:29): its root and home, and the ~test19 and ~test21 entries. `/mobian` is alone on the root file
  system; its four /usr and verity partitions (p2 to p5) are left, unused. The test scripts are in
  `/var/lib/a51-test/from-postmarketos`. What a failed start falls back to is the older Mobian entry (`mobian-a51_20261225090746`), with
  the same root: a broken root file system has no second system any more.
- Fixed on the way: the torch lit as a notification light, the on-screen keyboard hidden by the viewer's virtual one, the screen off
  after a minute (now five).
- Put off by the owner: USB accessories, the SIM.

## State 2026-12-25 14:42 +07

- **postmarketOS Duranium (Phosh) is the owner's running system**, in userdata
  (sda32: nested GPT, ESP, two verity slots, encrypted root). It is a set-up
  device: never rewrite the root, deliver A/B updates. It runs ~test21 in the Balanced power mode (the owner set it);
  ~test19 is in the other slot as the way back (STATUS.md, `logs/test-runs/2026-12-23-duranium/`).
- **How to update it**: `LOCAL_VERSION='<version>~testN' scripts/build-image
  --ui phosh --channel dev`; copy usr, usr-verity (zstd) and .efi to the phone;
  copy /usr/lib/sysupdate.d/{10,11,20}*.transfer to a directory in /run with
  Type=regular-file, Path=that directory, and Path=/dev/loop0 for the two
  partition targets; `/usr/lib/systemd/systemd-sysupdate --definitions=DIR
  --verify=no update`. Tell the owner before the restart: it needs the power key
  at the bootloader warning.
- **The start was measured and shortened** (test log of ~test9, "Start"): on the phone only, the boot menu
  waits 1 s instead of 5 (`/boot/loader/loader.conf`), greetd logs the user in without a password (the
  owner's wish while the port is developed; `[initial_session]` in `/etc/phrog/greetd-config.toml`)
  and Phosh starts unlocked (`/etc/systemd/user/mobi.phosh.Shell.service.d/50-unlocked.conf`): it starts without any password, seen at 15:01.
  In the device package r8 (on ~test13 and later), not tried: the greeter's 5 s wait after a login.
- **The disk opens with an empty passphrase** (checked 2026-12-25), so the encryption protects nothing yet. systemd-repart
  makes the root with an empty key (`Encrypt=key-file`, no key given), and the first-start wizard
  (`systemd-cryptenroll-firstboot.service`, `--prompt-suppress=password`) counts that key as a password and never asks:
  its first start took no time (journal, 2026-12-23 08:51:29). The owner wants no password while the port is
  developed. To fix before publishing (PLAN.md); to set one by hand, not tried:
  `systemd-cryptenroll --password --wipe-slot=empty /dev/disk/by-partlabel/pmOS_root`.
- **Reach it**: root shell over USB, telnet port 2323 at
  `fe80::57:aff:fe00:1%<ifIndex>` from Windows (the index changes). After a crash
  the next start is the bring-up Linux (port 23, pstore readable there), the
  one after it postmarketOS again. /etc is a noexec overlay, /usr read only.
- **Test files still on the phone**: `/var/lib/a51-test` (`cast` is in use), `a51-cast.service` (screen
  and control from the PC, sources in `build/work/a51cast`, not in git),
  `gnss/` (gpsd and its test scripts, started by hand), `modem/` (`start.sh`, `hold.py`), `a51-usb-current.service` (sets the charger's input limit to what the USB-C
  port offers, up to 2400 mA, and the charge current to the level the owner
  picks in the app Dòng sạc, now 2000 mA; from ~test17 on the driver follows the port and the service only sets the level) and
  `a51-sound-watch.service` (restarts the sound server on an interrupt storm;
  remove it when its journal stays empty for some days).
- **Kernel**: `src/linux-a51-7.3`, branch `a51-7.3`, HEAD d623145ff, exported
  into the aport (r24, in ~test21) and pushed to `ptkdrake`. Never write the GPU's devfreq settings
  on an image before ~test2: it panics.
- **~test8 runs** since 2026-12-24 09:33 (`logs/test-runs/2026-12-24-test8-mfc/`): busy threads go to the A73.
- **The video codec plays YouTube in Firefox** at 1080p60 on ~test10, as shipped
  (`logs/test-runs/2026-12-24-test9-codec/`). To see whether a video uses it, look at
  the `codec` line of /proc/interrupts.
- **Wi-Fi had no traffic for some minutes after that start**, on a 5 GHz access point (same log); fine
  after it roamed to 2.4 GHz. The owner says that network is overloaded: not a driver task.
- **Wi-Fi scans no longer get stuck** when a network is joined during a scan: 1eedb2497, proven on ~test11 (same log).
- **Videos go on after their end, a loop or a seek** on ~test12 as shipped (11e635d13, ffmpeg r102; same log).
- **The battery temperature is the real one** since ~test13 (32.2 °C, the same as the charger's sensor).
- **Phosh knows the camera hole** from the image since ~test13 (device package r8); worth sending to gmobile upstream.
- **Idle cores power down (C2)** on ~test14, `logs/test-runs/2026-12-24-cpuidle/`. To turn it off:
  `echo 1 > /sys/devices/system/cpu/cpuN/cpuidle/state1/disable`. ~test15 passed the 10 min soak too (29 rounds).
- **The GPU's late interrupts were our CPU rate change** (same log), fixed in fc23c4f28. The one real GPU timeout
  on ~test12 is probably the same but was never caught: unit `a51-gpu-watch` (transient, gone at a restart) keeps watching.
- **Videos do not drop frames** (same log, "Dropped frames, solved"): 3 to 5 of about 480 at 1080p60 on ~test15. The 200
  counted before came from the test, which started Firefox with a new profile each time: its first-run work holds
  its main thread. Measure with `dropab.py` (`warm`). Never swap exynos9610-cpuclk.ko live, it crashed the phone.
- **The phone sleeps and wakes by itself** (same log, "Sleep"): 11 of 11 real sleeps of 15 s on ~test15, then 3 of 3 through
  `systemctl suspend` on ~test16, ended by the alarm of the clock in the PMIC (rtc-s2mpu09). ~test16 takes the
  system time from that clock 4 s after the start; the SoC's own RTC is off there. Before a sleep test load
  `/var/lib/a51-test/wdtkeep.ko` (source `build/work/wdtkeep`) and raise systemd's watchdog to 70 s: it then
  counts on in the sleep and a hang resets the phone.
- **~test17 runs** (2026-12-25 10:25, same log): the charger driver reads 3 A from the USB-C port and sets 2400 mA at 3.7 s
  without the service, GPU ready at 5.0 s (6.8 s before), no failed unit, blessed.
- **~test18 runs** (2026-12-25 10:44, no failed unit, blessed): microphone and
  buttons of a wired headset (rt5665 reports "Headset Mic Jack" and play/voice/volume keys, thresholds from the stock
  tree; sound profile entry "Headset"). Control, keys and profile are there without a plug and the built-in microphone is
  still the default; with a headset untested, the owner does it later.
- **Automatic brightness works** in Phosh (checked 2026-12-25 at about 100 lux: 9 to 29 of 255). The setting
  `org.gnome.settings-daemon.plugins.power ambient-enabled` is off, as the owner had it.
- **~test19 runs** (2026-12-25 11:20): no failed unit, blessed; NFC as shipped reads the owner's card. ~test18 is the way back.
- **The modem registers in the network** (re/modem.md; `logs/test-runs/2026-12-25-nfc-modem/`): slot 1, calls and SMS over 3G, 60 s
  with the owner's yes, then off. The owner allowed the phone to read `nv_data.bin` from EFS (2026-12-25): read-only mount,
  straight into the modem, no copy, nothing written. The radio needs the ACPM's two plugins, or the phone crashes minutes later.
  They are in `/var/lib/firmware` on the phone, cut from the owner's stock kernel (`firmware/re-work/`, offsets in the test log).
- **The phone never slept on battery**: the noon test (12:50 to 13:39, screen off) shows no sleep and 212 mA. The charger drivers
  told nobody that the cable was gone, so UPower kept "on mains" from the start and the 15 min timer for battery never ran. Fixed in
  2b4f612da; in the image since ~test21. To repeat: cable out,
  screen off, 1 to 2 h; read `battlog.txt` and `upmon.txt` in `/var/lib/a51-test`. The battery use asleep is still not measured.
- **From ~test20 on** the driver attaches the
  plugins and loads the NV data. On ~test19 the modem must not be started without the test modules
  `acpm_attach.ko` (id=2, then id=4, after each restart) and `modem-nv.ko` in `/var/lib/a51-test`; the script is `flightprobe.py` there.
- **LTE and data: the network refuses them to this SIM** (reject cause 7, re/modem.md); calls and SMS register over 3G in every run.
  Waits for the owner: has this SIM a data plan, does 4G work with it in another phone?
- **The modem works with ModemManager** through our bridge (device package r11: `modemd.py`, `modem-nv.sh`, `samsung-a51-modem.service`,
  **off by default**; re/modem.md). Not in ~test21 yet. Waits for the owner: a real text and a call, and whether the service stays on for good.
- **~test21 runs** since 14:35 (kernel d623145ff, r24; ~test19 is the way back). The USB port can be a host, proven without an accessory
  only (logs/test-runs/2026-12-25-usb-host/). The owner skipped the accessory test and put the SIM question off: do not ask again, wait.
- **Rules for the modem**: order flight mode for **both** slots at
  their first message. The owner agreed (2026-12-25) to registration tests on slot 1 without
  asking each time, radio off afterwards; ask before a call, an SMS or mobile data.
- **Satellite GPS is dropped** by the owner (2026-12-25).
- **Next**: a long sleep on battery (what it costs per hour). `a51-battlog` (transient) writes /var/lib/a51-test/battlog.txt
  every minute while awake; the owner was asked to unplug the phone for 1 to 2 hours. The picture after the sleeps is normal (owner).
- **To watch**: one GPU job timeout and one codec lock message in Firefox on ~test12 (same log, "Heat").
- **The touchscreen presses by itself** at the left edge, a third from the top, 4 times a second (same log):
  broken hardware. The owner wanted it left alone (2026-12-24) until it froze the phone; filtered since r26 (above).
- **Our FFmpeg copy** (`pmos/aports/community/ffmpeg/README.md`) must follow Alpine's version, or video goes back to
  the CPU. Never load the codec driver after `mfctest` without a restart: it crashed the phone once.
- **~test7 runs well** (`logs/test-runs/2026-12-24-test7-youtube/`): chip voltages, headphone detection.
- **YouTube stopped after a minute** because the phone's time zone was UTC; it is set to
  Asia/Ho_Chi_Minh now. A fresh install starts with UTC again.
- **GPU hang under glmark2** (`logs/test-runs/2026-12-23-gpu-voltage/`): Debian's Mesa 25.0.7, not
  the kernel; the owner's `~/.local/bin/debian` now sets `PAN_MESA_DEBUG=nocrc`, and `~/.local/bin/glmark2`
  runs it on the system Mesa. The owner wants no lower GPU rate as a workaround.
- **Not pushed**: the commits since 2026-12-23 in this repo. A push of `pmos/**`,
  `config.toml` or `ci/**` makes CI build and publish. Waits for the owner: the
  secret SYSUPDATE_SIGNING_KEY, that push, a try with a wall charger and one
  with a microSD card.
- **GPS searches now that the modem runs** (`docs/re/gnss.md`), no satellite indoors. The owner
  does not want the test under open sky (2026-12-23): do not ask again, it waits until they bring it up.
- The modem's image is in `/var/lib/firmware/samsung/a51/modem.bin` on the phone. Do not use `modem/start.sh` and `hold.py` there:
  with the driver of ~test19 they start it without calibration data. A crash ends in the bring-up Linux.
- **Never read registers through /dev/mem that Samsung's source does not name**:
  two crashes today.
- After a WSL restart: `sh build/work/atools/binfmt.sh`, or mkosi fails with
  "Exec format error". Builds run with a memory limit (systemd-run --scope
  -p MemoryMax=8G) and JOBS=8.
- Next steps: PLAN.md, "Next three steps": publish, the half-done blocks (first
  the sleep, above),
  GPS when the owner wants it.
- Known, not fixed: callaudiod crashes at every start; the
  charge current is 500 mA from the boot chain until that service raises it.

## Before: state 2026-12-23 08:08 +07

What still helps with the bring-up Linux; the storage and the BOOT entries
below are older than the section above.


- **Linux 7.3.10 boots on the phone** (first try, 2026-12-22 13:54): tar 3
  through Odin into BOOT. Console over USB NCM, RAM test passed (STATUS.md).
  Reach the
  console from Windows, `fe80::57:aff:fe00:1%<ifIndex>` port 23: in WSL's
  mirrored network the interface loses its address after some minutes.

- **The storage reads** (2026-12-22, tar 5 = `bringup-storage-boot.img`,
  UFS that only reads, STATUS.md). Linux 7.3 needs `lanes-per-direction = <1>` in the DT
  (the first try, tar 4, stopped there). The errors about queries idn 0xd and
  0x3 in dmesg are the read-only lock at work. The console's `write` says
  "ok" for a block device because the write is only cached; look in dmesg.

- **Display, brightness and touch work** (2026-12-22, STATUS.md), loaded as
  modules. Storage is read only and every driver a module; Android needs tar 1 back
  (`FRAGMENTS="bootchain/bringup-storage.config bootchain/bringup-modules.config"`).
  Touch: `put` and `insmod` melfas_mss100.ko, then `evread /dev/input/event1`.
  Display: drm_dma_helper.ko, panel-samsung-ea8076.ko, unbind
  `ca000000.framebuffer` from simple-framebuffer, exynos9610_drm.ko, in that
  order. A new build of a module needs no flashing; a panic ends in Download
  mode, from where Vol Down + Power starts BOOT again. The console's
  `reboot normal` restarts into BOOT too (the owner allowed the agent to use it
  on 2026-12-22, that day only). Pstore was empty after a panic, so stream
  `cat /dev/kmsg` on a second connection while loading a module.
- **Wi-Fi scan, Bluetooth, GPU, PMIC, battery and charger work** (2026-12-22,
  STATUS.md), each loaded by hand on tar 7. The phone charges in the bring-up
  Linux once sm5713_charger.ko is in (regmap-i2c, exynos_adc, fuelgauge and
  muic first). Wi-Fi: bluetooth.ko and its libraries, then exynos9610-wlbt.ko
  `load_firmware=1`, with mx140.bin and the three .hcf files from the owner's
  /vendor/etc/wifi in /lib/firmware/mx140. GPU: exynos-mailbox, acpm-protocol,
  s2mpu09-regulator, exynos9610-g3d-pd, gpu-sched, panfrost. Tools (iw,
  btmgmt, kmscube) come from an Alpine root unpacked over / in RAM; `run` has
  no script support, use `run /bin/sh FILE`.
- **U-Boot runs on the phone** (2026-12-22 17:22, first try): uniLoader starts
  it, it reads the UFS, then resets into the bring-up Linux. Build with
  `CHAIN=1 bootchain/bringup.sh`. uniLoader starts Linux instead after a
  watchdog reset or with Volume Down held. U-Boot's log: `memcat 0xc8f00008
  LEN`, LEN from `peek 0xc8f00004`; uniLoader's record: `dump 0xc8fff000 32`.
  U-Boot cannot write to the storage (`CONFIG_SCSI_READ_ONLY`). It must stay
  away from 0xa0000000 (voltage table) and the hypervisor's ranges:
  `exynos9611_a51_dram_banks()`. The build in BOOT starts U-Boot at every
  boot, so reaching Linux takes two presses of the power key.
- **systemd-boot and a UKI start on the phone** (2026-12-23 08:05, tar 19):
  U-Boot boots a disk image from RAM over EFI, Linux reports "EFI v2.11 by Das
  U-Boot" and finds the UFS as before; nothing was written to the phone.
  Repeat: `put` disk.img and a51_ramdisk.ko (both in `build/work/atools`,
  `efi/` and `rdsk/`; `efi/mkdisk.sh` makes the image), `insmod` with
  `dry=1` first (ends in EAGAIN on purpose), then without: it copies the
  image to free RAM and restarts, one press of the power key. `env=FILE`
  replaces U-Boot variables for that boot, no flashing (not tried on the
  phone). Traps: S-Boot writes to 0xc8ffe000 at every start; `bootefi
  ADDR:SIZE` forgets the boot disk; `crc32 -v` refuses a CRC that starts with
  0 (`efi/fixcrc.py`). The script runs in QEMU too
  (`logs/test-runs/2026-12-23-boot-chain/qemu`).
- **BOOT holds tar 20** (flashed 2026-12-23): U-Boot that starts the disk in
  userdata, and the bring-up kernel.
- **Headphones** play (hw:0,1; the speaker is hw:0,0). Set "Stereo1 DAC MIXL
  DAC L1 Switch", "Stereo1 DAC MIXR DAC R1 Switch" and "HPO Playback Switch"
  on, and "Headphone Playback Volume" (0-15) low: it starts at 15.
- **Microphones** record from hw:0,1. Main: "RECMIX1L/R BST3 Switch", "Main
  Mic Switch", "IN3 Boost Volume"; second: BST4, "Sub Mic Switch", IN4. For
  both: "Stereo1 ADC L/R Mux" = ADC1 L/R, "Stereo1 ADC L1/R1 Mux" = ADC and
  the "Stereo1 ADC MIXL/R ADC1 Switch" on. The boost starts at 0 (-12 dB) and
  is far too quiet there; 47 (+23 dB) was usable.
- **Suspend**: s2idle works and the power key wakes the phone. The first real
  sleep (67 s, 2026-12-22 16:01) left the panel flickering orange without a
  picture, and blanking did not bring it back. **Seen once, cause unknown, not
  fixed**: two more real sleeps (39 s, 75 s) brought the picture back (owner
  looked), the second after replaying the bad boot's order (three tests before
  the display driver, PM call tracing). So did blanking and the platform stage
  for 5 and 67 s and with a key press; 30 more platform cycles were judged by
  the frame counter only. If it happens again, leave the phone as it is and
  read `/sys/kernel/debug/148b0000.display-controller/trigger` twice: is
  frame_count moving (62/s is normal)?
  A batch of peeks over 0x148e00b4-0x148e00dc, 0x14811000-c and 0x148b0000-1c
  reset the phone: do not repeat it with the peek module.
- **UFS after a sleep** is clean (tar 16). The replay timeout on every resume
  came from our own read-only guard: it refused the queries that turn
  background operations off, so the core kept the link on while VCC went off.
  Fixed in f511d90da. Reset, PHY and delay changes (tar 13 and 15) did nothing.
  The error counters: `/sys/kernel/debug/ufshcd/13520000.ufs/stats`.
  UFS writing is still locked. The 3-5 s before tasks restart were the console
  printing PM call tracing; without it 0.6 s.
- **Tar 11** = `build/work/bringup-torch-boot.img` (2026-12-22
  15:54): eight cores, CPU frequency, WPA by default, speaker, torch
  (/sys/class/leds/white:torch), vibrator (gpio-vibra.ko). Unloading
  snd-soc-simple-card after a replay oopsed on tar 9 (NULL pointer, not
  understood): do not swap audio modules live. The owner wants test sounds
  quiet: half.wav, a peak of 1 % of full scale.
  Audio order: snd core modules, exynos9610-abox, codecs, simple-card,
  exynos9610-dispaud-pd last, `abox_boot=1` and calliope_*.bin in
  /lib/firmware. Keep `abox_verbose` off: its log makes I2C time out.
- Every restart stops at the bootloader's unlock warning until somebody
  presses the power key (owner, 2026-12-22): tell them before restarting.
- Fixed for 7.3 and this phone (kernel branch): DPU and DSIM are one module,
  the DSIM bridge has its state hooks, the panel is taken over instead of
  reset, the HS clock starts after the panel reset, DCS reads no longer hang.

- Device: Android 13 A515FXXU5GVK6, Magisk, bootloader unlocked, on the
  Windows adb server of the owner's PC (WSL2 shares it; the phone is not
  attached to WSL itself). Only BOOT was
  ever written, with Odin (below).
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
  a git worktree of that clone, branch `a51-7.3`, HEAD be7e48b08. Published
  on the owner's word at https://github.com/PTKDrake/linux-a51 (remote
  `ptkdrake`, default branch `a51-7.3`, full upstream history).
  `src/linux-full.git` is the full bare clone; the worktree is shallow. No
  kernel aport export yet, because an export makes CI publish dev images. c1ef08e7a merges linux-a51 into v7.3.10 with both histories; on top:
  Exynos 9610 ADC, charger temperature window, hypervisor and seclog
  reservation, reboot modes, watchdog takeover, RT5510 (driver from
  samsung-gtactive3), defconfig. Everything builds (gcc 14.2, output
  `build/work/kbuild-a51-7.3`). The full kernel has **never booted**, only
  the bring-up configuration. Rewritten by hand in the
  merge: exynos-mailbox, exynos-acpm, dw_mmc. Look there first if power, CPU
  frequency or microSD misbehave.
- Bring-up loader: `bootchain/bringup.sh src/linux-a51-7.3 OUT` builds
  uniLoader + kernel + `initramfs/init.c`, RAM only; last output in
  `build/work/bringup-out`. No driver for storage, PMIC, charger, CPU clocks
  or panel is in it (checked in System.map). The console was tried on the PC
  (upload, run, memtest), USB and the watchdog were not. The BOOT
  image, packed with the stock boot.img, is `build/work/bringup-boot.img`
  (tar 3).
- Stock firmware: `firmware/stock/A515FXXU5GVK6-XXV/` (CSC A515FOLM5GVK6),
  images in `img/`. Checksums and AVB signatures are good; dtbo, recovery
  and vbmeta are identical to the phone's; boot differs in kernel and ramdisk
  (Magisk), its DTB section is the same. `bootchain.enabled` stays false.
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
- Open: [PLAN.md](PLAN.md), next step 3: provoke a watchdog reset, then
  Wi-Fi.
- Download mode (2026-12-22, read only, nothing flashed by heimdall): entered with
  `adb reboot download` it fails USB enumeration on the owner's PC (two ports);
  entered with the keys it enumerates as 04e8:685d, with an A-C and a C-C cable. From there Vol Down +
  Power returns to Android (seen after the adb entry). usbipd: `bind --force` is done, a new
  entry needs only `usbipd attach --wsl --busid N` (bound: ports 1-1 and 3-1;
  Odin needs them unbound). The phone's PIT is read
  (`firmware/stock/A515FXXU5GVK6-XXV/phone.pit`) and matches the stock one.
- **heimdall 2.1.0 does not work here**: over usbipd it opens a session, then
  gets no answer to the PIT request, and the bootloader hangs until the next
  key entry. The same with a build that sends no empty transfers and no USB
  reset (`src/heimdall`, branch `no-empty-transfers`, uncommitted). A small
  read-only client that also skips the "file part size" request (0x64/5) and
  heimdall's 3 s pause read the PIT at once, so one of these two is the
  likely cause; not tested. In one Download mode entry only the first session
  answered. **Odin works** (2026-12-22, v3.14.1 on Windows,
  `Odin3 v3.14.1.exe` SHA-256 93e57dab07f0...; `Downloads/Odin3_v3.14.1_check`):
  it wrote the phone's own Magisk boot image to BOOT, Android came back, root
  works and BOOT reads back identical. The "3.14.4" from samfw is 3.14.1 with
  changed resources; do not use it. Tars, one `boot.img` each, AP slot, Auto
  Reboot and F. Reset Time only, are in `Downloads/a51-odin` (Samsung files,
  never publish): 1 = Magisk Android (the way back), 2 = stock, 3 = the
  bring-up Linux, 5 = the same with storage, read only.
- The panel shows vertical white stripes on the right in the bootloader too:
  most likely damaged hardware, not a display driver bug.
- KG STATE: Checking (read by the owner on the key-entered screen).
- Never read EFS and the other identity partitions through the console.
- Volume Up in the bring-up Linux restarts into Download mode (2026-12-22).
  Not tried yet: a provoked watchdog reset.
- Waiting for the owner: whether the stripes are old.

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
