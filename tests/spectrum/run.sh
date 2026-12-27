#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
mkdir "$d/spectrum"
cp App/apps/*.{sh,h,py} "$d/"
cp App/apps/spectrum/*.{c,h,py,sh,ld} tests/spectrum/memory.c "$d/spectrum/"
cd "$d/spectrum"
bash build.sh
# The real ARM build above checks the full 32-bit ABI. Only the host mock
# has 64-bit function pointers, so omit the pointer offset assertions.
sed -e '/^_Static_assert(sizeof(app_probe_rec_t)/,/");$/d' -e '/^_Static_assert(offsetof(app_api_t,/,/");$/d' ../app_api.h >../host.h
sed 's@app_api.h@host.h@' spectrum_app.h > host.h
mv host.h spectrum_app.h
sed -e '/^uint64_t __aeabi_/d' -e '/^__attribute__/d' -e '/^#pragma GCC/d' spectrum_app.c >root_host.h
cc -std=gnu11 -O1 -fsanitize=address,undefined memory.c leaf*.c -o test
./test
echo "$d/spectrum/Spectrum.app"
