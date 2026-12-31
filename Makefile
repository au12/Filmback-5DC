# Filmback for the EOS 5D.
#
#     make            the card (build/card), for the camera
#     make zip        the same with the installer, as it is published
#     make test       everything that can be tested without a camera (nine minutes)
#     make host       only the programs for the computer: fbdev and vcam
#     make site       the Film Lab, the page to make films with (needs clang and lld)
#     make lab        what this camera brings to the Film Lab of all cameras
#     make screens    takes the pictures in the documentation again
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

.PHONY: all card zip host site lab test test-long screens clean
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
# as long as Magic Lantern's: nobody knows whether that matters to the camera
$(B)/AUTOEXEC.BIN: $(B)/starter.elf
	$(ARM)objcopy -O binary -j .head -j .start -j .task -j .resident -j .move --gap-fill 0 --pad-to 0x836000 $< $@

# the main program
APP     := $(wildcard app/*.c app/screens/*.c)
APPOBJ  := $(patsubst app/%.c,$(B)/obj/app/%.o,$(APP))
$(B)/obj/app/%.o: app/%.c VERSION | $(B)/obj/app/ $(B)/obj/app/screens/
	$(ARMCC) $(SMALL) '-DVERSION="$(VERSION)"' -c -o $@ $<
# these run once a film or once a photo: small is better than quick
COLD    := bake film exif cr2 stamp
$(patsubst %,$(B)/obj/fast/%.o,$(COLD)): FAST := -Os
$(B)/obj/fast/glow.o $(B)/obj/fast/contact.o: FAST := -O2
# error diffusion on the darkroom's picture is worth some speed
$(B)/obj/app/draw.o $(B)/obj/app/can.o $(B)/obj/app/view.o $(B)/obj/app/layer.o: SMALL := -O2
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
	# for the card programs on a phone or a computer; the camera doesn't read it
	$(PY) tools/release.py about Filmback-5DC 5D 1.1.1 > $(B)/card/FILMBACK/VERSION.TXT
	@echo "The card is in $(B)/card"

NAME    := Filmback-5DC-$(VERSION)
zip: card
	rm -rf $(B)/$(NAME) $(B)/$(NAME).zip && mkdir -p $(B)/$(NAME)
	cp -r $(B)/card $(B)/$(NAME)/card
	cp install/READ-ME-FIRST.txt install/prepare-card.sh LICENSE $(B)/$(NAME)/
	cp docs/OFL.txt $(B)/$(NAME)/LICENSE-letters.txt
	cp films/LICENSE.md $(B)/$(NAME)/LICENSE-films.md
	cp films/SHIPPED.TXT $(B)/$(NAME)/films-known.txt
	cp -r install/ml-installer $(B)/$(NAME)/ml-installer
	chmod +x $(B)/$(NAME)/prepare-card.sh
	cd $(B) && find $(NAME) -type f | sort | zip -q -X $(NAME).zip -@
	$(PY) tools/release.py check $(B)/$(NAME).zip
	@echo "$(B)/$(NAME).zip"

# the Film Lab: the engine and the camera's own screen, in a web page
site:
	sh web/build.sh $(B)/site
# what this camera brings to the Film Lab of all cameras, in au12/Filmback
lab:
	sh web/lab.sh $(B)/lab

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

test: card $(TESTERS) $(B)/filmback.nm
	$(PY) tools/films.py test
	$(PY) tests/install.py
	$(PY) tests/boot.py
	$(PY) tests/starter.py
	$(PY) tests/engine.py
	$(PY) tests/app.py
	$(PY) tests/full.py
	$(PY) tests/sheet.py
	$(PY) tests/view.py
	$(PY) tests/web.py
	$(PY) tests/opening.py
	$(PY) tests/trouble.py 12

# every single moment instead of every twelfth: takes the better part of an hour
test-long: test
	FB_FUZZ=2000 $(PY) tests/engine.py
	$(PY) tests/trouble.py 1

# the pictures in docs/, out of the virtual camera and the engine
screens: card host
	$(PY) tools/screens.py

clean:
	rm -rf $(B)

-include $(wildcard $(B)/obj/*/*.d $(B)/obj/*/*/*.d)
