#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
t="$PI32V2_TOOLCHAIN/bin"
p=third_party/fomajam/platform
mkdir -p build
"$t/clang" -target pi32v2 -mcpu=r3 -c "$p/loader/crt0_ldr.S" -o build/start.o
"$t/clang" -target pi32v2 -mcpu=r3 -Oz -ffreestanding -ffunction-sections -fdata-sections -fno-builtin -Ipicker -I$p/hal -I$p/src -I$p/loader -I$p/gen -Ithird_party/fomajam/src -DFOMA_SMK37=0 -DBUDDY_STAGE -c picker/picker.c -o build/stage.o
"$t/ld.lld" --gc-sections -e _start -T "$p/loader/loader.ld" build/start.o build/stage.o -o build/stage.elf
"$t/llvm-objcopy" -O binary -j .text build/stage.elf build/stage.app
test "$(wc -c <build/stage.app)" -le 81920
sha256sum build/stage.app
