# STM32 bootloader

A bootloader for the Nucleo-L476RG, written from scratch in C with no HAL. It
receives a new app over UART, checks it with a CRC-32, and starts it.

**Status:** updates over UART work on a real Nucleo-L476RG, and it recovers from interrupted updates. One slot so far.

## Folders

- `common/` CRC, packets, image header and update steps. Runs on the board and on a PC
- `target/` startup code, linker script, UART and flash drivers
- `bootloader/` main loop and the jump to the app
- `app/` test app that blinks the LED and prints its version
- `tools/` Python scripts to pack an app and send it
- `tests/` PC tests with a fake flash
- `docs/` [memory map](docs/memory-map.md)

## Setup on Windows

Needs `arm-none-eabi-gcc`, `gcc`, `make` and Python on the PATH. Run everything from Git Bash.

```
winget install ezwinports.make
pip install pyserial
```

## Use

```
make test                  # PC tests
make PYTHON=python         # build the bootloader and app
make flash                 # bootloader onto the board, needs STM32CubeProgrammer
python tools/send_image.py COM5 build/app_a.img    # then press reset
```

`make VERSION=2 -B PYTHON=python` builds the app as version 2.

## Tests

- `make test` includes a power cut during every flash operation of an update. A
  partial image never passes the check, and sending it again always works.
- `make test-send` runs the real `send_image.py` against a pretend board, on a clean
  line and on one that damages bytes (Linux only, runs on GitHub).
- `tests/tear_test.py` runs on the real board. It resets the chip in the middle of
  writing the header, to check that half-written flash is refused. It needs its own
  build: `make -f tests/tear.mk flash-tear`. Run `make flash` afterwards to get the normal bootloader back.

## Results on the board

Nucleo-L476RG, Dec 22, 2026. Bootloader size: 1980 bytes.

| Test | Result |
|---|---|
| 200,000 byte image over UART | 28.7 to 29.6 s in 3 runs |
| Image with one wrong byte | Refused, and the next good image worked |
| Reset button at 62,208 bytes | Partial image refused, sending it again worked |
| USB unplugged at 101,632 bytes (real power cut) | Partial image refused, sending it again worked |
| Reset in the middle of the last header write, 41 different times | No damaged header accepted, and a normal update worked afterwards |

The 41 resets, 0 to 120 us into the write:

| Flash afterwards | Count | Bootloader |
|---|---|---|
| Still empty | 6 | Refused |
| Half-written, ECC error raised an NMI | 4 | Refused |
| Half-written, no ECC error | 5 | Refused by the header CRC |
| Reads back complete | 26 | Accepted |

The flash's own ECC only caught 4 of the 9 half-written headers, so the CRC is needed too.
These 41 were resets, not power cuts.

## Next

Slot B with rollback and a watchdog.
