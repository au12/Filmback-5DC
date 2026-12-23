# Filmback for the EOS 5D.
#
#     make            the card (build/card), for the camera
#     make test       everything that can be tested without a camera (six minutes)
#     make host       only the computer programs: fbdev, vcam, the simulator
#
# Needs gcc, arm-none-eabi-gcc and python3; the tests also need numpy and
# pillow. GPL-2.0-or-later.

B       := build
VERSION := $(shell cat VERSION)
PY      := python3

HOSTCC  := gcc -O2 -g -std=gnu11 -Wall -Wextra
ARM     := arm-none-eabi-
ARMCC   := $(ARM)gcc -mcpu=arm946e-s -marm -ffreestanding -fno-common -ffunction-sections -fdata-sections \
           -ffp-contract=off -mno-unaligned-access -Wall -Wextra -MMD -MP
FAST    := -O3
SMALL   := -Os
LINK    := $(ARM)gcc -mcpu=arm946e-s -marm -nostdlib -Wl,--gc-sections

ENGINE  := $(wildcard engine/*.c)
ENGASM  := $(wildcard engine/arm/*.S)

.PHONY: all card host test test-long clean
.SECONDARY:
all: card

$(B)/%/: ; @mkdir -p $@

# ---------------------------------------------------------- on a computer

host: $(B)/fbdev $(B)/vcam

$(B)/fbdev: tools/fbdev.c $(ENGINE) $(wildcard engine/*.h) | $(B)/obj/
	$(HOSTCC) -O3 -Iengine -o $@ tools/fbdev.c $(ENGINE) -lm

$(B)/fbdev-san: tools/fbdev.c $(ENGINE) $(wildcard engine/*.h) | $(B)/obj/
	$(HOSTCC) -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -Iengine -o $@ tools/fbdev.c $(ENGINE) -lm

$(B)/vcam: vcam/cpu.c vcam/canon.c vcam/main.c $(wildcard vcam/*.h) | $(B)/obj/
	$(HOSTCC) -Wno-format-nonliteral -Wno-format-truncation -o $@ vcam/cpu.c vcam/canon.c vcam/main.c

$(B)/armbench: tests/armbench.c vcam/cpu.c vcam/cpu.h | $(B)/obj/
	$(HOSTCC) -Ivcam -Iengine -o $@ tests/armbench.c vcam/cpu.c

$(B)/armtest: tests/armtest.c vcam/cpu.c vcam/cpu.h engine/fb_int.h engine/filmback.h engine/ljpeg.c engine/tile.c engine/jpeg.c | $(B)/obj/
	$(HOSTCC) -Ivcam -Iengine -o $@ tests/armtest.c vcam/cpu.c

# ---------------------------------------------------------- on the camera

$(B)/obj/fast/%.o: engine/%.c | $(B)/obj/fast/
	$(ARMCC) $(FAST) -Iengine -c -o $@ $<
$(B)/obj/plain/%.o: engine/%.c | $(B)/obj/plain/
	$(ARMCC) $(FAST) -DFB_NO_ASM -Iengine -c -o $@ $<
$(B)/obj/fast/%_s.o: engine/arm/%.S | $(B)/obj/fast/
	$(ARMCC) -Iengine -c -o $@ $<
$(B)/obj/boot/%.o: boot/%.S | $(B)/obj/boot/
	$(ARMCC) -c -o $@ $<
$(B)/obj/boot/%.o: boot/%.c | $(B)/obj/boot/
	$(ARMCC) $(SMALL) -c -o $@ $<

ENGFAST  := $(patsubst engine/%.c,$(B)/obj/fast/%.o,$(ENGINE)) $(patsubst engine/arm/%.S,$(B)/obj/fast/%_s.o,$(ENGASM))
ENGPLAIN := $(patsubst engine/%.c,$(B)/obj/plain/%.o,$(ENGINE))

# the starter
$(B)/starter.elf: $(B)/obj/boot/start.o $(B)/obj/boot/canon.o $(B)/obj/boot/starter.o boot/starter.ld
	$(LINK) -Wl,-T,boot/starter.ld -Wl,-u,us -o $@ $(filter %.o,$^) -lgcc
$(B)/AUTOEXEC.BIN: $(B)/starter.elf
	$(ARM)objcopy -O binary -j .head -j .resident $< $@

# the main program
APP     := $(wildcard app/*.c app/screens/*.c)
APPOBJ  := $(patsubst app/%.c,$(B)/obj/app/%.o,$(APP))
$(B)/obj/app/%.o: app/%.c VERSION | $(B)/obj/app/ $(B)/obj/app/screens/
	$(ARMCC) $(SMALL) '-DVERSION="$(VERSION)"' -c -o $@ $<
# error diffusion on the darkroom's picture is worth some speed
$(B)/obj/app/draw.o: SMALL := -O2
$(B)/filmback.elf: $(APPOBJ) $(ENGFAST) $(B)/obj/boot/canon.o app/app.ld
	$(LINK) -Wl,-T,app/app.ld -Wl,-Map,$(B)/filmback.map -o $@ $(filter %.o,$^) -lgcc
$(B)/FILMBACK.BIN: $(B)/filmback.elf tools/pack.py
	$(ARM)objcopy -O binary -j .image $< $(B)/obj/app/image.raw
	@$(PY) tools/pack.py $(B)/obj/app/image.raw $@
$(B)/filmback.nm: $(B)/filmback.elf
	$(ARM)nm $< > $@

# everything that goes on the memory card
card: $(B)/AUTOEXEC.BIN $(B)/FILMBACK.BIN $(wildcard films/*)
	rm -rf $(B)/card && mkdir -p $(B)/card/FILMBACK/FILMS
	cp $(B)/AUTOEXEC.BIN $(B)/card/
	cp $(B)/FILMBACK.BIN $(B)/card/FILMBACK/
	cp films/*.FLM films/ORDER.TXT $(B)/card/FILMBACK/FILMS/
	@echo "The card is in $(B)/card"

# stand-ins for the main program, to test the starter with
STUBS := $(foreach b,good slow crash hang never,$(foreach v,1 2,$(B)/$(b)$(v).BIN))
$(STUBS): $(B)/%.BIN: tests/stub.c app/app.ld tools/pack.py boot/starter.h $(B)/obj/boot/canon.o | $(B)/obj/stub/
	$(ARMCC) $(SMALL) -DBEHAVE=$(shell echo $* | tr -d 12) '-DVERSION="$(shell echo $* | sed "s/[12]/ &/")"' -c -o $(B)/obj/stub/$*.o $<
	$(LINK) -Wl,-T,app/app.ld -o $(B)/obj/stub/$*.elf $(B)/obj/stub/$*.o $(B)/obj/boot/canon.o -lgcc
	$(ARM)objcopy -O binary -j .image $(B)/obj/stub/$*.elf $(B)/obj/stub/$*.raw
	@$(PY) tools/pack.py $(B)/obj/stub/$*.raw $@

# the engine alone, for the emulated processor
$(B)/arm-fast.elf: $(ENGFAST) $(B)/obj/fast/arm_main.o tests/arm.ld
	$(LINK) -Wl,-T,tests/arm.ld -Wl,-u,arm_table -o $@ $(filter %.o,$^) -lgcc
$(B)/arm-plain.elf: $(ENGPLAIN) $(B)/obj/plain/arm_main.o tests/arm.ld
	$(LINK) -Wl,-T,tests/arm.ld -Wl,-u,arm_table -o $@ $(filter %.o,$^) -lgcc
$(B)/obj/fast/arm_main.o: tests/arm_main.c | $(B)/obj/fast/
	$(ARMCC) $(FAST) -Iengine -c -o $@ $<
$(B)/obj/plain/arm_main.o: tests/arm_main.c | $(B)/obj/plain/
	$(ARMCC) $(FAST) -DFB_NO_ASM -Iengine -c -o $@ $<

# ------------------------------------------------------------------ tests

TESTERS := $(B)/vcam $(B)/fbdev $(B)/fbdev-san $(B)/armbench $(B)/armtest $(B)/arm-fast.elf $(B)/arm-plain.elf $(STUBS)
export FB_OUT := $(abspath $(B))

test: card $(TESTERS)
	$(PY) tests/boot.py
	$(PY) tests/starter.py
	$(PY) tests/engine.py
	$(PY) tests/app.py
	$(PY) tests/trouble.py 12

# every single moment instead of every twelfth: takes the better part of an hour
test-long: test
	FB_FUZZ=2000 $(PY) tests/engine.py
	$(PY) tests/trouble.py 1

clean:
	rm -rf $(B)

-include $(wildcard $(B)/obj/*/*.d $(B)/obj/*/*/*.d)
