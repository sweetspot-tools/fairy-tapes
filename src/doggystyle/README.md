# Fairy Tapes · Doggystyle *(working title)*

Aggressive parallel compression for drum groups and for bass and guitar groups in rock, metal and grindcore. Two
branches with opposite characters run side by side and are blended with the dry signal: dense and loud, without losing
the hits. No latency.

- **Slap:** fast, brutal FET-style compression, up to "All" (20:1). It flattens the group and pushes the transients out.
- **Thump:** heavy VCA-style compression with a slow attack. It lets the kick and snare hit through, then adds body and
  density with tube saturation.
- An optional NAM stage at the end for more dirt, with the model chosen on the panel. **Disabled for now:** the stage
  stays bypassed and cannot be switched on (see "Technical notes").

**Status:** DSP, editor and automated tests are done. The NAM stage is disabled for now: always bypassed, its IN button
and model strip ignore clicks. Still to check: the editor and the plug-in in a real host, the
sound by ear, and the Windows, macOS and CUDA builds (the first two run in the CI on the next merge to `master`).

**Common preferences:** two instances, or Doggystyle next to another Fairy Tapes plug-in, with both editors open and a WEAR, TAPE FONT or RECALL MARKS choice following from one to the other; the model folders shared with The Stripper; and a project saved in Manual reopened with Auto. Tried so far only in the unit tests and with the real module against a scratch preferences folder, not in a real host.

![Doggystyle panel](docs/images/panel.png)

*The panel, drawn by the editor itself (`doggystyle_render`, see "Render tool"), with sample meter values, a model name
and two tapes. The NAM box is dimmed: NAM is disabled for now.*

## When to use it

- **Drum group.** Start with Blend at 50 %, raise the two Amounts, then pick the balance: towards Slap for snap and
  aggression, towards Thump for weight. Use Mix to keep some of the untouched hits.
- **Bass and guitars together.** Raise **Detector HP** so the low end does not pump the group.
- **Grit.** Load a NAM model on the panel and switch the NAM stage on (the IN button of the NAM box) after the mix. Not
  available for now: NAM is disabled.

## Signal flow

![Doggystyle signal flow](docs/images/routing.png)

1. **Input.** Stereo input, **Input** gain (−12 to +12 dB). The IN meter and the IN clip LED read the signal here.
   Non-finite samples (NaN, infinity) become silence.
2. **Slap and Thump.** Two compressors in parallel, each with its own gain-reduction row on the panel. **Detector HP**
   filters only what both of them listen to (a control signal, the dashed line), never the audio.
3. **Blend.** Balance between the two branches (SLAP to THUMP). The gains add up to one, so the middle plays at the level of the ends.
4. **Mix.** Dry/compressed balance: the dry signal is taken after Input.
5. **NAM.** An optional Neural Amp Modeler stage. With the IN button off, with no model or after a load error it passes
   the signal through unchanged. Disabled for now: the stage is always skipped.
6. **Output.** **Output** gain (−12 to +12 dB). The OUT meter and the OUT clip LED read the final signal.
7. **Bypass.** A switch at the very end: the output is the input, bit for bit.

## Controls

15 host parameters, listed with ranges and defaults in [docs/CONTROLS.md](docs/CONTROLS.md); you can automate them and
see them in the host's generic parameter list too. On the panel the NAM Bypass parameter is the **IN** button of the NAM
box, inverted: IN lit = the NAM stage is on. It starts off, so the NAM box starts dimmed. While NAM is disabled the button
stays off and dimmed and ignores clicks, whatever the parameter says (an automation or a project saved with NAM on
changes nothing).

## Editor

The editor is a rack panel of 1000 x 470 logical pixels, drawn entirely by code. The window is that size times **SIZE**
(75, 90, 100 or 125 %, default 100 %, chosen on the back) and, on Windows and Linux, times the scale factor the host gives.
You cannot drag it to another size. Changing SIZE asks the host for the new window at once; if the host refuses, the
window stays as it is and the choice, which is saved, applies the next time the editor is opened.

The front panel has five boxes in two rows:

- **INPUT:** the **Input** and **Detector HP** knobs.
- **LEVEL:** LED meters for IN L/R and OUT L/R (−60 to +6 dB) and two clip LEDs, **IN** and **OUT**, which light when a
  sample reaches 0 dBFS and stay on until you click one (both are cleared; a new clip lights them again).
