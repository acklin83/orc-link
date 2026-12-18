#!/bin/sh
# Builds ORC Link for Linux and runs its tests in an Ubuntu 24.04 container, on
# this machine's architecture. The source is mounted read-only; the build stays in
# the container. Reuses JUCE from build/_deps when a macOS build fetched it.
# Usage: scripts/build-linux-docker.sh
set -eu
cd "$(dirname "$0")/.."
JUCE_ARG=""
[ -d build/_deps/juce-src/modules ] && JUCE_ARG="-DFETCHCONTENT_SOURCE_DIR_JUCE=/src/build/_deps/juce-src"
docker run --rm -v "$PWD:/src:ro" -e JUCE_ARG="$JUCE_ARG" ubuntu:24.04 sh -euc '
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -qq
  apt-get install -y -qq --no-install-recommends \
    g++ cmake make git ca-certificates pkg-config \
    libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev \
    libxrender-dev libxi-dev libegl-dev libglu1-mesa-dev mesa-common-dev > /dev/null
  cmake -S /src -B /build -DCMAKE_BUILD_TYPE=Release $JUCE_ARG > /build.log 2>&1 || { tail -40 /build.log; exit 1; }
  cmake --build /build -j"$(nproc)" > /build.log 2>&1 || { grep -E "error" /build.log | head -40; tail -20 /build.log; exit 1; }
  grep -E "^/src/(src|tests|tools)/.*warning" /build.log || echo "no warnings in the ORC Link sources"
  ls -d "/build/ORCLink_artefacts/Release/VST3/ORC Link.vst3" "/build/ORCLinkBus_artefacts/Release/VST3/ORC Link Bus.vst3"
  find /build/*_artefacts/Release/VST3 -name "*.so"
  ls "/build/ORCLink_artefacts/Release/VST3/ORC Link.vst3/Contents/Resources/"
  cd /build && ctest --output-on-failure
  echo "--- host_check (VST3) ---"
  ORCLINK_PORT=9 /build/host_check_artefacts/Release/host_check \
    --testfx "/build/OrcLinkTestFx_artefacts/Release/VST3/ORC Link TestFx.vst3" \
    --plain "/build/OrcLinkTestFxPlain_artefacts/Release/VST3/ORC Link TestFx Plain.vst3" \
    "/build/ORCLink_artefacts/Release/VST3/ORC Link.vst3" "/build/ORCLinkBus_artefacts/Release/VST3/ORC Link Bus.vst3" || echo "host_check exit $?"
'
