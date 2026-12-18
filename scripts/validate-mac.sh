#!/bin/sh
# Every automated check of the built plug-ins on macOS:
#   ctest, Steinberg's VST3 validator, auval, host_check (VST3 and AU, hosting the
#   test plug-ins of tests/testfx).
# Installs the plug-ins into ~/Library/Audio/Plug-Ins (auval finds AUs only there).
# ORCLINK_PORT=9 keeps every loaded instance away from a running ORC.
# Usage: scripts/validate-mac.sh [build-dir]   VST3SDK=<path> (default ~/Documents/dev/vst3sdk)
set -eu
cd "$(dirname "$0")/.."
B="${1:-build}"
SDK="${VST3SDK:-$HOME/Documents/dev/vst3sdk}"
export ORCLINK_PORT=9
fail=0

echo "== ctest"
(cd "$B" && ctest --output-on-failure) || fail=1

echo "== VST3 validator (VST3 SDK at $SDK)"
V="$B/vst3-validator/bin/Release/validator"
if [ ! -x "$V" ]; then
  cmake -S "$SDK" -B "$B/vst3-validator" -DCMAKE_BUILD_TYPE=Release -DSMTG_ENABLE_VSTGUI_SUPPORT=OFF \
    -DSMTG_ENABLE_VST3_PLUGIN_EXAMPLES=OFF -DSMTG_ENABLE_VST3_HOSTING_EXAMPLES=ON -DSMTG_CREATE_PLUGIN_LINK=OFF > /dev/null
  cmake --build "$B/vst3-validator" --target validator -j8 > /dev/null
fi
for p in "ORC Link" "ORC Link Bus"; do
  t=$(echo "$p" | tr -d ' ')
  if "$V" "$B/${t}_artefacts/Release/VST3/$p.vst3" > "$B/validator-$t.log" 2>&1; then r=ok; else r=FAIL; fail=1; fi
  echo "$r  $p: $(grep 'Result:' "$B/validator-$t.log" | tail -1)"
done

echo "== install"
scripts/install-mac.sh "$B"

echo "== auval"
for c in OrcL OrcB; do
  if auval -v aufx $c Strs > "$B/auval-$c.log" 2>&1; then echo "ok    aufx $c Strs"; else echo "FAIL  aufx $c Strs (see $B/auval-$c.log)"; fail=1; fi
done

echo "== host_check"
"$B/host_check_artefacts/Release/host_check" \
  --testfx "$B/OrcLinkTestFx_artefacts/Release/VST3/ORC Link TestFx.vst3" \
  --plain "$B/OrcLinkTestFxPlain_artefacts/Release/VST3/ORC Link TestFx Plain.vst3" \
  "$B/ORCLink_artefacts/Release/VST3/ORC Link.vst3" "$B/ORCLinkBus_artefacts/Release/VST3/ORC Link Bus.vst3" --au || fail=1

[ $fail = 0 ] && echo "ALL OK" || echo "SOMETHING FAILED"
exit $fail
