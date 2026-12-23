# STM32 bootloader

A bootloader for the Nucleo-L476RG, written from scratch in C with no HAL. It
receives a new app over UART and only starts it if it was signed with my private key.

**Status:** updates over UART work on a real Nucleo-L476RG, and it recovers from
interrupted updates and rolls back from an app that freezes. It refuses apps
that aren't signed with my key.

## Folders

- `common/` CRC, packets, image header, update steps and boot records. Runs on the board and on a PC
- `target/` startup code, linker script, UART and flash drivers
- `bootloader/` main loop and the jump to the app
- `app/` test app that blinks the LED and prints its version
- `tools/` Python scripts to make a key, sign an app and send it
- `tests/` PC tests with a fake flash
- `docs/` [memory map](docs/memory-map.md)

## How it picks an app

There are two slots, A and B. One holds the good app, the other is free. An update
always goes to the free slot, so the good app is never touched.

1. A new app starts **on trial**. The bootloader saves the try, turns on the watchdog
   and starts it.
2. If the app runs for 3 seconds, it **confirms** itself and becomes the good app.
3. If it freezes, the watchdog resets the chip. After 3 tries without a confirm, the
   bootloader **rolls back** to the good app.

This is saved as small records in flash. A new one is added for each change, and the
newest one with a correct CRC counts. If the newest gets damaged, the one before it
is still there.

## Signed apps

The PC signs each app with a private key, and the bootloader checks it with the matching
public key. The public key can't be used to sign, so it's fine that it's in this repo.

- The header holds the app's version, address, size and SHA-512 hash, and an Ed25519
  signature over all of that. Changing the app changes its hash, so the signature covers
  the app too.
- The signature is checked before an update erases anything. The hash is checked once the
  app has arrived. Both are checked again every time before an app is started.
- The signature code is [Monocypher](https://monocypher.org), not mine. It adds about 11 KB.

What this doesn't stop:

- Someone with a debugger can replace the bootloader itself. The chip's read and write
  protection is not turned on.
- An old app that was signed is still accepted, even if a newer one fixed a problem.

## Setup on Windows

Needs `arm-none-eabi-gcc`, `gcc`, `make` and Python on the PATH. Run everything from Git Bash.

```
winget install ezwinports.make
pip install pyserial cryptography
python tools/make_key.py
```

`make_key.py` saves your private key as `stm32-signing-key.pem` in your home folder and
writes `bootloader/public_key.c`. After making a new key, run `make flash` again.

## Use

```
make test                  # PC tests
make PYTHON=python         # build the bootloader and app
make flash                 # bootloader onto the board, needs STM32CubeProgrammer
python tools/send_image.py COM5 build/app_a.img build/app_b.img    # then press reset
```

`make -B VERSION=2` builds the app as version 2. Adding `FREEZE=1` makes an app that
gets stuck after a second, to test the rollback.

## Tests

- `make test` includes a power cut during every flash operation from the start of an
  update until the new app is confirmed. There is always an app to run afterwards. It
  also covers a cut write that reads back fine at first and goes bad later.
- It also changes every bit of a signed header, one at a time, and tries another key.
- `make test-send` runs the real `send_image.py` against a pretend board, on a clean
  line and on one that damages bytes (Linux only, runs on GitHub).
- `tests/sign_test.py` tries to send the real board apps that are signed with another key, not
  signed, or changed after signing. All of them must be refused.
- `tests/tear_test.py` runs on the real board. It resets the chip in the middle of
  writing a boot record, to check that the right app is still picked. It needs its own
  build: `make -f tests/tear.mk flash-tear`. Run `make flash` afterwards to get the normal bootloader back.

## Results on the board

All on a Nucleo-L476RG, Dec 22 and 23, 2026.

### Signed updates

| Test | Result |
|---|---|
| App signed with my key | Started and confirmed itself |
| App signed with another key | Refused before anything was erased |
| App with no signature | Refused before anything was erased |
| Version number changed after signing | Refused before anything was erased |
| One bit of the app changed after signing | Refused once it had arrived |
| After those four tries | Old app still started |
| App signed with another key, written straight into flash with the ST-LINK | Not started |
| Same app signed with my key, written the same way | Started |
| 200,000 byte signed app over UART | 29.1 s |

The bootloader is 13.6 KB with the signature check.

### Two slots with rollback

| Test | Result |
|---|---|
| Good update, slot A to slot B | New app ran on trial, then confirmed itself |
| Update to an app that freezes after 1 second | Went back to the old app on its own |
| USB unplugged at 102,656 of 200,000 bytes (real power cut) | Old app started on its own |
| Reset in the middle of writing a boot record, 61 different times | Right app picked every time, and a normal update worked afterwards |

The 61 resets, 0 to 60 us into the write:

| Record afterwards | Count | Bootloader picked |
|---|---|---|
| Still empty | 17 | Old app |
| Half-written | 26 | Old app |
| Reads back complete | 18 | New app |

1 of the 26 half-written records raised an ECC error and an NMI. The CRC check catches
the other 25. These were resets, not power cuts. Not tested on the board: a cut
write that reads back fine and goes bad later. Only the PC tests cover that.

### First version, one slot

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

Logic analyzer capture of an update, then updates over Wi-Fi from an ESP32.
