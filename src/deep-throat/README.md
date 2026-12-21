# Fairy Tapes · Deep Throat

Deep Throat is a VST3 channel strip for a single voice track. It evens out the level, turns breaths down, cleans up rumble, mud and harsh resonances, tames sibilance, compresses and adds a last touch of tone. The chain is fixed and there are few controls: put it on the vocal track, pick a mode (Speak, Sing or Puke) and adjust the knobs. Input and output are stereo; mono in to mono out also works.

**Status:** audio engine and editor are finished and their tests pass on Linux (2026-10-31); the LATENCY setting (MIX / LIVE, for recording through the plug-in) was added on 2026-11-02. Not verified yet: tuning on real voices (every threshold is set on synthetic signals), colours and the panel flip inside a real host, and the Windows and macOS builds (CI builds them on merge to `master`).

![Deep Throat panel](docs/images/panel.png)

*The panel, from the HTML preview the editor reproduces.*

## When to use it

- **Speak:** spoken word. Podcast hosts and guests, voice-over, narration, interviews. The Rider works hardest here (up to ±6 dB), the compressor is gentle (2:1, clean) and the Tone knob adds presence.
- **Sing:** sung vocals, lead or backing. The Rider is slower and smaller (up to ±4 dB), the compressor runs at 3:1 with even-harmonic colour (Dist 2) and the Tone knob adds air.
- **Puke:** extreme vocals such as screams and growls. These are noisy and have no clear pitch, so breath detection works on level only. The Rider barely moves (up to ±3 dB), the de-esser is almost off, the compressor is heavy (8:1, odd-harmonic Dist 3) and the Tone knob cuts mud while keeping the mids.

In every mode you can switch single modules off with their IN button, and use Breath Listen or De-ess Listen to hear exactly what is being removed.

