#!/bin/sh
# Build via the foma toolchain image (run in WSL/Linux with Docker): ./build.sh
set -e
cd "$(dirname "$0")"
docker run --rm --platform linux/amd64 -v "$PWD:/work" konsumer/foma-toolchain python3 tools/build.py "$@"
