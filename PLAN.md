# ORC Link: build plan, stage 1

ORC Link is a plug-in that hosts another plug-in inside a DAW and lets the SSL UC1 work it through ORC,
as SSL's 360 Link does for SSL 360. The full plan (German) is `Rea-Sixty/.local-docs/orc-link-plan.md`;
Frank's decisions are its section 17 (17.12.2026). This file is stage 1 of that plan's section 14 only.

**Marks:** [V: source] checked, with source, on 17.12.2026 · [C: file:line] read in code ·
[E] my proposal · [open] not decided or not checked.

---

## 1. What stage 1 delivers

Plan section 14, stage 1: the skeleton, with Frank's format decision (F13) applied.

1. **Two plug-ins**, built from one source tree:
   - **ORC Link** (works the UC1's channel strip, part `cs`)
   - **ORC Link Bus** (works the UC1's bus compressor, part `bc`)
   SSL ships the same split (360 Link and 360 Link Bus Compressor) [V: plan section 1, UG p. 15, 24, 26].
   JUCE builds one plug-in per target, so these are two binaries [E].
2. **Formats:** VST3 on macOS, Windows and Linux, AU on macOS. No AAX (F3, Pro Tools waits).
3. **Audio passes through unchanged**, mono and stereo, zero latency. Nothing is hosted yet (stage 2).
4. **The hub:** one per plug-in binary per process, shared by every instance in that process. It
   - reads ORC's port from ORC's own settings file, read-only (section 4),
   - connects to ORC on `127.0.0.1`, says `hello` as plan section 4.1 describes, and reconnects on its own
     when ORC is not running, quits, or closes the bridge (REAPER with Rea-Sixty takes the surfaces),
   - reports its instances to ORC (`inst`, plan 4.2) and, when ORC selects one of them (`ssel`), sends the
     `strip` line for it: track name, colour, number, plug-in name ("no plug-in" in stage 1),
   - closes when the last instance in the process goes away, so the ORC slot frees.
5. **A small window** per instance: ORC connection state (connected / slot / port / ORC's error text,
   e.g. "all three DAW slots are taken"), the host's name, this instance's track name and colour, whether
   the UC1 has it selected. No plug-in browser yet (stage 2).
6. **Track name and colour** come from the host where it sends them (JUCE `updateTrackProperties`, fields
   `name` and `colourARGB`, both `std::optional`) [C: JUCE 8.0.12
   `juce_audio_processors_headless/processors/juce_AudioProcessor.h:1319-1326`; re-checked on 9.0.7 once
   fetched]. JUCE passes **no track index**, so the order is the order of insertion [C: same lines]. The
   VST3 index (`kChannelIndexKey`) needs a step below JUCE; that is stage 5 (instance order) [E].

What stage 1 does **not** do: host a plug-in, maps, parameters, bypass, meters, GR, SOLO/CUT, Extended
Functions. Those are stages 2-5 of the plan.

Frank will see in stage 1: ORC Link loads in Logic (AU) and Studio Pro 8 (VST3), sound is untouched, ORC's
DAW page shows the connection, and, once ORC has the instance list (being built in the Rea-Sixty session),
the UC1's CHANNEL encoder steps through the ORC Link instances and shows each one's track name and number.

## 2. Framework and licences

| Fact | Source |
|---|---|
| JUCE modules are dual-licensed AGPLv3 / commercial JUCE licence; examples ISC | [V: github.com/juce-framework/JUCE `LICENSE.md`] |
| Latest JUCE release is **9.0.7** (07 Dec), with 8.0.18-security beside it | [V: github.com/juce-framework/JUCE/releases] |
| JUCE 9.0.7 needs CMake ≥ 3.22 and C++17 | [V: JUCE 9.0.7 `README.md`] |
| Xcode 27 does not support deployment targets below macOS 12.0 (JUCE 9.0.6 note) | [V: JUCE 9.0.7 `BREAKING_CHANGES.md`] |
| Linux builds of JUCE 9 need `libxi-dev` and `libegl-dev` among others | [V: JUCE 9.0.7 `BREAKING_CHANGES.md` 9.0.0] |
| `AudioPluginFormatManager::addDefaultFormats()` is removed; use `addDefaultFormatsToManager()` | [V: same, 8.0.9; docs.juce.com `AudioPluginFormatManager`] |
| JUCE 8 has no splash screen any more (`JUCE_DISPLAY_SPLASH_SCREEN` is ignored with a warning) | [C: JUCE 8.0.12 `juce_gui_basics/juce_gui_basics.cpp:60-62`]; for 9.0.7 re-checked once fetched |
| VST3 SDK is MIT | [V: plan section 10, local `~/Documents/dev/vst3sdk` 3.8.1 `LICENSE.txt`] |
| Installed here: Xcode 27.2, CMake 4.3.1, arm64 Mac | [V: `xcodebuild -version`, `cmake --version`, `uname -m`] |
| DAWs installed on this Mac: Logic Pro, Studio Pro 8, REAPER, Pro Tools | [V: `ls /Applications`] |

Decisions [E]:
- **JUCE 9.0.7**, pinned by tag, fetched by CMake (FetchContent) like TRAPS does with 8.0.12
  [C: `Abzug/CMakeLists.txt:8-20`]. 9.0.7 rather than TRAPS' 8.0.12 because it is current and gets the
  security fixes. ORC Link's own code is **AGPLv3** (`LICENSE` with the full text). JUCE under AGPLv3 means
  the repository must stay public (F12: it will be).
- **macOS 12.0** deployment target (forced by Xcode 27, see above), **universal** (arm64 + x86_64) like
  ORC [C: `Rea-Sixty/extension/CMakeLists.txt:1582`]. Development builds arm64 only, for speed.
- Company name in the DAW's plug-in list: **"Störsender Studio"** (Franks rule: „Störsender Studio"
  everywhere). TRAPS still says "Stoersender" [C: `Abzug/CMakeLists.txt:33`]. If any host or `auval`
  trips over the "ö", I fall back to "Stoersender Studio" and say so.
- Manufacturer code `Strs` (TRAPS' [C: `Abzug/CMakeLists.txt:34`], one vendor in Logic's list), plug-in
  codes `OrcL` and `OrcB`. Bundle ids `ch.stoersender.orclink` and `ch.stoersender.orclinkbus` (ORC is
  `ch.stoersender.orc` [C: `Rea-Sixty/extension/CMakeLists.txt:1629`]).

## 3. Files

```
CMakeLists.txt                 JUCE 9.0.7, the two plug-ins, core library, tests, host_check
LICENSE                        AGPLv3, full text
README.md                      what it is, how to build, licence
PLAN.md                        this file
src/core/                      no GUI, no audio: JUCE juce_core only, so the tests need nothing else
  Json.h/.cpp                  lines out (ASCII only, \uXXXX above 0x7F), lines in (parse ORC's lines)
  Protocol.h/.cpp              hello, inst, strip lines; ORC's hello answer, ssel, spick, error, ping
  OrcSettings.h/.cpp           ORC's port from <ORC folder>/rme.json, default 49910
  Instances.h/.cpp             the hub's instances: id, part, track, colour, order; the selection per part
  Hub.h/.cpp                   socket thread, connect/reconnect, out queue, dispatch of ORC's lines
src/plugin/
  Processor.h/.cpp             AudioProcessor: pass-through, registers with the hub, track properties
  Editor.h/.cpp                the status window
tests/                         one console program per area, run by ctest
  test_json.cpp                escaping, parsing, ORC's own example lines from the protocol doc
  test_settings.cpp            rme.json: present, missing, bad port, no "daw" block
  test_instances.cpp           add/remove/order, selection, ids unique per hub
  test_hub.cpp                 hub against a fake ORC (TCP server inside the test): hello fields,
                               inst/ssel/strip flow, ORC refuses, ORC drops and comes back, last
                               instance closes the connection
tools/host_check.cpp           loads the built ORC Link (VST3, and AU on the Mac) through JUCE's own
                               hosting, plays noise through it, checks output == input and latency 0
scripts/validate-mac.sh        builds Steinberg's validator from ~/Documents/dev/vst3sdk, runs it on both
                               .vst3; runs auval on both AUs; runs host_check
scripts/build-linux-docker.sh  builds and runs the tests in an Ubuntu 24.04 container
.github/workflows/build.yml    macOS, Windows, Linux builds and tests (runs only once the repo is pushed)
docs/SESSION_2026-12-17.md     session notes
```

## 4. The connection to ORC

Read from ORC's code, not assumed:
- Port: `daw.port` in `rme.json` [C: `Rea-Sixty/extension/src/RmeManager.cpp:209`, `:328-331`],
  default 49910 [C: `tests/test_rme_osc.cpp:289`], an impossible port falls back to 49910 [C: `:300`].
- `rme.json` lies in ORC's folder [C: `orc/OrcConfig.h:13-15`]: `~/Library/Application Support/ORC`
  [C: `src/OrcFiles.h:179-183`], `%APPDATA%\ORC` [C: `src/OrcFiles.h:56-60`], `$XDG_CONFIG_HOME/ORC` or
  `~/.config/ORC` [C: `src/OrcFiles.h:199-210`]. ORC is its only writer [C: `orc/OrcConfig.h:5-10`];
  ORC Link only reads it, on every connect attempt, so a changed port is picked up without a restart.
- Lines: one JSON object per line, ASCII out, `ping`/`pong`, unknown fields ignored, `hello` first
  [V: `daw-bridge-protocol.md` sections 1, 2, 4].

hello (plan 4.1; `owns` and `daw` from section 2 of the protocol):
```json
{"ev":"hello","proto":1,"daw":"Studio Pro","ver":"0.1.0","owns":["strip"],
 "host":"Studio Pro","pid":4711,"group":"Studio Pro:4711","join":"auto"}
```
Both plug-ins in one DAW process send the same `group`, so ORC can put them, and the DAW's Mackie Control
slot, into one slot (plan section 3, F4).

Reconnect [E]: every 2 s while ORC is not there; after ORC refuses (`error` then close, e.g. the bridge is
off), every 5 s. Nothing ever blocks the audio thread: the audio thread does not touch the hub in stage 1
at all.

**Open, asked of the Rea-Sixty session (protocol side) on 17.12.**, written into the shared notes folder
as `orc-link-protocol-assumptions.md`:
- Q1 two hubs from one process, same `group`: one slot?
- Q2 how an instance leaves (`inst` with `"gone":true` proposed)
- Q3 does ORC send `ssel` right after the first `inst`, and `"id":""` when the selected one leaves
- Q4 who blanks a part when the selection moves to another hub (ORC proposed)
- Q5 does `spick` stay
- Q6 when `daw_check` accepts `inst`/`ssel`

I build the hub to the answers. Until ORC has `inst`/`ssel`, today's ORC answers `inst` with an `error`
(unknown ev) [C: `orc/DawBridge.cpp` end of `line_`, "unknown ev"], so in stage 1 the UC1 shows ORC Link
only with the ORC build from the Rea-Sixty session.

## 5. How it is tested

Automated, by me, on this Mac:
1. `ctest`: the four test programs above, including the hub against a fake ORC over real TCP.
2. **`daw_check`** from the Rea-Sixty build (`extension/build/daw_check`, ORC's own bridge code on its own
   port, needs neither ORC nor a surface [V: protocol section 9]): ORC Link's hub run against it must give
   **no FAIL** (a WARN "no strip within 3 s" is expected: ORC Link sends no `ch` strips). Run with the
   daw_check that knows `inst` once the Rea-Sixty session has it (Q6); until then only the hello part.
3. **Steinberg's VST3 validator**, built from the local VST3 SDK 3.8.1, on both `.vst3`.
4. **`auval`** (macOS' own) on both AUs. It only finds AUs in a plug-in folder, so the script copies the
   built plug-ins to `~/Library/Audio/Plug-Ins/Components` and `~/Library/Audio/Plug-Ins/VST3`. They then
   show up in Frank's DAWs too, which is what he needs for testing anyway.
5. **`host_check`**: loads each built plug-in through JUCE's hosting, as a DAW would, and checks the audio
   is bit-identical.
6. **Linux**: the build and `ctest` in an Ubuntu 24.04 Docker container (Docker is installed here
   [V: `which docker`]).
7. **Windows**: only in GitHub Actions, so **not before the push** (Frank decides when). Until then
   Windows is written but unbuilt, and I say so.

I do **not** open any DAW or app. Frank tests by hand (section 7).

## 6. Downloads this needs (asking with this plan)

- **JUCE 9.0.7** from `github.com/juce-framework/JUCE` (git, tag `9.0.7`), by CMake at configure time
  (size not known in advance; the JUCE repo is large, a shallow fetch of the tag is used).
- **Docker image `ubuntu:24.04`** from Docker Hub, plus Ubuntu's packages for JUCE on Linux (compiler,
  CMake, ALSA, X11, `libxi-dev`, `libegl-dev`, FreeType, …) inside the container.
- The **AGPLv3 text** for `LICENSE`, from `gnu.org/licenses/agpl-3.0.txt`.
- Nothing else. The VST3 validator comes from the VST3 SDK already on disk.

## 7. What Frank tests after stage 1

On the Mac (Logic Pro, Studio Pro 8, REAPER are installed):
1. **Logic Pro:** insert "Störsender Studio → ORC Link" (AU) on a track, and "ORC Link Bus" on a bus. Play:
   sound unchanged. The window says "ORC: connected, slot N". ORC's DAW page lists the connection.
2. **Studio Pro 8:** the same with the VST3; the window shows the track's name and colour (Studio Pro sends
   them; Logic may not [open]).
3. **Several instances** on several tracks, with the ORC build that has the instance list: CHANNEL encoder
   steps through the ORC Link instances, the UC1 shows track name and number; the second encoder steps
   through the ORC Link Bus instances.
4. **Quit ORC while the DAW plays**: no click, no hang; ORC Link says "ORC: not running" and reconnects on
   its own when ORC is back.
5. **REAPER with Rea-Sixty holding the surfaces:** ORC Link loads, passes sound, says ORC closed the
   connection, and does nothing else.

Windows and Linux: once pushed and built by GitHub Actions (StoerPC for Windows).

## 8. Repository

- `git init` here, commits in English, **no GitHub repository and no push** until Frank says so.
- Will become `acklin83/orc-link`, public, AGPLv3 (F12).