- **OUTPUT:** the **Output** and **Mix** knobs and the **Bypass** button (red LED).
- **SLAP:** **Amount**, **Ratio** (five lit faces: 4, 8, 12, 20, All), **Attack** and **Release**, and a row of 16 LEDs
  that shows the gain reduction of the branch (amber, the last quarter red, 0 to 24 dB).
- **BLEND:** one large knob, from SLAP to THUMP.
- **THUMP:** **Amount**, **Attack** and **Release**, with its gain-reduction row.
- **NAM:** a strip of paper tape with the model name, the **Drive** knob and the **IN** button (red LED).

Knobs are black aluminium. Drag a knob up or down to turn it, hold **Shift** for fine steps, **double-click** to go back
to the default. The **mouse wheel** turns a knob too (2 % of its travel per notch, Shift for fine steps) and steps the
Ratio one face per notch. Click the value printed under a knob to type a number. Every gesture reaches the host as an
edit, so automation and undo work.

**NAM model.** Disabled for now: the tape strip shows `No model` and opens nothing, and **FOLDERS...** on the back is
disabled; the folder list stays in your preferences. When NAM is available: click the tape strip: the model browser opens over the panel with your model folders, lets you pick a
`.nam` file and LOAD it. The strip shows the name, `Loading...` while the model loads, `No model`, or the error message
(for example a file that is not a model); with an error or no model the NAM stage passes the signal through. If a path
is too long to send, the strip says so and the model already loaded stays active. The folders are kept in your
preferences (`Common.prefs`), for every instance, project and Fairy Tapes plug-in that loads models; the model itself is
saved with the project. **FOLDERS...** on the back manages the folders.

**Recall marks:** a blue pen mark on a knob's scale shows where the knob was when the project was loaded (or when you
pressed MARK NOW on the back). It appears once the knob moves 2 % of its travel or more away from it. **Alt + double-click**
(or Ctrl / Cmd + double-click) returns the knob to its mark while the mark shows; otherwise it acts as a plain
double-click. Knobs only, the same marks as in the other Fairy Tapes plug-ins; NOTES LAYER Hide on the back hides them.
Whether the marks are set at every project load (RECALL MARKS Auto) or only by MARK NOW (Manual) is your choice, the same
for every project and every Fairy Tapes plug-in; the marks themselves are saved with the project.

With the NAM IN button off the NAM box is dimmed (its IN button stays lit as usual). **Bypass** dims everything except
itself, the IN and OUT meters and the clip LEDs, and blanks the gain-reduction rows. Dimmed controls still respond (on
purpose). When the host stops processing, the meters go back to neutral after about half a second.

**Wear, tape and screws:**

- **Wear** (Off / Light / Heavy): scratches, stains and dirt are generated from a seed stored with each instance.
  Changing Wear changes how much you see, not the pattern.
- **Paper tape:** none with Wear Off, some with Light and Heavy, in six places that do not cover the controls. Click a tape
  to write on it (up to 14 printable ASCII characters; Enter or a click elsewhere confirms, Esc cancels). The text is drawn
  in one of three handwriting fonts, from vector outlines shipped with the plug-in, so there is nothing to install. A tape
  you never wrote on stays blank. The texts are saved with the project.
- **Screws** in the four corners (slot or cross head). Drag a screw to turn it. The angle is saved with the project. The
  screws are there with Wear Off too, and on the back panel with the same rotation.

**Back panel.** Click **BACK →** at the top right to turn the panel; **← BACK** turns it to the front.

- **SETTINGS, Appearance** (saved in your preferences, for every project): WEAR Off / Light / Heavy, NOTES LAYER Hide /
  Show (the recall marks), TAPE FONT Zeyada / Rock Salt / Homemade Apple, VALUES FONT Standard / Tape font (the values
  under the knobs, plain or handwritten), RECALL MARKS Auto / Manual (Auto: the marks are set at every project load;
  Manual: only with MARK NOW, and the marks saved with the project are kept) and **NAM MODELS: FOLDERS...** (the model
  folders; disabled for now, with NAM) are shared by every Fairy Tapes plug-in: a choice made in one applies to all of them, to every instance and to
  the ones opened later, and an editor that is already open follows within about a second.
- **SETTINGS, Behaviour** (saved in the project): **MARK NOW** (the marks at the current values).
- **SETTINGS, This plugin** (saved for Doggystyle only): SIZE 75 / 90 / 100 / 125 % (the editor window); the other
  plug-ins keep their own size.
- **ROUTING:** the signal flow diagram above, with its legend.
- **CREDITS:** version, licence, third-party components with author and licence, legal notices.