To record or perform through the plug-in, set **LATENCY** to **LIVE** on the back panel (SETTINGS > BEHAVIOUR): no delay at all, at the price of a simpler and later breath reduction (see [Latency](#latency)). Mixing stays on **MIX**, the default.

## Signal flow

![Deep Throat signal flow](docs/images/routing.png)

In engine order:

1. **Input** sets the level going into the chain.
2. **Detection** runs on the live signal after Input, summed to mono (L+R)/2: a level meter for the Rider and the breath detector of the current mode.
3. **Look-ahead delay** (LATENCY MIX only). The audio waits about 100 ms so the breath detector can see a breath before it reaches the reducer. With LATENCY LIVE there is no delay.
4. **Rider** rides the vocal level toward a target. It holds still during breaths and silence.
5. **Breath control** turns breaths down.
6. **Corrective EQ** removes rumble, cuts mud at 300 Hz and notches a ringing resonance.
7. **De-esser** turns down the sibilant band only.
8. **Compressor** with optional harmonic distortion and parallel Mix.
9. **Tone** is one knob for warmth, presence and air.
10. **Listen** (when on) replaces the chain output with what the de-esser or the breath reducer removes.
11. **Output** sets the final level.

Bypass replaces everything with the input, delayed by the same latency (none in LIVE).

### The blocks in detail

- **Rider:** automatic level rider. It works on level only (200 ms RMS window), never on pitch. It moves the gain toward the Target by at most ±Range dB, with a limited slope. It holds still where Breath control detects a breath and when the level is below -60 dB.
- **Breath control:** a breath reducer, not a gate. It lowers the signal by up to 12 dB × Amount (attack 5 ms, release 30 ms), in proportion to the breath probability. The detector works on the mono sum (L+R)/2, so both channels get the same gain. Speak and Sing use a spectral detector. Puke uses a level detector (no spectral analysis, because growls and screams are noisy and have no pitch).
- **Puke detector details:** the 300 ms voice context is needed only to enter a breath, not to stay in it, so long breaths are reduced to their end within limits (see Known limits: past about 0.7 to 0.8 s the 2 s decay of the phrase tracker releases them before the cap). A quiet passage is treated as a breath for at most 1.5 s. After that, the same passage is no longer reduced until the voice comes back: a level close to the previous scream, or a rise of at least 8 dB above the passage (so a voice quieter than the scream also counts).
- **Corrective EQ:** high-pass (12 dB/oct), mud cut at 300 Hz (Q 1) and a dynamic notch (Q 8) that follows the most prominent persistent resonance between 1 and 6 kHz. The notch goes down to 6 dB at the default EQ Amount (12 dB at 100%). EQ Amount scales all three.
- **De-esser:** split band. Linkwitz-Riley crossover at Freq, linked mono detector. It reduces the high band only (4:1, up to 12 dB × Amount).
- **Compressor:** a compressor with program-dependent release and two distortion modes. Feed-forward, with a logarithmic detector and a high-pass on the detector only. 6 dB soft knee, times tied to the ratio, distortion that grows with gain reduction and with a fast attack, parallel Mix. In Dist 3 only the added distortion products are band-limited (30 Hz to 12 kHz), not the signal: with no reduction the response stays flat. Its character is inspired by the Distressor, a hardware compressor by Empirical Labs. Deep Throat does not model that circuit and is not affiliated with or endorsed by Empirical Labs.
- **Tone:** one knob over three filters (mud 250 Hz, presence 3.5 kHz, air shelf 12 kHz), with a curve per mode. 50% is neutral.

With its IN off a module passes the signal through (latency unchanged). Every module keeps running in the background, so switching it back on does not jump. IN, Bypass and both Listen switches crossfade over 5 ms.

## Modes

The mode sets internal values across the whole chain:

| Block | Speak | Sing | Puke |
|---|---|---|---|
| Breath detector | spectral | spectral | level |
| Rider (max range, slope) | ±6 dB, 8 dB/s | ±4 dB, 4 dB/s | ±3 dB, 2 dB/s |
| EQ: high-pass, cut at 300 Hz | 80 Hz, -2 dB | 70 Hz, -3 dB | 60 Hz, -4 dB |
| De-esser | normal | normal | Amount × 0.15 |
| Compressor (AUTO) | 2:1, no distortion | 3:1, Dist 2 | 8:1, Dist 3 |
| Tone | more presence | more air | cuts mud, keeps the mids |

The EQ values are those at the default EQ Amount (50%).

## Controls

25 parameters, all automatable. Normalized values are 0 to 1.

| Name | Range | Default | What it does |
|---|---|---|---|
| Bypass | on/off | off | Outputs the delayed input (latency unchanged) |
| Mode | Speak / Sing / Puke | Speak | Picks the internal values and the breath detector |
| Input | -12 to +12 dB | 0 dB | Input gain |
| Rider Target | -30 to -10 dBFS | -20 dBFS | Level the Rider moves the voice toward |
| Rider Range | 0 to 100% of the mode's maximum | 50% | Maximum Rider movement |
| Breath | 0 to 100% | 50% | Breath reduction, up to 12 dB |
| Breath Sensitivity | 0 to 100% | 50% | Higher = also detects fainter breaths |
| Breath Listen | on/off | off | Plays only what the breath reducer removes |
| EQ Amount | 0 to 100% | 50% | Scales the high-pass (× (0.5 + Amount)), the mud cut and the notch (× 2·Amount); 0 = cut and notch off |
| De-ess | 0 to 100% | 50% | Maximum reduction 12 dB × Amount |
| De-ess Freq | 4 to 10 kHz (log) | 6.5 kHz | Crossover and detector frequency |
| De-ess Listen | on/off | off | Plays only the band the de-esser removes |
| Compressor | 0 to 100% | 50% | Threshold -6 - 24·Amount dBFS, with makeup gain |
| Comp Mix | 0 to 100% | 100% | Parallel compression: 0 = only the compressor's input signal |
| Comp Ratio | AUTO, 2, 3, 4, 6, 8, 10, 20 :1 | AUTO | AUTO uses the mode's value |
| Comp Dist | AUTO, OFF, Dist 2, Dist 3 | AUTO | Even (Dist 2) or odd (Dist 3) harmonics; AUTO uses the mode's value |
| Comp SC HPF | OFF, 80 Hz, 150 Hz | 80 Hz | High-pass on the detector only |
| Tone | 0 to 100% | 50% | Neutral at the centre; below = warmer, above = more presence or air |
| Output | -12 to +12 dB | 0 dB | Output gain |
| Rider In | on/off | on | Includes the module |
| Breath In | on/off | on | Includes the module |
| EQ In | on/off | on | Includes the module |
| De-ess In | on/off | on | Includes the module |
| Comp In | on/off | on | Includes the module |
| Tone In | on/off | on | Includes the module |

Breath Listen takes precedence over De-ess Listen. Breath Listen also works with Breath In off (you hear what the reducer would remove).

## Latency

The **LATENCY** setting on the back panel (SETTINGS > BEHAVIOUR) chooses between two ways of working. It is saved with the project, it is not a parameter and it cannot be automated.

- **MIX** (default): 80 ms of look-ahead plus one frame of the spectral detector (`nextPow2(20 ms · sample rate)` samples): about 101 ms at 48 kHz. It is the same in every mode (in Puke the level detector has zero latency and simply gets more look-ahead). The host compensates it, so in a mix nothing is late. The breath detector sees each breath before it reaches the reducer.
- **LIVE**: no look-ahead and latency 0, for recording or playing through the plug-in. Breath detection uses the level detector in every mode, Speak and Sing included (the spectral detector needs its look-ahead). Breaths are therefore reduced worse: the reduction starts about 80 ms after a breath begins (the detector's minimum duration), so the first part of every breath goes through, and in Speak and Sing a breath is only recognised by level (about 20 dB under the phrase), not by its sound. Everything else in the chain works as in MIX. The front panel shows **LEVEL DETECTOR · LIVE** in amber in the MODE box, and the faint detector label of BREATH reads LEVEL.

The plug-in reports the latency to the host. Changing LATENCY asks the host to re-read it (`restartComponent(kLatencyChanged)`); the new setting takes effect when the host restarts the processing, which most hosts do at once. Bypass and the IN buttons do not change the latency. A sample-rate change changes the MIX latency, and the host reads it again after `setupProcessing`.

## Editor

The editor opens from the host like any VST3 editor. It is 1000 × 614, scaled by the host's scale factor and by **SIZE** (75, 90, 100 or 125 %, on the back). If the host refuses a new window size, the window stays as it is and the choice applies the next time the editor is opened.

- **Front:** one control for each of the 25 parameters. On a knob, double-click sets the default value and the mouse wheel turns it (2 % of its travel per notch, Shift for fine steps); click the printed value to type one (Enter confirms, Esc cancels; `6.5` and `6,5` both work, whatever the system language). The stepped controls (Mode, Ratio, Dist, SC HPF) always show the step the DSP uses, even when the host sends a value between steps. A module with IN off dims its controls and labels (its Listen too). Bypass dims everything except its own button, the IN and OUT rows of LEVEL, the clip LEDs and the labels of the header, LEVEL and MODE. Read-only labels show what the mode does: detector, mode description, `MAX ±`, HPF and MUD CUT, the three Tone dB values, and Ratio and Dist in AUTO. With LATENCY LIVE, MODE shows **LEVEL DETECTOR · LIVE** in amber under the mode buttons (never dimmed) and the detector label reads LEVEL in every mode.
- **Recall marks:** a blue pen mark on a knob's scale shows where the knob was when the project was loaded (or when you pressed MARK NOW on the back). It appears once the knob moves 2 % of its travel or more away from it. **Alt + double-click** (or Ctrl / Cmd + double-click) returns the knob to its mark while the mark shows; otherwise it acts as a plain double-click. Knobs only (not the buttons, MODE or RATIO / DIST / SC HPF), the same marks as in the other Fairy Tapes plug-ins; NOTES LAYER Hide on the back hides them.
- **LEVEL:** input and output peaks, compressor gain reduction (GR), and clip LEDs held for 2 s (a click clears them).
- **SCOPE:** about 8.8 s of voice envelope, Rider gain and the band of detected breaths. The BREATH lamp and the breath band go dark with Breath IN off or with Bypass. The Rider gain line rests on 0 dB with RIDER IN off or with Bypass. The GR row empties under Bypass.
- **When the host stops processing** (plug-in deactivated or not processed), the meters fall to empty, the clip LEDs and the BREATH lamp go off and the SCOPE draws silence after about half a second, instead of freezing on the last values.
- **Wear, tapes and screws:** generated from a seed saved with the plug-in instance; knobs and buttons get their own wear and grain. Click a tape to write on it (at most 14 characters). Drag a screw to turn it. Texts and angles are saved with the project.
- **Back:** the **BACK →** link at the top right flips the panel. Tabs: **SETTINGS** (APPEARANCE, saved in your preferences for every project and every Fairy Tapes plug-in: Wear Off/Light/Heavy, NOTES LAYER Hide/Show (the recall marks), tape font, values font, RE-ROLL for a new instance seed (the seed is saved with the project) and RECALL MARKS Auto/Manual (Auto: the marks are set at every project load; Manual: only with MARK NOW; a project saved in Manual and opened while your choice is Auto starts from Auto: its saved marks are replaced by the values just loaded); BEHAVIOUR, saved with the project: LATENCY MIX/LIVE and **MARK NOW** (the marks at the current values, kept with the project); THIS PLUGIN, saved for Deep Throat only: SIZE of the editor window; NOTES), **MODES** (the values each mode sets, active column in yellow), **ROUTING** (the signal flow shown above), **CREDITS** (version, licence, third-party components). **← BACK** returns to the front.
- **Preferences:** the APPEARANCE choices, RECALL MARKS included, apply per user, in every project and every Fairy Tapes plug-in (in `Common.prefs`; see Technical notes for the file). BEHAVIOUR belongs to the instance and is saved with the project. THIS PLUGIN (SIZE) is kept in Deep Throat's own preferences file.

## Known limits

- **Thresholds are tuned on synthetic signals**, not on real voices, and least of all on growls and screams. They need retuning with reference recordings (spec §9).
- **Breath detection:**
  - the start of a breath is recognised with a delay of about 60 to 80 ms (minimum duration). In Puke the reduction starts about 30 ms after the breath starts. In Speak and Sing it starts about 25 ms before and can touch the tail of the previous phrase. With LATENCY LIVE there is no look-ahead to hide that delay: the reduction starts about 80 ms after the breath in every mode;
  - the first breath of a take is not detected (the detectors need phrase context);
  - sibilants against breaths: not tested on real voice;
  - in Puke a quiet passage after a scream is reduced like a breath for at most 1.5 s;
  - a breath 25 dB deep stays reduced to its end only up to about 0.7 to 0.8 s. Past that, the 2 s decay of the phrase tracker releases it before the cap;
  - after a mode change that switches detector, the new detector needs a few hundred ms of phrase before it detects again;
  - the reducer's 30 ms release leaves about 4 dB of reduction 25 ms after the breath ends, so on the start of the next phrase.
- **Corrective EQ:** a perfectly steady held tone can trigger the notch after 300 ms (maximum depth 6 dB × 2·EQ Amount).
- **Compressor:** it is not a model of a hardware circuit (there is no public source on the original VCA). Times and distortion are tuned by ear and with synthetic measurements. In Puke with Amount 50% the level below threshold is about 0.6 dB above unity. A soft safety limiter above 0 dBFS on the processed path keeps the output below 2 (+6 dBFS).
- **Low sample rates (22.05 kHz):** the de-esser detector edges and the Tone "air" shelf are limited to 0.45 × sample rate. The de-esser works in a narrower band and the air does not reach 12 kHz. Checked with smoke tests only.
- **Channel layouts:** stereo, and mono to mono. Other layouts are not supported.
- **Editor:**
  - no automatic comparison with the HTML preview: the render tool's PNGs are compared with `deep_throat_rack.html` by eye;
  - colours, on-screen dimming and the 3D flip of the back are not tested inside a host (the editor tests run without a window);
  - the SCOPE follows the input timeline: the Rider gain line is computed for the delayed audio and appears offset by about the latency (about 100 ms) from the drawn voice (cosmetic only);
  - the window resize from SIZE has been tested only against a simulated host: a host that refuses it keeps the old size until the editor is opened again;
  - "processing stopped" is recognised from the display values the host passes on: a host that skipped repeated identical values would show neutral meters during digital silence (cosmetic only);
  - the editor timer (30 ms) reads only the last of the values written every 16 ms: a short peak may not show;
  - the editor tests and the render tool run on Linux only. The editor build on Windows and macOS is not verified here (CI does it on merge to `master`).

## Install and build

### Install

Copy the `DeepThroat.vst3` bundle into your VST3 folder (for example `~/.vst3` on Linux, `~/Library/Audio/Plug-Ins/VST3` on macOS, `C:\Program Files\Common Files\VST3` on Windows) and rescan plug-ins in your host. The host shows it as Deep Throat.

### Build

Clone with submodules (`git submodule update --init --recursive`). On Linux, VSTGUI needs the system packages listed in `.github/workflows/build.yml`.

Build in a scratch folder outside the repository, and only the targets you need, with `-j2`. From the repository root:

```
cmake -S . -B /tmp/dt-build -DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON
cmake --build /tmp/dt-build --target deep_throat -j2
cmake --build /tmp/dt-build --target deep_throat_tests deep_throat_factory_test deep_throat_state_module_test deep_throat_ui_tests -j2
cmake --build /tmp/dt-build --target deep_throat_editor_tests -j2
cmake --build /tmp/dt-build --target deep_throat_render -j2
ctest --test-dir /tmp/dt-build -R deep_throat --output-on-failure
```

The bundle is `DeepThroat.vst3`, written to `dist/` at the repository root. Do not build every target at once. Build the targets that use VSTGUI (`deep_throat`, `deep_throat_editor_tests`, `deep_throat_render`) one at a time. `deep_throat_editor_tests` exists on Linux only. `deep_throat_factory_test` and `deep_throat_state_module_test` load the built bundle and are skipped when it is missing.

CI (on merge to `master`) builds every target and uploads the bundle as the artifacts `deep-throat-linux`, `deep-throat-windows` and `deep-throat-macos`. It does not run `ctest`.

## Technical notes

### Engine

- Per sample, all channels in the same step: input gain, then detection on the live mono (L+R)/2 (breath detector and the Rider's 200 ms RMS meter), then the audio delay D, Rider gain, breath reducer gain, corrective EQ, de-esser, compressor (parallel Mix inside), Tone, output gain (`src/engine.h`).
- The input gain is applied before the delay: it belongs to the input timeline, so a change or automation of Input reaches the output when the audio of that moment leaves the delay. Bypass plays the raw input, delayed.
- The breath probability that drives the reducer and the Rider freeze is the sliding maximum of every probability produced since the delayed sample entered the engine (a window of D + 1 values). This holds the reduction to the last sample of the breath, and the 30 ms release starts at the breath end.
- LATENCY is chosen by `Engine::prepare(sampleRate, LatencyMode)`. LIVE: D = 0 (the delay is a single write-then-read slot, the sliding maximum a window of one value) and the level detector whatever the mode. The processor keeps the setting from the state or from the controller's "Decor" message and applies it in `setupProcessing` / `setActive(true)`, never while processing; the controller calls `restartComponent(kLatencyChanged)` once whenever the setting it knows changes (an editor choice, a loaded state, the processor's decor message).
- Breath Listen outputs the delayed input (after Input gain) times (1 - reducer gain): the reducer gain only, no Rider gain. De-ess Listen outputs the de-esser's input minus its output. The stages after the listened one are not heard.
- Choice parameters map with `floor(n · count)` (limited to `count - 1`), like `toPlain` of the SDK's `StringListParameter`.
- One table per mode, `src/mode_table.h`, feeds the DSP blocks, the editor's read-only labels and the MODES tab.
- The compressor class is called `DistressorComp` (`src/dsp/distressor_comp.{h,cpp}`), an internal name only: the hardware name never appears in the editor. Its design follows the feed-forward, log-domain approach of Giannoulis, Massberg and Reiss, *Digital Dynamic Range Compressor Design: A Tutorial and Analysis* (JAES, 2012). Background notes are in `docs/COMPRESSOR_RESEARCH.md`.

### Display parameters

SCOPE and LEVEL are fed by the engine through hidden read-only parameters (IDs from 1000, written about every 16 ms of audio), plus a writable clear-clips trigger (ID 1100). They are outside the saved state and outside automation. Input peaks and input clip are taken after the Input gain (bypassed, on the input as it came); output peaks and output clip after the Output gain and Bypass. The host shows the same value strings as the panel (`src/value_format.h`).

### State

Version 4: version, the 25 normalized parameters, the decor (seed, four screw angles, tape texts), the behaviour block (uint32 LATENCY: 0 MIX, 1 LIVE; an unknown value loads as MIX), then the **recall marks** (mode Auto / Manual, whether marks exist, one value per parameter; shared code in `shared/ui/include/fairy_ui/recall_marks.h`, the same block as Pillow Talk's). The stored mode is written with your RECALL MARKS preference, so an older version reads it; at a load it is ignored and the preference decides. Version 1 (parameters only), version 2 (no behaviour block) and version 3 (no marks) still load, as MIX and, for version 1, with the default decor; without stored marks and in Auto, so the load itself sets the marks at the loaded values. A non-finite mark takes the parameter's loaded value, a mark flag other than 0 or 1 refuses the state. The "Decor" message between controller and processor carries the same decor, behaviour and marks blob (MARK NOW marks the project as changed; RECALL MARKS, a preference, does not). A corrupt state is refused as a whole. See `src/state.h`.

### Preferences files

Two small text files (lines `key=value`) in the `FairyTapes` folder of the preferences folder: `$XDG_CONFIG_HOME` (or `~/.config`) on Linux, `~/Library/Application Support` on macOS, `%APPDATA%` on Windows.

- `Common.prefs`, shared by every Fairy Tapes plug-in: `wear=Off|Light|Heavy`, `notes=Show|Hide`, `tapeFont=Zeyada|RockSalt|HomemadeApple`, `valuesFont=Tape|Standard`, `recallMarks=Auto|Manual` (and the model folders of the plug-ins that load models). A choice made in any plug-in applies to all of them, to every instance and to the ones opened later; an editor that is already open follows the file within about a second. Only the keys you changed are written, and keys the plug-in does not know (from a newer version) are kept.
- `DeepThroat.prefs`, this plug-in's own: `size=75|90|100|125`. Older versions also wrote the appearance keys here; they are copied into `Common.prefs` when that file has no value of its own for them, and are ignored from then on. This is checked again, for each key `Common.prefs` still lacks, whenever an editor is created or opened and at the first project load. They stay in this file only until Deep Throat next rewrites it (when you change SIZE), which writes only its own keys; a downgrade to a version older than the common preferences will not see the choices made since.

Written atomically; a failed write is ignored (the choice still applies to the open editor). A missing, empty, binary or oversized file (over 512 KB for `Common.prefs`, 64 KB for `DeepThroat.prefs`) or an invalid value gives the defaults, one setting at a time. Either file can be deleted safely: without `Common.prefs`, the next editor that opens copies back the appearance choices and the model folders still left in the plug-ins' own files (else the defaults are used); RECALL MARKS was never kept in those files and goes back to Auto.

### Offscreen render

`deep_throat_render` (Linux only) draws the editor to PNG without a host or a window, to compare it by eye with the HTML preview:

```
cmake --build /tmp/dt-build --target deep_throat_render -j2
/tmp/dt-build/src/deep-throat/deep_throat_render /tmp/dt-render back=all meters scope
```

It writes `front.png` and, with `back=all`, `back_settings.png`, `back_modes.png`, `back_routing.png` and `back_credits.png`. Other options (full list at the top of `tools/render_editor.cpp`): `bypass`, `mode=speak|sing|puke`, `module-off=<module>`, `wear=off|light|heavy`, `seed=<n>`, `text=<s>`, `font=…`, `values=standard|tape`, `screw1..4=<degrees>`, `latency=mix|live`, `size=75|90|100|125` (the front drawn at that zoom), `recall` (MARK NOW at the current values) then `moved` (four knobs turned away, so their recall marks show), `recall-mode=auto|manual`, `notes=hide|show`, `no-grain`, `cycles=<n>`. Without `wear=`, `font=`, `values=`, `notes=` and `recall-mode=` the defaults are drawn: the tool points `Common.prefs` at a missing path inside the output folder, so it never reads, migrates or writes your common preferences; the five options go through one call that sets the front and the SETTINGS rows alike. Without `size=` your `DeepThroat.prefs` decides the size; the options never write it.

### Tests

- `tests/test_deep_throat.cpp`: engine and DSP with synthetic signals (`RUN_TEST`/`ASSERT_TRUE` harness).
- `tests/test_factory.cpp`: loads the bundle (skipped if missing): lifecycle, flags of the hidden parameters, `createView`.
- `tests/test_state_module.cpp`: state v4 and the decor messages on the real module, LATENCY applied by the processor and the controller's latency restart, the recall marks of a project load, whose mode comes from a scratch `Common.prefs` (skipped if missing).
- `tests/test_ui.cpp`: the pure parts of the editor: layout, dynamic labels, value formats, the plug-in's preferences file (size only), the back's rows and which store each one changes, decor, scope history, back tabs.
- `tests/test_editor.cpp`: editor behaviour without a window, with a real `Controller` (and a real `Processor` for the load rule) as host: controls, timer, meters, scope, tapes, screws, flip, and the common preferences (the back writes only its own key to `Common.prefs`, an open editor follows the file, a stale editor never overwrites another plug-in's choice, an unusable folder) and the RECALL MARKS mode at a project load. Linux only.
- `deep_throat_render_smoke`: the render tool writes a 1000 × 614 PNG.

They cover:

- parameters: count, ranges, choice steps (consistent with the SDK's `StringListParameter`), defaults, state save and restore (v4 with LATENCY and the recall marks; v1 and v2 load as MIX, v1 to v3 without marks), refusal of wrong versions and NaN;
- every block: Rider, FFT, breath detectors (spectral and level, sensitivity, silence, growl and loud inhale in Puke), reducer, EQ (high-pass, mud, dynamic notch and its persistence), de-esser (Freq, Listen, stereo link, Puke), compressor (ratios, times, high-pass, distortion, makeup, Mix, extreme inputs), Tone, presets;
- the mode table and the display values (peaks, clip, GR, Rider, breath, 16 ms limiter, no allocation);
- engine: finite values and exact silence, blocks of 0 and 1 samples, mono, latency and Bypass (MIX and LIVE), the level detector in every mode with LIVE, breath reduced end to end, breath edges covered by the look-ahead, mode changes, sample rates from 44.1 to 192 kHz, all IN off = passthrough, toggle clicks, Listen, chain order against a reference, no allocation in `process`.

## Third-party code and licences

Deep Throat is free software under the GNU General Public License v3.0 ([LICENSE](../../LICENSE)). The DSP (Rider, breath detectors and reducer, EQ, de-esser, compressor, Tone) is written for this plug-in: no third-party DSP code is ported into it.

| Component | Author | Licence | Used for |
|---|---|---|---|
| VST 3 SDK | Steinberg Media Technologies | MIT | Plug-in format, processor and controller base classes |
| VSTGUI | Steinberg Media Technologies | BSD-3-Clause | Editor |
| `fairy_ui` (`shared/ui`) | Fairy Tapes | GPL-3.0 | Shared editor code: knobs, meters, tapes, screws, wear, back panel |
| Zeyada | Kimberly Geswein | SIL OFL 1.1 | Tape handwriting font (outlines in a separate data file in `Contents/Resources`) |
| Rock Salt | Font Diner (Sideshow) | Apache-2.0 | Tape handwriting font (outlines in a separate data file in `Contents/Resources`) |
| Homemade Apple | Font Diner | Apache-2.0 | Tape handwriting font (outlines in a separate data file in `Contents/Resources`) |

Font sources and licence texts: [`shared/ui/assets/fonts/README.md`](../../shared/ui/assets/fonts/README.md). The whole suite: [THIRD_PARTY.md](../../THIRD_PARTY.md).

VST is a trademark of Steinberg Media Technologies GmbH. Distressor is a trademark of Empirical Labs; it is named only to describe what inspired the compressor.

## Documents

- Design spec: [`docs/superpowers/specs/2026-10-10-deep-throat-design.md`](../../docs/superpowers/specs/2026-10-10-deep-throat-design.md)
- Implementation plan: [`docs/superpowers/plans/2026-10-10-deep-throat.md`](../../docs/superpowers/plans/2026-10-10-deep-throat.md)
- Editor spec: [`docs/superpowers/specs/2026-10-24-deep-throat-gui-design.md`](../../docs/superpowers/specs/2026-10-24-deep-throat-gui-design.md) (open points in §11)
- Editor plan: [`docs/superpowers/plans/2026-10-24-deep-throat-gui.md`](../../docs/superpowers/plans/2026-10-24-deep-throat-gui.md)
- Compressor research note: [`docs/COMPRESSOR_RESEARCH.md`](docs/COMPRESSOR_RESEARCH.md)
- HTML preview of the panel: [`docs/mockups/deep_throat_rack.html`](docs/mockups/deep_throat_rack.html)
- Suite design system: [`docs/DESIGN_SYSTEM.md`](../../docs/DESIGN_SYSTEM.md)
