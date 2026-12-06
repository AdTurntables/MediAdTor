#!/bin/sh
# The USB sound card host on the PC (tests/usbh_test.c), with the sanitizers: ./tests/run_usbh_test.sh
set -e
cd "$(dirname "$0")/.."
cc -O2 -g -Wall -Wno-unused-function -fsanitize=address,undefined -DUSBH_TEST -Itests -Iplatform/mvave tests/usbh_test.c -lm -o /tmp/usbh_test
/tmp/usbh_test
