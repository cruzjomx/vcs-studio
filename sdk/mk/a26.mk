# a26.mk - build rules for a VCS Studio CDFJ cartridge.
#
# Invoked by `a26 build` from the project directory after it has generated
# build/a26_config.h and build/assets.{c,h}. Can also be used directly:
#   make -f $(A26_SDK)/mk/a26.mk NAME=mygame
#
# Pipeline (the order matters: the ARM code needs the layout that cc2600
# derives from the display variables of the 6507 kernel):
#   1. cc2600   sdk/6507/a26_kernel.c -> build/cart.a + build/cart_cdfj_layout.h
#   2. gcc      sdk/arm/*.c src/*.c build/assets.c -> build/arm.bin
#   3. cc2600   build/cart.a (INCBINs the driver and arm.bin) -> build/NAME.bin
#               with its built-in assembler; A26_ASM=dasm uses dasm instead
#
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later

NAME        ?= game
A26_SDK     ?= /usr/local/share/vcs-studio/sdk
CC2600      ?= cc2600
CC2600_INC  ?= /usr/local/share/vcs-studio/cc2600/headers
A26_ASM     ?=
TOOLCHAIN   ?= arm-none-eabi
B           := build

ARMCC       := $(TOOLCHAIN)-gcc
OBJCOPY     := $(TOOLCHAIN)-objcopy
# -fno-ipa-ra: with it GCC forgets that a Thumb-1 function returns through r0
# (pop {r0}; bx r0) and keeps using the old value after the call
ARM_CFLAGS  := -mcpu=arm7tdmi -mthumb -Os -std=gnu11 -Wall -Wextra -Wno-unused-parameter \
               -ffunction-sections -fdata-sections -fno-tree-loop-distribute-patterns -fno-ipa-ra -fno-unwind-tables -fno-asynchronous-unwind-tables \
               -I$(A26_SDK)/arm -I$(A26_SDK)/shared -I$(B) -Isrc $(ARMDEFS)
ARM_LDFLAGS := -T $(A26_SDK)/arm/boot/custom.boot.lds -nostartfiles \
               -Wl,--gc-sections,--build-id=none,-Map=$(B)/arm.map -lgcc

SDK_ARM     := $(wildcard $(A26_SDK)/arm/*.c)
GAME_SRC    := $(wildcard src/*.c)
# A project can take over the 6507 side: `a26 kernel eject` copies the
# kernel into kernel/, which then wins over the SDK copy.
KERNEL_DIR  := $(if $(wildcard kernel/a26_kernel.c),kernel,$(A26_SDK)/6507)
KERNEL      := $(KERNEL_DIR)/a26_kernel.c $(KERNEL_DIR)/a26_kernel.asm \
               $(A26_SDK)/shared/a26_comm.h

all: $(B)/$(NAME).bin

$(B)/cart.a $(B)/cart_cdfj_layout.h: $(KERNEL) $(B)/a26_config.h $(B)/a26_config.asm
	@$(CC2600) -I$(CC2600_INC) -I$(A26_SDK)/shared -I$(KERNEL_DIR) -I$(B) \
	    -S -o $(B)/cart.a $(KERNEL_DIR)/a26_kernel.c

$(B)/arm.elf: $(SDK_ARM) $(GAME_SRC) $(B)/assets.c $(B)/cart_cdfj_layout.h \
              $(wildcard $(A26_SDK)/arm/*.h) $(wildcard src/*.h) $(B)/assets.h \
              $(B)/a26_config.h
	@$(ARMCC) $(ARM_CFLAGS) $(A26_SDK)/arm/boot/custom.S $(SDK_ARM) $(GAME_SRC) \
	    $(B)/assets.c $(ARM_LDFLAGS) -o $@

$(B)/arm.bin: $(B)/arm.elf
	@$(OBJCOPY) -O binary -S $< $@

$(B)/$(NAME).bin: $(B)/cart.a $(B)/arm.bin $(B)/a26_config.asm
	@$(CC2600) --assemble $(B)/cart.a -v $(if $(filter dasm,$(A26_ASM)),--dasm) -o $@ \
	    --listing $(B)/cart.lst --symbols $(B)/cart.sym > $(B)/asm.log || (rm -f $@; false)
	@grep -i "free" $(B)/asm.log || true

clean:
	rm -rf $(B)

.PHONY: all clean
