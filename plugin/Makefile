#!/usr/bin/make -f
# Spectrolite Delay (DPF) - see ../build.sh
# Copyright (C) 2026 Spectrolite authors - SPDX-License-Identifier: GPL-3.0-or-later

NAME = spectrolite_delay

FILES_DSP = SpectrolitePlugin.cpp pffft/pffft.c
FILES_UI  = SpectroliteUI.cpp

DPF_PATH       = ../dpf
DPF_TARGET_DIR ?= ../bin
DPF_BUILD_DIR  = ../build

include ../dpf/Makefile.plugins.mk

TARGETS += vst3 clap
ifneq ($(MACOS_OR_WINDOWS),true)
TARGETS += lv2_sep
endif

all: $(TARGETS)
