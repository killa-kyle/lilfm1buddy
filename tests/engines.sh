#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
cc -std=gnu11 -O1 -ffp-contract=off -fsanitize=address,undefined -fno-sanitize-recover=all \
 -DPLAT_HOST -DLIL_AMOLED -Ideps -Ideps/chop/include -Ideps/dub/app/engine -Ideps/dub/base/include \
 -Iesp32 esp32/felucca.c esp32/native.c deps/voices.c deps/dub/app/engine/params.c \
 deps/dub/app/engine/d808.c deps/chop/src/engine/*.c deps/chop/tests/engine/brk_synth.c \
 tests/engines.c -lm -o deps/check
deps/check
