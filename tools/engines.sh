#!/bin/sh
# Run from the project root in a build checkout.
set -eu
mkdir -p deps
pin(){
 if ! test -d "deps/$1"; then
  git init -q "deps/$1"
  git -C "deps/$1" fetch -q --depth 1 "https://github.com/$2.git" "$3"
  git -C "deps/$1" checkout -q --detach FETCH_HEAD
 fi
 test "$(git -C "deps/$1" rev-parse HEAD)" = "$3"
}
pin fel hugelton/Felucca-Engines 9a304aac5b2c29b14f38b8c7777f2dea5531bb92
pin dub DocRuzzy/dubwise-fm 99c758934550ad15c93b6c98aa4935ec0f5e73e5
git -C deps/dub submodule update --init --depth 1 base
pin chop profikid/choppah-sdk 094abc8d0e47d1f1ddd4ed29f14aa9e16d32a100
python3 deps/fel/tools/gen_engine_tables.py deps/fe_tables.h
# Keep the pinned tree clean. Shift the exponent as unsigned bits, including for negative offsets.
sed 's/b.i += n << 23;/b.u += (uint32_t)n << 23;/' deps/dub/base/include/fastmath.h >deps/fastmath.h
cc -std=c11 -O2 -ffp-contract=off -DPLAT_HOST -Ideps -Ideps/dub/base/include tools/timbres.c deps/dub/app/engine/d808.c -lm -o deps/timbres
deps/timbres >deps/timbres.h
{
 echo 'static void load_timbres(void);'
 sed 's/^    reed_tables();/    load_timbres();/;s/^    horn_tables();//' deps/dub/app/engine/voices.c
 echo
 echo '#include "timbres.h"'
} >deps/voices.c
