# SPDX-License-Identifier: GPL-3.0-or-later
.DEFAULT_GOAL := firmware
ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
CIRCLEHOME := $(CIRCLE_STDLIB)/libs/circle
include $(CIRCLE_STDLIB)/Config.mk
NEWLIB := $(CIRCLE_STDLIB)/install/$(NEWLIB_ARCH)
STANDARD := -std=c++17
OPTIMIZE := -O3
VPATH := $(ROOT)/src:$(ROOT)/external/resid:$(ROOT)/platform/pi
RESID := sid envelope extfilt filter pot voice wave wave6581_PST wave6581_PS_ \
         wave6581_P_T wave6581__ST wave8580_PST wave8580_PS_ wave8580_P_T wave8580__ST
OBJS := main.o sh1106device.o patch.o midi.o synth.o asid.o sysex.o storage.o workstation.o panel.o resid_backend.o \
        instruments.o $(addsuffix .o,$(RESID))

include $(CIRCLEHOME)/Rules.mk

INCLUDE += -I $(NEWLIB)/include -I $(CIRCLE_STDLIB)/include -I $(ROOT)/src -I $(ROOT)/external/resid
LIBS := $(NEWLIB)/lib/libm.a $(NEWLIB)/lib/libc.a $(NEWLIB)/lib/libcirclenewlib.a \
        $(CIRCLEHOME)/addon/display/libdisplay.a $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
        $(CIRCLEHOME)/addon/fatfs/libfatfs.a $(CIRCLEHOME)/lib/usb/libusb.a \
        $(CIRCLEHOME)/lib/input/libinput.a $(CIRCLEHOME)/lib/sound/libsound.a \
        $(CIRCLEHOME)/lib/fs/libfs.a $(CIRCLEHOME)/lib/sched/libsched.a $(CIRCLEHOME)/lib/libcircle.a

firmware: $(TARGET).img

instruments.cpp: $(ROOT)/scripts/make-instruments.py
	python3 $< $@

%.o: %.cc
	$(CPP) $(CPPFLAGS) -Wno-unused-parameter -c -o $@ $<

$(OBJS): $(wildcard $(ROOT)/src/*.h) $(wildcard $(ROOT)/external/resid/*.h)
main.o: $(ROOT)/platform/pi/audio_queue.h $(ROOT)/platform/pi/sh1106device.h
sh1106device.o: $(ROOT)/platform/pi/sh1106device.h
