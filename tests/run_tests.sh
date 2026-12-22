#!/bin/sh
set -e
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
mkdir -p app/build/tests
$CC -O2 -std=c99 -DEN_HOST -Iapp -Iapp/dsp -Ibase/include -c app/dsp/amb.c -o app/build/tests/galun_dsp.o
echo "GALUN DSP test build passed!"
