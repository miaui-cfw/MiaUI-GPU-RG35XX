#!/bin/sh

EMU_EXE=mednafen_vb

###############################

EMU_TAG=$(basename "$(dirname "$0")" .pak)
ROM="$1"
mkdir -p "$BIOS_PATH/$EMU_TAG"
mkdir -p "$SAVES_PATH/$EMU_TAG"
HOME="$USERDATA_PATH"
cd "$HOME"
minarch.elf --32bits "$CORES_PATH/${EMU_EXE}_libretro.so" "$ROM" # the core only outputs XRGB8888
