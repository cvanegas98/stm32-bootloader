# make            build the bootloader and the app for both slots
# make test       run the PC tests
# make flash      put the bootloader on the board (needs STM32CubeProgrammer)
# make -B VERSION=3 FREEZE=1    an app that gets stuck, to test the rollback
VERSION ?= 1
FREEZE  ?= 0

ARM     = arm-none-eabi-
HOSTCC  = gcc
PYTHON  = python3

CFLAGS  = -mcpu=cortex-m4 -mthumb -Os -g -std=c11 -Wall -Wextra \
          -ffunction-sections -fdata-sections -Icommon -Itarget -isystem vendor
LDFLAGS = -nostartfiles --specs=nano.specs -Wl,--gc-sections -T target/stm32l476.ld

COMMON  = $(wildcard common/*.c) vendor/monocypher.c vendor/monocypher-ed25519.c
HEADERS = $(wildcard common/*.h target/*.h tests/*.h)
BOOT    = $(wildcard bootloader/*.c) $(COMMON) target/startup.c target/uart.c target/flash.c
APP     = app/main.c $(COMMON) target/startup.c target/uart.c target/flash.c

all: build/bootloader.bin build/app_a.img build/app_b.img

build:
	mkdir -p build

build/bootloader.elf: $(BOOT) $(HEADERS) target/stm32l476.ld Makefile | build
	$(ARM)gcc $(CFLAGS) $(BOOT) $(LDFLAGS) -o $@ \
	    -Wl,--defsym=START=0x08000000,--defsym=LENGTH_MAX=0x8000
	$(ARM)size $@

# The image starts one page (0x800) into its slot, after the header.
build/app_a.elf: START = 0x08010800
build/app_b.elf: START = 0x08090800
build/app_%.elf: $(APP) $(HEADERS) target/stm32l476.ld Makefile | build
	$(ARM)gcc $(CFLAGS) -DAPP_VERSION='"$(VERSION)"' -DFREEZE=$(FREEZE) $(APP) $(LDFLAGS) -o $@ \
	    -Wl,--defsym=START=$(START),--defsym=LENGTH_MAX=0x6F800
	$(ARM)size $@

build/%.bin: build/%.elf
	$(ARM)objcopy -O binary $< $@

build/app_%.img: build/app_%.bin tools/pack_image.py
	$(PYTHON) tools/pack_image.py $< $@ --version $(VERSION) --slot $*

TESTS     = tests/fake_flash.c tests/test_key.c
TESTFLAGS = -std=c11 -O2 -g -Wall -Wextra -Icommon -Itests -isystem vendor

test: | build
	@for f in packet.c packet.h crc32.c crc32.h; do \
	    cmp common/$$f esp32/bridge/$$f || exit 1; done
	$(HOSTCC) $(TESTFLAGS) $(COMMON) $(TESTS) tests/test_common.c -o build/test_common
	./build/test_common

# Linux only, it needs a fake serial port. GitHub runs it.
test-send: | build
	$(HOSTCC) $(TESTFLAGS) $(COMMON) $(TESTS) tests/sim_board.c -o build/sim_board
	$(PYTHON) tests/test_send.py

flash: build/bootloader.bin
	STM32_Programmer_CLI -c port=SWD -w $< 0x08000000 -v -rst

clean:
	rm -rf build

.PHONY: all test test-send flash clean
.PRECIOUS: build/app_%.elf build/%.bin
