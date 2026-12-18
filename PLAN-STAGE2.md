# ORC Link: build plan, stage 2 (hosting)

Stage 2 of section 14 of the plan (`Rea-Sixty/.local-docs/orc-link-plan.md`). Stage 1 is `PLAN.md`, built
and green (17.12.2026). Frank approved the stage-2 build on 18.12.2026, with this plan to be cleared first.

**Marks:** [V: source] checked, with source · [C: file:line] read in code (JUCE 9.0.7 in
`build/_deps/juce-src`, read 18.12.2026) · [R] from the Rea-Sixty session's research, 18.12.2026, not
re-read by me · [E] my proposal · [open] not decided or not checked.

---

## 1. Scope

Section 14, item 2 of the plan, as Frank set it on 18.12.2026:

- the plug-in list, with the scan in its own process
- loading a plug-in from the ORC Link window, with its window embedded
- latency
- saving and loading the state
- a missing plug-in
- the bypass parameter

Decisions that still apply: host VST3, the same on every platform, bypass dims the rings (stage 4), all
parameters automatable (F7).

Like SSL 360 Link [R: SSL 360 v2.2.12 release notes 15.12.2026 and the Link manual]:
- one ORC Link instance hosts **exactly one** plug-in. Several plug-ins on one track means several ORC Link
  instances, and the UC1 steps between them (CHANNEL / second encoder, stage 1 already).
- ORC shows the hosted plug-in's name instead of "ORC Link". In stage 2 the `inst` and `strip` lines carry
  that name (they have a `plugin` field since stage 1) [C: `src/core/Hub.cpp:124`].
- No chain inside one instance (Frank turned that down). SSL 2.2's "DAW Tracks" needs nothing in ORC Link:
  ORC already does that over MCU/HUI.

**Not in stage 2:** maps, UC1 control of parameters, meters, GR, SOLO/CUT (stages 3-5); hosting CLAP.

**Frank, 18.12.2026:** Q1 host **VST3, plus AU on the Mac**; Q2 **512** parameters; Q3 sidechain **now**;
plan approved to build.

## 2. Plug-in list and scan

1. **Formats hosted:** VST3 on macOS, Windows and Linux, and AU on macOS (Frank, Q1). JUCE hosts them
   through `VST3PluginFormat` and `AudioUnitPluginFormat`, switched on by `JUCE_PLUGINHOST_VST3` /
   `JUCE_PLUGINHOST_AU` [C: `juce_audio_processors_headless/format/juce_PluginFormatDefs.h:54-62`,
   `juce_audio_processors/format/juce_AudioPluginFormatManagerHelpers.cpp:38-50`]. Maps (stage 3) go by
   plug-in ID, so the AU and the VST3 of one plug-in need a map each.
2. **Effects only.** Instruments and MIDI-only plug-ins are left out. ORC Link and ORC Link Bus never list
   themselves (no ORC Link inside ORC Link) [E].
3. **One list per user**, shared by every DAW, both plug-ins and every instance. Stored at
   `<ORC folder>/ORC Link/plugins.xml` (`<ORC folder>` as stage 1 reads it: macOS
   `~/Library/Application Support/ORC`, Windows `%APPDATA%\ORC`, Linux `$XDG_CONFIG_HOME/ORC`)
   [C: `src/core/OrcSettings.cpp`] [E]. Two DAWs scanning at the same time do not write over each other
   (`juce::InterProcessLock`) [E].
