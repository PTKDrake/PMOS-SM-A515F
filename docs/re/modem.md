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

With the NV data loaded and slot 2 in its normal state, messages about a network came (0x0805, 0x0803), and 2.2 s after the
modem was told to begin the ACPM firmware stopped answering Linux (~test18, 2026-12-25, kernel log 1177.6 s). Every later start of
the modem then hung after command 2, CPU and GPU voltages could not change any more, and a GPU reset ended in a panic.

Stock does two things we do not [K, snap]:

- `drivers/soc/samsung/acpm/acpm.c` loads two plugins into the ACPM's memory and attaches them: `exynos9610_acpm_fvp.fw`
  (id 2, rates and voltages) and `exynos9610_acpm_tmu.fw` (id 4, temperature) [snap 0.92 s]. The ACPM's table of plugins names
  the file and the address. This would also explain why it does not answer DVFS requests for us.
- `cal-if/acpm_dvfs.c` listens on a channel on which the ACPM asks for a memory rate; on the phone it asked for 1352 MHz
  and went back to 419 MHz while the radio worked [snap from 16.45 s].

That one of these stops the ACPM is likely, not proven.
