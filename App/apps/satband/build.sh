#!/usr/bin/env bash
set -euo pipefail
vma=${APP_VMA:-0x20000280}
arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb -Os -std=gnu11 -ffreestanding \
  -fno-builtin -ffunction-sections -fdata-sections -Wall -Wextra -Werror \
  -nostdlib -nostartfiles -T ../spectrum3d/app.ld -Wl,--defsym,APP_VMA="$vma" \
  -Wl,--gc-sections,-Map=satband.map,--build-id=none,--no-warn-rwx-segments \
  satband.c -lgcc -o satband.elf
arm-none-eabi-objcopy -O binary satband.elf satband.bin
"${PYTHON:-python3}" ../pack_app.py satband.bin SatBand.app --name SatBand --ver 1.0 --api-min 2 --vma "$vma" --shortcut satband --exit-main
