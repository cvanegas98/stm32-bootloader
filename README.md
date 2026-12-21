# STM32 bootloader

A bootloader for the Nucleo-L476RG, written from scratch in C with no HAL. It
receives a new app over UART, checks it with a CRC-32, and starts it.

**Status:** builds, and the PC tests pass. `target/` and `jump.c` have not run on a real board yet.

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

## Next

Bring-up on the board, then slot B with rollback and a watchdog.