### Where preferences live

Two small text files (lines `key=value`) in the `FairyTapes` folder of the preferences folder:

- `Common.prefs`, shared by every Fairy Tapes plug-in: `wear=Off|Light|Heavy`, `notes=Show|Hide` (NOTES LAYER),
  `tapeFont=Zeyada|RockSalt|HomemadeApple`, `valuesFont=Tape|Standard`, `recallMarks=Auto|Manual`, and the NAM model
  folders: `modelFolders=set` (the list was touched, even when it is empty) and one `modelFolder=<path>` line per folder
  (the same list for every plug-in that loads models). A choice made in any plug-in applies to all of them, to every
  instance and to the ones opened later; an editor that is already open follows the file within about a second. Only the
  key you changed is written, and keys Doggystyle does not know (from a newer version) are kept.
- `Doggystyle.prefs`, Doggystyle's own: `size=75|90|100|125` (default 100). SIZE is a setting of this plug-in only: the
  other plug-ins keep their own. Older versions also wrote the appearance keys and the model folders here; they are
  copied into `Common.prefs` when that file has no value of its own for them, and are ignored from then on. This is
  checked again, for each key `Common.prefs` still lacks, whenever an editor is created or opened and at the first
  project load. They stay in this file only until Doggystyle next rewrites it (when you change SIZE), which writes only
  its own keys; a downgrade to a version older than the common preferences will not see the choices made since.

| System | Folder |
|---|---|
| Linux | `$XDG_CONFIG_HOME/FairyTapes/` (when that variable is an absolute path), otherwise `~/.config/FairyTapes/` |
| macOS | `~/Library/Application Support/FairyTapes/` |
| Windows | `%APPDATA%\FairyTapes\` |

A missing, unreadable, binary or oversized file, or an invalid value, falls back to the defaults, one setting at a time.
Writes are atomic; a failed write is never fatal (the choice still applies to the open editor). You can delete either
file safely: without `Common.prefs`, the next editor that opens copies back the choices (appearance, model folders)
still left in the plug-ins' own files (else the defaults are used); RECALL MARKS was never kept in those files and goes
back to Auto.

## Install and build

Pre-built bundles are not published yet. To install a bundle you built, copy `Doggystyle.vst3` into your host's VST3
folder (the root [README](../../README.md#download) lists the folders).

Clone the repository with its submodules (see the root [README](../../README.md#getting-the-sources)): the suite is
configured as a whole, so the system packages listed there are needed too (VSTGUI needs the Linux packages listed in
[Hotline's README](../hotline/README.md#install-and-build)). Build in a scratch folder outside the repository, and only
the targets you need:

```bash
cmake -S . -B /tmp/doggystyle-build -DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON
cmake --build /tmp/doggystyle-build -j2 --target doggystyle doggystyle_tests doggystyle_controller_tests \
  doggystyle_layout_tests doggystyle_decor_tests doggystyle_back_tests doggystyle_ui_tests doggystyle_editor_tests \
  doggystyle_module_test doggystyle_factory_test doggystyle_state_module_test
