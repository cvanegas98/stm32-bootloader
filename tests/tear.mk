# The normal bootloader plus tests/tear.c, which steps in on these four functions.
# make -f tests/tear.mk flash-tear
include Makefile

TEAR_WRAP = -Wl,--wrap=flash_write8,--wrap=flash_read_failed \
            -Wl,--wrap=update_byte,--wrap=jump_to_image

build/tear.elf: $(BOOT) tests/tear.c $(HEADERS) target/stm32l476.ld | build
	$(ARM)gcc $(CFLAGS) $(BOOT) tests/tear.c $(LDFLAGS) $(TEAR_WRAP) -o $@ \
	    -Wl,--defsym=START=0x08000000,--defsym=LENGTH_MAX=0x8000
	$(ARM)size $@

flash-tear: build/tear.bin
	STM32_Programmer_CLI -c port=SWD -w $< 0x08000000 -v -rst

.PHONY: flash-tear
