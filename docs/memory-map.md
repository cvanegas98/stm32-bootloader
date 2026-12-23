# Memory map (STM32L476RG, 1 MB flash, 2 KB pages)

| Region | Start | End | Size |
|---|---|---|---|
| Bootloader | `0x08000000` | `0x08007FFF` | 32 KB |
| Boot records | `0x08008000` | `0x08008FFF` | 4 KB |
| Spare | `0x08009000` | `0x0800FFFF` | 28 KB |
| Slot A | `0x08010000` | `0x0807FFFF` | 448 KB |
| Spare | `0x08080000` | `0x0808FFFF` | 64 KB |
| Slot B | `0x08090000` | `0x080FFFFF` | 448 KB |

Each slot starts with a 2 KB page for the header. The image starts right after
it, at slot + `0x800`, so the header can be erased and written on its own.

The header is erased first and written last. If power fails anywhere in
between, there is no valid header and the bootloader won't run the slot.

The header is 148 bytes. `tools/pack_image.py` makes it on the PC.

| Offset | Size | What |
|---|---|---|
| 0 | 4 | Fixed marker, `BOOT` |
| 4 | 4 | Version |
| 8 | 4 | Address the image was built for |
| 12 | 4 | Image size |
| 16 | 64 | SHA-512 of the image |
| 80 | 64 | Ed25519 signature of bytes 0 to 79 |
| 144 | 4 | CRC-32 of bytes 0 to 143 |

## Boot records

Two pages of 16-byte records, 128 per page. Each has a number that goes up by one, the
good slot, the slot on trial, how many times it was tried, and a CRC. The CRC is in the
second half, which is written last.

When a page is full, the other page is erased and used next. The full page is kept
until then, so its records are a backup if the first one in the new page is damaged.