ctest --test-dir /tmp/doggystyle-build -R doggystyle --output-on-failure
```

Output: `dist/Doggystyle.vst3` in the repository root, whatever the build folder, with the tape font files and the grain
tile in `Contents/Resources`. The module, factory and state module tests load that bundle's binary (Linux and macOS) and
are skipped if it is missing. The editor embeds only in X11 windows on Linux: native Wayland windows are refused.

## Technical notes

- One stereo input and one stereo output. No latency, NAM stage included: inference runs inside the block.
- **NAM is disabled for now** (decided 2026-12-19): `kNamEnabled` in `src/params.h` is `false`. The NAM code is still
  built, and the NAM Bypass parameter (default on) and the saved state are unchanged, so a project saved with NAM on keeps
  that value and its model path. But the chain never runs the stage, the processor loads no model (no worker thread), the
  IN button and the model strip ignore clicks and FOLDERS... is disabled. Turning NAM back on is that one constant, with
  the tests gated on it.
- The two branches are stereo linked in their detectors. Both always run, whatever the Blend.
- After 200 ms of digital silence the colour stages are reset and the output is exactly zero.
- Input, Output, Mix, Blend and Bypass glide over 10 ms; the other controls apply at the next block.
- Non-finite input samples (NaN, infinity) are treated as silence.
- A NAM model is loaded when the host activates the plug-in (or when you pick one on the panel), on a worker thread, and
  rebuilt if the sample rate changes. NAM stage: `shared/nam_drive`, the same as The Stripper (CUDA with CPU fallback).
- `doggystyle.json` next to the binary (see [docs/CONTROLS.md](docs/CONTROLS.md)) still works as a fallback: when a
  project has no model path the plug-in takes the one of that file.

### Saved state (v2)

The project stores `kStateVersion = 2`: the 15 normalized parameter values, the NAM model path (length and UTF-8 bytes),
then the instance **decor** (the wear seed, the angles of the four screws, the tape texts) and the **recall marks**
(mode Auto / Manual, whether marks exist, one value per parameter; the stored mode is written with your RECALL MARKS
preference, so an older version reads it, and at a load it is ignored: the preference decides; shared code in
`shared/ui/include/fairy_ui/recall_marks.h`). v1 (parameters and model path only) still loads, with the defaults for what
it lacks; a missing or 0 seed generates a new one, saved with the next `getState`. An unknown version, short data or a
non-finite parameter is replaced by its default (the state still loads). Parameters are clamped to [0, 1], angles wrap to [0, 360), tape texts keep
printable ASCII only (at most 14 characters, 6 texts); a non-finite mark takes the parameter's loaded value, a mark flag
other than 0 or 1 refuses the state. Editing the decor (screws, texts, MARK NOW) marks the project as
changed; RECALL MARKS is a preference and does not. The model folders are not in the state (they are per user). A project
saved in Manual and opened while your choice is Auto starts from Auto: its saved marks are replaced by the values just
loaded.

### Hidden display parameters

The meters read read-only hidden parameters (`kIsReadOnly | kIsHidden`), from ID 1000, outside the persistent table and
not saved, written at most every 16 ms of audio time without allocations. If the host does not forward them to the
controller, the meters stay still but the plug-in works normally.

| ID | Symbol | Normalized value |
|---|---|---|
| 1000 / 1001 | `kMeterInL` / `kMeterInR` | input peak L / R, linear over −60 to +6 dB |
| 1002 / 1003 | `kMeterOutL` / `kMeterOutR` | output peak L / R (after Bypass), linear over −60 to +6 dB |
| 1004 / 1005 | `kReductionSlap` / `kReductionThump` | gain reduction of each branch, before Blend, 0 to 24 dB |
| 1006 / 1007 | `kClipIn` / `kClipOut` | 1 once a sample reached 1.0 or more, and held in every write until cleared by clicking a clip LED (`kClearClips`) |
| 1008 | `kClearClips` | the only writable one: the editor writes 1 when a clip LED is clicked; the processor clears the clips and answers 0 |

### Graphics

There is no background image: panel, boxes, printing, controls, wear, tapes and screws are drawn by code with the shared
kit in `shared/ui`. The only asset is the grain tile `shared/ui/assets/panel_grain.png`, copied into the bundle
(`Contents/Resources`) after the build; without it the panel is plain `#161617`.

The tape font outlines are not compiled into the plug-in: they are three data files shared by the suite,
`shared/ui/assets/fonts/tape_*.glyphs` (one per font, each under its own licence), copied after the build into
`Contents/Resources` together with the three font licence texts, and read by the editor when it opens. If a file is
missing, that font's text is written with the plain system font. Sources and licences:
[shared/ui/assets/fonts/README.md](../../shared/ui/assets/fonts/README.md).

### Render tool

`doggystyle_render` draws the editor offscreen into a PNG, without a host. It is not built by default:
`cmake --build <build> --target doggystyle_render`. Options: `bypass`, `namoff`, `meters`, `clips`,
`wear=off|light|heavy`, `seed=<n>`, `tape<slot>=<text>`, `back=settings|routing|credits`, `flip=<0..1>`,
`size=75|90|100|125`, `recall` then `moved` (four knobs turned away, so their recall marks show), `notes=hide|show`,
`recall-mode=auto|manual`, `model=<name>`; the full list is at the top of `tools/render_editor.cpp`. `wear=`, `notes=` and
`recall-mode=` are in-memory overrides of the common preferences (the front and the SETTINGS tab both show them); the tool
never reads or writes the real preference files (it runs with the defaults: Light wear, Zeyada, notes shown, Auto). The images
`docs/images/panel.png` and `routing.png` of this README come from this tool (`doggystyle_render panel.png meters
model="Crunch amp" seed=7 tape0=DOGGY tape4=slap` and `doggystyle_render routing.png back=routing seed=7`), not from
`docs/mockups/render_previews.js`, which needs a browser driver and a local server. The HTML preview
(`docs/mockups/doggystyle_rack.html`) is the reference of the look.

