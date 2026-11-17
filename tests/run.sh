#!/bin/sh
# btdsp: build and run the host tests in the toolchain container (its clang, for the host): ./tests/run.sh
set -e
cd "$(dirname "$0")/.."
docker run --rm --platform linux/amd64 -v "$PWD:/work" konsumer/foma-toolchain sh -c \
  'mkdir -p build/tests && clang -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -D_DEFAULT_SOURCE -o build/tests/test_dsp tests/test_dsp.c src/dsp.c -lm && build/tests/test_dsp'
