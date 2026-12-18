# ORC Link

ORC Link is a plug-in for your DAW that hosts another plug-in and lets the SSL UC1 work it through
**ORC**, the controller software of Störsender Studio. It comes in two kinds:

- **ORC Link** works the UC1's channel strip.
- **ORC Link Bus** works the UC1's bus compressor.

Formats: VST3 on macOS, Windows and Linux, and AU on macOS.

**Status: stage 2 of the build plan ([PLAN.md](PLAN.md), [PLAN-STAGE2.md](PLAN-STAGE2.md)).** Each
instance hosts one plug-in, VST3 on every system and AU on macOS. The plug-in's own window sits under
ORC Link's bar. ORC Link reports the plug-in's latency, saves it with the project, and passes the audio
through in time when the plug-in is missing on another computer. ORC Link has 512 parameters for the
DAW's automation. Parameter 1 is the plug-in's first parameter, parameter 2 its second, and so on.
Bypass fades to the input in 10 ms, delayed by the plug-in's latency. A sidechain input passes on to
the plug-in's sidechain. The control maps and the UC1's pots and keys come in the next stages.

## The plug-in list

The first time the list opens, ORC Link scans the computer's plug-ins with a small program of its own,
`orclink-scanner`, one plug-in at a time. A plug-in that crashes or does not answer within 60 seconds
goes on a skip list, and the DAW keeps running. The list is saved in ORC's settings folder
(`ORC Link/plugins.xml`) and is the same for every DAW. **Rescan** looks for new and changed plug-ins,
**Try skipped again** scans the skipped ones once more.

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
loading the plug-ins through JUCE's hosting with the test plug-ins of `tests/testfx` inside) and installs
the plug-ins into `~/Library/Audio/Plug-Ins`. The test plug-ins are built for these checks only and are
never installed.
`scripts/build-linux-docker.sh` builds and tests the Linux version in an Ubuntu 24.04 container.

For testing against ORC's `daw_check` or another port, set `ORCLINK_PORT`:

```bash
ORCLINK_PORT=49911 build/hub_probe_artefacts/Release/hub_probe --secs 6
```

## Licence

ORC Link is free software under the GNU Affero General Public License, version 3 ([LICENSE](LICENSE)).
It is built with [JUCE](https://juce.com), which it uses under the AGPLv3.

© Störsender Studio
