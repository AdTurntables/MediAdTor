#!/bin/sh
# btdsp: in the toolchain container, after a build: what the app's objects call that they don't define.
# Soft float (__*sf* / __*df*) or 64-bit division (__*divdi3, __*moddi3) here would mean slow helper code
# in the audio path (M-VAVE's libcompiler_rt would link them silently).
T=/opt/jieli/toolchain/common/bin
cd /work/build/mvave
for o in 5_port.o 6_dsp.o 7_main.o 8_presets.o 9_ui.o; do
  echo "== $o"
  "$T/objdump" -t "$o" 2>/dev/null | grep -E '\*UND\*' | awk '{print $NF}' | tr '\n' ' '
  echo
done
echo "== soft float / 64-bit division referenced by the app:"
for o in 5_port.o 6_dsp.o 7_main.o 8_presets.o 9_ui.o; do
  "$T/objdump" -t "$o" 2>/dev/null | grep -E '\*UND\*' | awk '{print $NF}' | grep -E '^__.*(sf|df)[0-9]?$|^__(u)?(div|mod)di3$|^__udivmoddi4$' | sed "s/^/$o: /"
done
echo "(end)"