4. **The scan runs in a separate program, `ORC Link Scanner`.** A plug-in that crashes or hangs while
   it is being scanned takes only the scanner down, not the DAW.
   - It is a small console program, built from this repo and shipped inside each plug-in bundle:
     `Contents/Helpers/` on macOS (re-signed with the bundle), `Contents/Resources/` on Windows and Linux. VST3 is a bundle folder on all three systems
     [C: `extras/Build/CMake/JUCEUtils.cmake:926`, `:1157`, `:1270`]; the AU bundle on macOS too.
   - ORC Link finds it from its own binary: `File::currentExecutableFile` is the plug-in, not the DAW
     (macOS/Linux `dladdr`, Windows the module's file name)
     [C: `juce_core/native/juce_SharedCode_posix.h:638-653`, `juce_Files_windows.cpp:748-750`].
   - JUCE has the hook for this: `KnownPluginList::CustomScanner::findPluginTypesFor`
     [C: `juce_audio_processors/scanning/juce_KnownPluginList.h:192-216`]. Its AudioPluginHost scans out
     of process the same way, with `ChildProcessCoordinator` / `ChildProcessWorker`
     [C: `extras/AudioPluginHost/Source/UI/MainHostWindow.cpp:42-106`, `HostStartup.cpp:43`].
   - One scanner run per plug-in file (or AU component). If it dies or does not answer within 60 s,
     that plug-in goes on the **skip list** (JUCE's blacklist: a `false` from the custom scanner puts it
     there [C: `juce_KnownPluginList.cpp:195-196`]), and the scan goes on with the next one [E].
   - Only new or changed plug-in files are scanned again (file date) [E].
5. **When:** the first time the plug-in list is opened on a computer, and on **Rescan** [E]. The window
   shows progress and how many were skipped; **Try skipped again** scans them once more [E].
6. ⚠ [open] Apple silicon with a DAW running under Rosetta: the scanner starts in its native architecture
   and may list plug-ins the DAW cannot load. Checked only when it happens.

## 3. Loading and the window

1. **The ORC Link window:** a bar at the top (stage 1's status: ORC connection, track, selected or not),
   with a **plug-in menu** (search field, sorted by maker), **Remove** (empty again), and the hosted
   plug-in's own window below it [E]. A plug-in without a window gets JUCE's generic parameter list.
2. **Window embedding:** JUCE embeds the VST3 editor as a component (`createEditor`, X11 on Linux through
   `XEmbedComponent`) [C: `juce_audio_processors/format_types/juce_VST3PluginFormat.cpp:574`, `:635`].
   ORC Link's window takes the hosted window's size plus the bar, and follows it when it resizes [E].
   ⚠ [open] Scaling on Windows with display scaling and on Linux: only Frank's test shows it.
3. **Loading** happens on the message thread. The new plug-in gets ORC Link's channel layout, sample rate
   and block size before it replaces the old one; the audio thread switches over between two blocks, and
   the old plug-in is deleted afterwards on the message thread [E]. While the switch is in progress a block
   passes through dry instead of waiting [E].
4. **Channels:** mono or stereo, as in stage 1. A plug-in that has no mono layout runs in stereo on a mono
   track, with the same signal on both inputs and the left output used [E].
5. **Sidechain (Frank, Q3):** ORC Link gets a second input, "Sidechain", mono or stereo, off until the DAW
   switches it on. If the hosted plug-in has a sidechain input, it gets that signal; if ORC Link's is off,
   the hosted plug-in's is switched off too, or gets silence where it cannot be switched off [E].

## 4. Latency

- ORC Link reports the hosted plug-in's latency as its own (`setLatencySamples`). When the hosted plug-in
  changes it, ORC Link passes the change on; JUCE turns that into VST3 `kLatencyChanged` and AU
  `kAudioUnitProperty_Latency` [C: `juce_audio_plugin_client_VST3.cpp:1566`,
  `juce_audio_plugin_client_AU_1.mm:2040-2041`].
- Tail length is passed on too [E].
- In bypass the reported latency stays (section 6).

## 5. State

Saved in the DAW project, inside ORC Link's state (stage 1 format `ORCLINK v=1`, becomes `v=2`):
- the hosted plug-in's description (JUCE `PluginDescription` as XML: name, maker, version, format, file,
  VST3 ID),
- its state blob (the plug-in's own `getStateInformation`),
- the parameter pool's assignment (section 7),
- ORC Link's bypass.

Loading the project loads the plug-in by its ID, then gives it its blob [E]. A stage-1 state (`v=1`) loads
as an empty ORC Link.

## 6. Bypass

- ORC Link gets a **bypass parameter** (`getBypassParameter`). JUCE flags it to the DAW as VST3
  `kIsBypass` and links it to AU `kAudioUnitProperty_BypassEffect`
  [C: `juce_audio_plugin_client_VST3.cpp:921`, `juce_audio_plugin_client_AU_1.mm:604-608`, `:775-781`].
  With its own bypass parameter, ORC Link does the bypassing itself in `processBlock`
  [C: `juce_audio_processors_headless/processors/juce_AudioProcessor.h:204-206`]. The DAW's bypass
  button then writes this parameter; stage 4's IN key writes the same one.
- ORC Link always bypasses on its own: a 10 ms fade to the input, delayed by the reported latency, so
  nothing jumps in time. The hosted plug-in keeps running, so it has no stale audio when it comes back.
  Changed while building (18.12.2026): the first plan used the hosted plug-in's own bypass where it has
  one. JUCE's VST3 wrapper gives every JUCE-built plug-in such a parameter, and its default bypass passes
  the input without the latency [C: `juce_audio_plugin_client_VST3.cpp:3924-3927`,
  `juce_audio_processors_headless/processors/juce_AudioProcessor.cpp:608-619`; host_check showed the
  64-sample jump]. The hosted plug-in's bypass parameter stays out of the pool.

## 7. Every parameter automatable (F7)

A VST3 or AU plug-in has a fixed parameter list, known when the DAW loads it [E: why every hosting
plug-in uses a pool]. So ORC Link has a **pool of N parameters** (N: question Q2):

- Slot *k* is the hosted plug-in's parameter *k* (in the plug-in's own order, its bypass left out).
  Slots without a parameter are named "–".
- Name, value text ("−3.5 dB") and step count come from the hosted parameter. When the plug-in changes,
  ORC Link tells the DAW the names changed; JUCE sends VST3 `kParamTitlesChanged` (step counts included)
  and AU `ParameterList`/`ParameterInfo` [C: `juce_audio_plugin_client_VST3.cpp:1518-1523`, `:926-951`;
  `juce_audio_plugin_client_AU_1.mm:2043-2046`]. ⚠ [open] Whether every DAW shows the new names without
  reloading the project: Frank's test.
- DAW automation moves the hosted parameter. Moving a knob in the hosted plug-in's window moves the pool
  parameter, with begin/end of the gesture, so the DAW records it (touch). Neither direction echoes back [E].
- The parameter IDs are fixed (`p001` … `pN`, `bypass`) and must never change after the first release,
  or saved automation is lost [E]. That is why N is decided now.
- Parameters beyond N are not automatable through the DAW; they still work in the plug-in's window [E].

## 8. A missing plug-in

When the project names a plug-in this computer does not have [E]:
- audio passes through dry (delayed by the last known latency, so the track stays in time),
- the window says: "<plug-in> by <maker> is not installed." with **Try again** (after installing:
  rescan, then load),
- the description, blob and parameter values stay in the state unchanged, so saving the project keeps
  them for the computer that has the plug-in,
- ORC shows the plug-in's name with "(missing)" [E].

## 9. Checks without a DAW

1. **Two test plug-ins**, built only for tests, never shipped [E]:
   - `orclink-testfx`: gain, a latency parameter, its own bypass parameter, a state blob.
   - `orclink-crashfx`: crashes as soon as it is scanned.
2. **ctest:** state v2 round trip (also v1 → empty), pool assignment and names, missing-plug-in state kept
   byte for byte, skip list.
3. **Scanner test:** the scanner lists `orclink-testfx`, puts `orclink-crashfx` on the skip list, and
   carries on [E].
4. **host_check** (from stage 1) grows: it loads ORC Link, gives it a state naming `orclink-testfx`, and
   checks gain, reported latency, bypass with the right delay, the state round trip, and the missing case
   (test plug-in moved away) [E].
5. VST3 validator and `auval` for ORC Link and ORC Link Bus, as in stage 1. Linux build in Docker, GitHub
   Actions for macOS, Windows and Linux. All automated runs keep `ORCLINK_PORT=9` (rule).

What only Frank can check: the embedded windows, the plug-in menu, renamed parameters in the DAW's
automation lane, and real third-party plug-ins.

## 10. What Frank tests after stage 2

- **Logic (AU):** load a VST3 into ORC Link, save, reopen; automation of a pool parameter; bypass.
- **Studio One, Cubase, Live or Bitwig (VST3):** same, plus several ORC Link instances on one track,
  stepped with the UC1's CHANNEL encoder (the UC1 display shows the hosted plug-in's name).
- **A project with a plug-in removed:** audio passes, the window names the missing plug-in, saving keeps it.
- **Windows and Linux:** only if Frank has a machine with a DAW; otherwise CI only.

## 11. Questions for Frank

Answered by Frank on 18.12.2026:
- **Q1 Formats hosted:** VST3 only, or AU on the Mac as well? → **VST3, plus AU on the Mac.**
- **Q2 Pool size N** (section 7): 256, 512 or 1024? → **512.**
- **Q3 Sidechain:** now or later? → **now.**

## 12. Checked and not checked

- **Checked (JUCE 9.0.7 source, 18.12.2026):** CustomScanner, AudioPluginHost's out-of-process scanner,
  plug-in binary path from inside a plug-in, VST3 bundle layout on all three systems, hosted VST3 bypass,
  bypass in the VST3 and AU wrappers, latency and parameter-name updates to the DAW, X11 editor embedding.
- **Not checked:** how DAWs react to renamed pool parameters (Logic, Studio One, Cubase, Live, Bitwig);
  editor scaling on Windows and Linux; Rosetta (section 2.6); SSL's release notes and Link manual (taken
  from the Rea-Sixty session, [R]).
