# Cellular modem (Shannon 337, inside the Exynos 9611)

How the stock system starts the modem, for `exynos9610_modem` in our kernel.
Sources: [K] = map220v/kernel_samsung_a51-linux at 9941c7a0f25c (GPL-2.0),
[snap] = the kernel log of the owner's phone on stock Android
(`dmesg.txt` of the snapshot), [pkg] = `modem.bin` of the stock package
A515FXXU5GVK6. Nothing here comes from decompiling the modem or its daemon.

## Image

`modem.bin` starts with a table of 32-byte entries: name (12 bytes), offset in
the file, address in memory, size, CRC, number [pkg]. The modem sees its memory
at 0x40000000; Linux has it at 0xed000000 (stock device tree, `modem_if`).

| Part | Address (modem) | Size |
|---|---|---|
| BOOT | 0x40000000 | 0x1cd0 |
| MAIN | 0x40010000 | 0x21e42ac |
| NV (from EFS, not in the package) | 0x47300000 | 0x100000 |
| VSS (voice) | 0x47900000 | 0x55a2a8 |
| shared window with the AP | 0x48000000 | 0x800000 |

BOOT holds a second table at 0xa0 with the layout: own memory 0x7900000, VSS
0x700000, shared window 0x800000, voice parameters 0x200000, log 0x1e00000
[pkg]. Android gives the log's memory back when logging is off [snap], so only
0x8a00000 bytes are needed.

## Start

Order on stock Android, 1.7 s in all [snap]; registers from [K]
`modem_ctrl_ss310ap.c`, `link_device_shmem.c`, `pmucal_cp_exynos9610.h`:

1. Power on through the PMU, if the sequencer (0x11860504) reads 0. The two
   control registers 0x11860030 and 0x11860034 go through SMC 0x82000700,
   functions 3 (read) and 4 (write).
2. SMC 0x82000700 function 2 gives the memory back; the first time it answers 11,
   "not working", which is fine.
3. Copy BOOT, MAIN, VSS, NV.
4. SMC 0x82000700 with 0xed000000, size of BOOT, size of MAIN: the secure world
   checks the signature (150 ms) and locks the memory.
5. Clear the mailbox (0x11920000), set board revision 6 and two SIM slots, write 1
   to 0x14000000: the modem runs.
6. Magic "BOOT" into the shared window, then two messages on channel 0xd7:
   0x900d is answered with 0xa00d, 0x9f00 with 0xaf00.
7. The firmware asks for the rings (command 1); we describe 9 channels and answer
   with command 0xd. It reports that it runs (command 8).
8. Once the programs for calls and for files have opened their channels, command 2.

## NV

Stock Android copies `nv_data.bin` (1 MiB) from EFS in step 3. The owner allowed our phone to do the same
(2026-12-25): partition set read-only, mounted `ro,noload`, read straight into the modem, unmounted. Since bda140368 the
driver does not start the modem without that file. What the modem sends on the file channel is not stored.

The rest of this section is about starts with zeroed NV memory, before that.

On the phone (2026-12-23, ~test5, `logs/test-runs/2026-12-23-modem-gps/`) the firmware
starts all the same: 0xa00d after 0.5 s, 0xaf00 at once, command 1 after 0.8 s,
then command 8 every 0.1 s until both channels are open and we send command 2.
After that it sends messages on ipc0 and ipc1 and, 4 s later, about 60 KB
on the file channel (rfs0), probably files it wants stored; nothing answers it
yet. It keeps running, and the RF chip then answers the GNSS receiver (gnss.md).

## What it speaks: Samsung IPC 4

`umts_ipc0` and `umts_ipc1` (one per SIM slot) carry the IPC messages that the free libsamsung-ipc
(Replicant, GPL-2.0+) knows: length u16, sequence, answered sequence, group, index, type, data. Read-only
questions on ~test18 (2026-12-25, `logs/test-runs/2026-12-25-nfc-modem/`):

| Message | Answer |
|---|---|
| 0x0A01 version, GET 0xff | A515FXXU5GVK6 |
| 0x0A03 serial number, GET 1 | 17 digits, not all zero; whether it is this phone's is not known, contents not shown |
| 0x0101, by itself | the modem is up |
| 0x0507 and 0x0501, by themselves 0.3 s later | a USIM, no PIN wanted, initialised (0x82) |
| 0x0107 phone state, by itself | 2, "normal": **it leaves flight mode on its own** when it has no NV data |

