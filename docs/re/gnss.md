# GNSS: what the stock firmware does

Sources: `vendor/bin/hw/gpsd` and `vendor.samsung.hardware.gnss@2.0-impl.so`
(HAL) of A515FXXU5GVK6, the receiver firmware inside gpsd, [snap] dmesg.txt,
Samsung's GPL kernel `drivers/misc/gnss_if` (map220v, PLAN.md), and tests on the
device on 2026-12-23. "K102" is the receiver's own name for itself.

## Hardware / firmware layout

- The receiver (own Cortex-M core, "Kepler") sits in the SoC. **Its radio does
  not**: the firmware reads a chip ID over a SPEEDY bus and knows only Shannon
  cellular transceivers (S915, S925, S935, S937, S938, S955, S960, S5510; table at
  firmware offset 0x1e590, ID read at 0x18ac0). So the GNSS radio is part of the
  modem's RF chip, which the modem starts.
- gpsd carries the firmware: 914904 bytes to shared memory offset 0, 736 bytes of
  patch data to offset 4, start with boot command 2, argument 0x60000001,
  flags 0x28 (`firmware_run_flags` in gps.cfg).
- gpsd asks `/dev/umts_boot0` for the modem's state (ioctl 0x6f27, 4 = online)
  just before it loads the firmware (0x22ae0, called at 0x17f7c). It only logs the
  answer and goes on.

## Interface

- **Rings to the receiver** (`/dev/gnss_ipc`): each message has a 12-byte header:
  start u16, sequence u16, configuration u16, length u16 (header included),
  channel u8 (0), channel sequence u8, reserved u16 (`exynos_ipc.h`).
- **Frame**, on the rings and on the socket alike: `a0 a3`, payload length u16 LE,
  protocol u16 LE (bit 15: a CRC follows), message ID u8, sub ID u8, payload,
  CRC-32 (zlib, over length..payload), `b0 b3`.
- **Protocols**: 0 common, 1 boot loader, 2 OSP (SiRF's One Socket Protocol,
  publicly documented; sub ID 0xff = none), 3 target (HAL to gpsd).
- **Socket**: gpsd listens on the abstract unix socket `GNSSND`; the name is padded
  with zeros to 108 bytes.
- Common 01/01, 12 bytes: the receiver's state; byte 8 is 1 while it runs.
- Target, HAL to gpsd: 04/65 location on (u8); 04/6a position mode (u32 mode,
  recurrence, interval in ms, accuracy, time; u8 low power: 21 bytes); 04/66 start
  (u8); 04/67 stop (u8); 04/69 delete aiding data (u16); 04/6e time; 03/65 reference
  location; 03/68 network state.
- Target, gpsd to HAL: 0a/65 location, 0a/66 satellites, 0a/67 status, 0a/68 raw
  measurements, 0a/74 an NMEA sentence.
  (IDs and field sizes: the HAL's `lookupTable*` data.)

## Sequences

- gpsd waits for the property `service.bootanim.exit` = 1 before anything else.
- To the running receiver: OSP 0x84 asks for the version, answer 0x06
  ("K102_PVT_4.2.1.b_R15_"); 0x65/04 with the interval starts it.

## The radio needs the modem

Without the modem, 0x65/04 stops the receiver at once, every time. Its fault record (shared memory
0x200000) says "SPDY RD FAIL3": the RF chip does not answer. Tried on 2026-12-23
without effect: Wi-Fi idle and busy, and the PMIC outputs that the application
processor does not manage (LDO15-17, 20, 22-32, BUCK10) held on. What is left is
that nobody has taken the RF chip out of reset or set it up: that is the modem's
work.

With the modem started (modem.md, no EFS data; 2026-12-23, ~test5) 0x65/04 is
accepted and the receiver runs: status messages every second for 170 s, twice,
no fault. Indoors it saw no satellite.

## Open questions

- Does it find satellites under open sky, with a modem that has no calibration data?
