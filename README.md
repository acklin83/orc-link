# ORC Link

ORC Link is a plug-in for your DAW that hosts another plug-in and lets the SSL UC1 work it through
**ORC**, the controller software of Störsender Studio. It comes in two kinds:

- **ORC Link** works the UC1's channel strip.
- **ORC Link Bus** works the UC1's bus compressor.

Formats: VST3 on macOS, Windows and Linux, and AU on macOS.

**Status: stage 1 of the build plan ([PLAN.md](PLAN.md)).** Audio passes through unchanged and each
instance reports itself to ORC, with its track's name and colour where the DAW gives them. Hosting a
plug-in, the control maps and the UC1's pots and keys come in the next stages.

## How it talks to ORC

All instances of one kind in one DAW share one connection to ORC's DAW bridge on `127.0.0.1`, on the
port set in ORC (Settings, DAW, Bridge, Port; 49910 out of the box), which ORC Link reads from ORC's
settings file. When ORC is not running, ORC Link waits and connects when it is. The protocol is ORC's DAW bridge protocol, "channel strip by name".

## Building

CMake 3.22 or later and a C++17 compiler. JUCE 9.0.7 is fetched by CMake.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build
```

On macOS, `scripts/validate-mac.sh` runs every check (tests, Steinberg's VST3 validator, `auval`, and
loading the plug-ins through JUCE's hosting) and installs the plug-ins into `~/Library/Audio/Plug-Ins`.
`scripts/build-linux-docker.sh` builds and tests the Linux version in an Ubuntu 24.04 container.

For testing against ORC's `daw_check` or another port, set `ORCLINK_PORT`:

```bash
ORCLINK_PORT=49911 build/hub_probe_artefacts/Release/hub_probe --secs 6
```

## Licence

ORC Link is free software under the GNU Affero General Public License, version 3 ([LICENSE](LICENSE)).
It is built with [JUCE](https://juce.com), which it uses under the AGPLv3.

© Störsender Studio