So whoever starts it must send 0x0107 with 0x0001 (flight mode; type EXEC works) first, **to both slots**, each has a radio
state of its own. No registration message (0x0805) came in 12 s.

https://github.com/manoedinata/libsamsung-ipc at bba6a0d adds what LTE data needed on a sibling (Exynos 7570):
0x0808 service domain "CS and PS" and 0x0D14, the attach profile. Its author took them from the stock RIL.

## Power controller (ACPM)

The boot chain leaves two parts of the ACPM firmware out. Its table of plugins (6 entries of 12 words, at the address in
the first word of the initdata) marks them as wanted but not attached (read on the phone, 2026-12-25):

| Id | File | Address in its memory | Size |
|---|---|---|---|
| 2 | `exynos9610_acpm_fvp.fw` (rates and voltages) | 0x9000 | 0x1400 |
| 4 | `exynos9610_acpm_tmu.fw` (temperature) | 0xa400 | 0x1400 |

Stock loads both from its kernel at boot [K `drivers/soc/samsung/acpm/acpm.c`, snap 0.92 s]: copy the file to its address, then on
channel 4 a message with bit 25 and the id in bits 26 to 28. They are in the stock kernel image as they are.

Without them the ACPM stopped answering Linux 2.2 s after the start of a modem whose radio was on (~test18): the modem
hung at every later start, no voltage could be changed, and a GPU reset ended in a panic. With both attached the radio ran for 60 s
without an ACPM error (~test19). `acpm_attach_plugins()` (fa00a8e21) does it when the modem starts.

Channel 5 is not for our DVFS requests, as our device tree says: on it the ACPM asks Linux for a memory rate (stock:
1352 MHz while the radio works, 419 MHz after) [K `cal-if/acpm_dvfs.c`, snap from 16.45 s]. Requests go over channel 0
[snap, clock controller node]. We do not answer channel 5 yet; no harm seen.

## First registration (2026-12-25, ~test19)

Slot 1, radio on for 60 s with the owner's yes, slot 2 in flight mode:

- 0x0107 EXEC 0x0202 switches the radio on, 0x0001 off again; an answer comes at once.
- 2 s later only emergency service (0x0805 status 4); 35 s after the start registered in the home network (status 2) for calls
  and SMS (domain 2) over UMTS (technology 4). No registration for data (domain 3, status 1). 0x0808 already reads 1, calls and
  data (a SET is refused with 0x8003), and 0x080A (network mode) reads 0x0b; The attach profile 0x0D14 is accepted.
- Four more runs on 2026-12-25 (13:50 to 13:58): calls registered each time, after 2 to 39 s, no ACPM error. Data stays refused by the network:
  2.5 s after the start the modem tries LTE and reports domain 3 status 7, then emergency service, and byte 10 of 0x0805, the reject cause, is 7
  (3GPP TS 24.008 and 24.301: GPRS or EPS services not allowed), on UMTS too. 0x0D03 SET 01 00 00 is the order to register for data; the cause was
  seen in the one run that sent it. So this SIM's subscription is the first suspect, not the driver; to tell: another SIM, or this one in another phone.

## User space: ModemManager through an AT bridge (2026-12-25)

`modemd.py` in the device package starts the modem, orders flight mode for both slots and answers AT commands on a socket; ModemManager's
generic plugin does the rest (texts, calls, SIM, registration), so Phosh's own apps need nothing special. ModemManager takes such a socket through
`org.freedesktop.ModemManager1.Test.SetProfile`, which needs `--test-enable`. It crashed once on an empty answer to `AT+CGEREP=?` (1.25.95):
answer unknown commands with ERROR. Learnt from the modem's answers on the phone:

- 0x8001 code 0x8000 is success, 0x8001 an unknown message or length, 0x8005 not in this state (hang up without a call).
- SIM files: 0x0505 is refused in every form tried. 0x0506 GET takes a plain APDU: a zero byte, the length, the APDU (at most 255 bytes); the
  answer is a zero byte, the length, then the data and the status word. A logical channel (00 70 00 00 01) keeps the modem's own selection untouched.
- 0x0A01 GET 01 returns the software version from byte 1 on; other selectors return other fields.
- 0x0803 (serving network) holds the operator number in bytes 3 to 8, as in the library.
- Not tried: 0x0201 to 0x0207 (calls), 0x0401 to 0x0406 (texts); written after the library, the owner decides when. **No sound in calls yet**:
  the modem's voice goes through the audio DSP (ABOX), which needs its own work.

- 0x0701 reports the signal by itself; the bars are in its second byte, 4 to 1 during the test.