### Release

A release is one zip per platform, `Doggystyle-<version>-<windows|macos|linux>.zip`, made by `tools/release/release.py
pack`: the bundle (with the tape fonts and their licences in `Contents/Resources`), `LICENSE`, `THIRD_PARTY.md` and
`LICENSES/`. The packer refuses a bundle without the fonts. The tag is `doggystyle-v<version>`.

### Manual check list

- [ ] Look compared with the preview (front panel) and with `doggystyle_render` (back panel).
- [ ] Open and close the editor many times (no crash, no hang).
- [ ] Move every control: automation records it and undo reverts it.
- [ ] Meters, gain-reduction rows and clip LEDs with a real signal; a click on a clip LED clears them.
- [ ] Pick a NAM model on the panel; reopen the project (the model comes back); a bad file shows the error and the signal
      still passes. (Once NAM is available again; for now: the IN button, the strip and FOLDERS... do nothing, and a
      project saved with NAM on plays without it.)
- [ ] Wear Off / Light / Heavy; write on a tape; turn the screws; flip to the back; settings that persist.
- [ ] SIZE on the back (75 / 90 / 100 / 125 %) and HiDPI (Windows or Linux at 150 to 200 %): the window resizes and stays
      sharp. Tried so far only against a simulated host (`tests/test_editor.cpp`), including one that refuses the resize.
- [ ] Recall marks (blue marks after a project load; MARK NOW).
- [ ] Linux: X11 embedding only; with native Wayland the editor is refused.

## Third-party code and licences

Doggystyle is free software under the GNU General Public License v3.0 ([LICENSE](../../LICENSE)).

| Component | Author | Licence | Used for |
|---|---|---|---|
| VST 3 SDK | Steinberg Media Technologies | MIT | plug-in format, processor and controller |
| VSTGUI | Steinberg Media Technologies | BSD-3-Clause | the editor |
| `fairy_ui` (`shared/ui`) | Fairy Tapes | GPL-3.0 | shared rack controls, meters, wear, tapes, screws, back panel, routing diagram, model browser |
| Zeyada (tape font) | Kimberly Geswein | SIL Open Font License 1.1 | handwriting on the tapes; outlines in a separate data file in `Contents/Resources` |
| Rock Salt (tape font) | Font Diner (Sideshow) | Apache-2.0 | handwriting on the tapes; outlines in a separate data file in `Contents/Resources` |
| Homemade Apple (tape font) | Font Diner | Apache-2.0 | handwriting on the tapes; outlines in a separate data file in `Contents/Resources` |
| Multi-Comp hardware emulation (`shared/hardware_emulation`) | Dusk Audio | GPL-3.0 | transformer stages of Slap, tube stage of Thump |
| NeuralAmpModelerCore, with AudioDSPTools | Steven Atkinson | MIT | NAM stage |
| Eigen | Eigen contributors | MPL-2.0 | NAM core dependency |
| nlohmann/json | Niels Lohmann | MIT | `.nam` files and `doggystyle.json` |

The detector high-pass follows the published RBJ Audio EQ Cookbook formulas (own implementation). Font sources and
licence texts: [shared/ui/assets/fonts/README.md](../../shared/ui/assets/fonts/README.md). The whole suite:
[THIRD_PARTY.md](../../THIRD_PARTY.md).

## Documents

- Controls: [docs/CONTROLS.md](docs/CONTROLS.md)
- Design: [2026-10-09-doggystyle-design.md](../../docs/superpowers/specs/2026-10-09-doggystyle-design.md) (in Italian)
- Plan: [2026-10-09-doggystyle.md](../../docs/superpowers/plans/2026-10-09-doggystyle.md) (in Italian)
- Editor design: [2026-12-12-doggystyle-gui-design.md](../../docs/superpowers/specs/2026-12-12-doggystyle-gui-design.md) and
  plan: [2026-12-12-doggystyle-gui.md](../../docs/superpowers/plans/2026-12-12-doggystyle-gui.md) (in Italian)
- HTML preview: [docs/mockups/doggystyle_rack.html](docs/mockups/doggystyle_rack.html)
- Common design rules: [docs/DESIGN_SYSTEM.md](../../docs/DESIGN_SYSTEM.md)
- First concept notes: [docs/CONCEPT.md](docs/CONCEPT.md). The design above replaces them where they differ.
