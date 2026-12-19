# Fairy Tapes · Hotline

Hotline makes a sound come out of a device: a megaphone, a telephone, a walkie-talkie, an AM radio, a station PA or a
cheap speaker. It is made for vocals, and works on instruments or the whole mix for an effected intro. One **Morph** knob
goes from the clean signal to the full device, so a "radio intro that opens up" is a single automation curve. Zero
latency.

**Status:** DSP, editor and automated tests are done. Still to check: the editor in a real host, the six devices by ear,
and the Windows and macOS builds (they run in the CI on the next merge to `master`).

![Hotline panel](docs/images/panel.png)

*The panel, from the HTML preview the editor reproduces.*

## When to use it

- **Phone or radio voice.** A line of dialogue, an ad-lib or a backing vocal that sounds like it comes through a
  telephone or a walkie-talkie.
- **Intro that opens up.** Automate Morph from 100 % to 0 % and the track goes from AM radio (or megaphone) to the full,
  clean sound without a click.
- **Megaphone or PA shout.** A hook or a chant that sounds like it comes from a horn or a station announcement, with a
  short room around it.
- **Lo-fi layer.** A cheap speaker or a telephone on a parallel copy of a guitar or a drum loop, with Mix to blend it.
- **Narrow, mono effect.** Turn **Mono** on to sum the track before the device, as real phones and radios do.

## Signal flow

![Hotline signal flow](docs/images/routing.png)

1. **Input.** Stereo input. The IN meter and the IN clip LED read it here. Non-finite samples (NaN, infinity) become
   silence.
2. **Mono.** When **Mono** is on, left and right are summed before the device, and both outputs carry the same signal.
3. **Dry tap.** The dry signal for **Mix** is taken here, after Mono and before the device.
4. **Band.** High-pass and low-pass filters (4th order each) set the bandwidth of the device. **Tone** moves them.
5. **Drive.** An asymmetric tanh waveshaper, followed by a DC blocker. The DRV clip LED watches its output.
6. **Cone.** A resonant peak of the speaker cone, plus a second "horn" peak above it (megaphone only).
7. **Crush.** Lower sample rate and bit depth, like a digital phone or radio codec.
8. **Compander.** A compressor, followed on the walkie-talkie by a squelch gate that closes when the signal is weak.
9. **Noise.** Line hiss and sparse crackle are added here.
10. **Room.** A short reverb (about 0.5 s), with a decorrelated tail on the right channel.
11. **Mix.** Dry/wet balance between the dry tap (step 3) and the device.
12. **Output gain.** **Gain** (−20 to +20 dB), then a safety ceiling at +24 dBFS.
13. **Bypass.** Fades in 5 ms to the input, then copies it bit for bit. The OUT meter and the OUT clip LED read the final
    output.

**Device** loads one row of the device table into blocks 4 to 10. **Morph** blends every block from neutral (0 %, the
signal passes untouched) to that row (100 %). The order of the blocks never changes.

## Devices

Each device is one row of a table (`src/devices.cpp`). The DEVICES tab on the back of the panel prints the same values.

| Device | Band | Drive | Cone | Codec | Compander | Noise | Room |
|---|---|---|---|---|---|---|---|
| Megaphone | 400 Hz to 4.5 kHz | 50 % | 1.8 kHz +6 dB, horn +4 dB | none | 3:1 | −60 dB | 5 % |
| Telephone | 300 Hz to 3.4 kHz | 25 % | 1.2 kHz +3 dB | 8 kHz, 10 bit | 2:1 | −54 dB | none |
| Walkie-talkie | 400 Hz to 2.8 kHz | 70 % | 1.5 kHz +4 dB | 11.025 kHz, 8 bit | 6:1, squelch −50 dB | −40 dB | none |
| AM radio | 150 Hz to 5 kHz | 30 % | 900 Hz +2 dB | none | 2:1 | −48 dB | none |
| Station PA | 250 Hz to 6 kHz | 20 % | 2.5 kHz +4 dB | none | 2:1 | −66 dB | 60 % |
| Cheap speaker | 180 Hz to 7 kHz | 40 % | 1.1 kHz +5 dB | none | none | −70 dB | none |

These are starting values, still to be refined by ear.

## Controls

All 11 controls are host parameters: you can automate them and see them in the host's generic parameter list. Default
values are in brackets.

| Control | Range / values | What it does |
|---|---|---|
| Device | Megaphone, Telephone, Walkie-talkie, AM radio, Station PA, Cheap speaker (Megaphone) | Picks the device. On the panel: six buttons (MEGA, PHONE, WALKIE, AM RADIO, PA, CHEAP). A change glides over a few tens of milliseconds, without clicks. |
| Morph | 0 to 100 % (100 %) | 0 % = clean signal, exactly the input. 100 % = the full device. Safe to automate. |
| Drive | 0 to 100 % (50 %) | Scales the device's own drive: 50 % = as the device, 0 % = off, 100 % = twice. The panel scale reads 0 to 10. |
| Tone | −5.0 to +5.0 (0.0) | Dark to bright: at +5.0 the low-pass moves up one octave and the high-pass down half an octave; at −5.0 the opposite. The shift scales with Morph. |
| Noise | 0 to 100 % (50 %) | Scales the device's noise level: 50 % = as the device, 0 % = no noise. Never louder than −20 dB. The panel scale reads 0 to 10. |
| Room | 0 to 100 % (50 %) | Scales the device's room: 50 % = as the device, 0 % = dry. Devices without a room stay dry. The panel scale reads 0 to 10. |
| Mix | 0 to 100 % (100 %) | Dry/wet balance of the whole device. |
| Character In | Off / On (On) | The IN button of the CHARACTER box. Off: Drive, Tone, Noise, Room and Mix are ignored; the device keeps its band, cone, codec and compander, with no drive, no noise, no room and Mix at 100 %. |
| Gain | −20 to +20 dB (0 dB) | Output level, after Mix. |
| Mono | Off / On (Off) | Sums left and right before the device; both outputs are the same. |
| Bypass | Off / On (Off) | Global bypass (the host's bypass parameter). After a 5 ms fade the output is a bit-exact copy of the input. |

## Editor

The editor is a rack panel of 1000 x 470 logical pixels, drawn entirely by code. The window is that size times **SIZE**
(75, 90, 100 or 125 %, default 100 %, chosen on the back) and, on Windows and Linux, times the scale factor the host gives
(2000 x 940 at 200 %, 1800 x 846 at 200 % with SIZE 90 %); on macOS the system handles Retina. You cannot drag it to
another size. Changing SIZE on the back asks the host for the new window at once; if the host refuses, the window stays
as it is and the choice, which is saved, applies the next time the editor is opened.

The front panel has five boxes:

- **DEVICE:** six buttons with the device name on the face; the selected one lights amber.
- **LEVEL:** LED meters for IN L/R and OUT L/R, scale −60 to +6 dB, with a peak-hold marker. Three clip LEDs: **IN** and
  **OUT** light when a sample reaches 0 dBFS; **DRV** lights only when the drive stage is fully engaged (effective drive
  10 % or more) and its output reaches 0.9. They stay on for 2 seconds; click one to clear all three.
- **OUTPUT:** the **Gain** knob, the **Bypass** button (red LED) and the **Mono** button (yellow LED).
- **MORPH:** one large knob, from CLEAN to FULL.
- **CHARACTER:** Drive, Tone, Noise, Room and Mix, and the **IN** button (red LED) of the box.

Knobs are black aluminium. Drag a knob up or down to turn it, hold **Shift** for fine steps, **double-click** to go back
to the default. The **mouse wheel** turns a knob too (2 % of its travel per notch, Shift for fine steps). Every gesture
reaches the host as an edit, so automation and undo work.

**Recall marks:** a blue pen mark on a knob's scale shows where the knob was when the project was loaded (or when you
pressed MARK NOW on the back). It appears once the knob moves 2 % of its travel or more away from it. **Alt + double-click**
(or Ctrl / Cmd + double-click) returns the knob to its mark while the mark shows; otherwise it acts as a plain
double-click. Knobs only (not the buttons or the DEVICE selector), the same marks as in the other Fairy Tapes plug-ins;
NOTES LAYER Hide on the back hides them.

With IN off the five CHARACTER controls are dimmed. **Bypass** dims everything except itself; the IN/OUT meters and their clip LEDs stay lit, the DRV
LED dims. Dimmed controls still respond (on purpose).

**Wear, tape and screws:**

- **Wear** (Off / Light / Heavy): scratches, stains and dirt are generated from a seed stored with each instance.
  Changing Wear changes how much you see, not the pattern.
- **Paper tape:** none with Wear Off, 1 or 2 with Light, 2 or 3 with Heavy, in six places that do not cover the
  controls. Click a tape to write on it (up to 14 printable ASCII characters; Enter or a click elsewhere confirms, Esc
  cancels). The text is drawn in one of three handwriting fonts, drawn from vector outlines shipped with the plug-in, so
  there is nothing to install. A tape you never wrote on stays blank. The texts are saved with the project.
- **Screws** in the four corners (slot or cross head; now and then one is missing). Drag a screw to turn it. The angle
  is saved with the project. The screws are there with Wear Off too, and on the back panel with the same rotation.

**Back panel.** Click **BACK →** at the top right to turn the panel; **← BACK** turns it to the front.

- **SETTINGS, Appearance** (saved in your preferences, for every project and every Fairy Tapes plug-in, except SIZE): WEAR
  Off / Light / Heavy, NOTES LAYER Hide / Show (the recall marks), TAPE FONT Zeyada / Rock Salt / Homemade Apple, VALUES
  FONT Standard / Tape font (the values under the knobs, handwritten or plain) and SIZE 75 / 90 / 100 / 125 % (the editor
  window, for Hotline only: the other plug-ins keep their own size).
- **SETTINGS, Behaviour:** RECALL MARKS Auto / Manual (Auto: the marks are set at every project load; Manual: only with
  MARK NOW, and the marks saved with the project are kept). It sits in this column but is one of your preferences, the
  same for every project and every Fairy Tapes plug-in. A project saved in Manual and opened while your choice is Auto
  starts from Auto: its saved marks are replaced by the values just loaded. **MARK NOW** (the marks at the current values,
  saved with the project).
- **DEVICES:** the block values of the six devices (the table above).
- **ROUTING:** the signal flow diagram.
- **CREDITS:** version, licence, third-party components with author and licence, legal notices.

### Where preferences live

Two small text files (lines `key=value`) in the `FairyTapes` folder of your preferences folder:

- `Common.prefs`, shared by every Fairy Tapes plug-in: `wear=Off|Light|Heavy`, `notes=Show|Hide` (NOTES LAYER),
  `tapeFont=Zeyada|RockSalt|HomemadeApple`, `valuesFont=Tape|Standard` and `recallMarks=Auto|Manual` (and the model
  folders of the plug-ins that load models). A choice made in any plug-in applies to all of them, to every instance and
  to the ones opened later; an editor that is already open follows the file within about a second. Only the keys you
  changed are written, and keys Hotline does not know (from a newer version) are kept.
- `Hotline.prefs`, Hotline's own: `size=75|90|100|125`. Older versions also wrote the appearance keys here; they are
  copied into `Common.prefs` when that file has no value of its own for them, and are ignored from then on. This is
  checked again, for each key `Common.prefs` still lacks, whenever an editor is created or opened and at the first
  project load. They stay in this file only until Hotline next rewrites it (when you change SIZE), which writes only its
  own keys; a downgrade to a version older than the common preferences will not see the choices made since.

| System | Folder |
|---|---|
| Linux | `$XDG_CONFIG_HOME/FairyTapes/` (when that variable is an absolute path), otherwise `~/.config/FairyTapes/` |
| macOS | `~/Library/Application Support/FairyTapes/` |
| Windows | `%APPDATA%\FairyTapes\` |

A missing, unreadable, binary or oversized file (over 512 KB for `Common.prefs`, 64 KB for `Hotline.prefs`), or an
invalid value, falls back to the defaults, one setting at a time. Writes are atomic; a failed write is never fatal (the
choice still applies to the open editor). You can delete either file safely: without `Common.prefs`, the next editor
that opens copies back the appearance choices and the model folders still left in the plug-ins' own files (else the
defaults are used); RECALL MARKS was never kept in those files and goes back to Auto.

## Install and build

Pre-built bundles are not published yet. To install a bundle you built, copy `Hotline.vst3` into your host's VST3 folder
(the root [README](../../README.md#download) lists the folders).

Clone the repository with its submodules (see the root [README](../../README.md#getting-the-sources)): the suite is
configured as a whole. Build in a scratch folder outside the repository, and only the targets you need:

```bash
cmake -S . -B /tmp/hotline-build -DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON
cmake --build /tmp/hotline-build -j2 --target hotline hotline_tests hotline_ui_tests hotline_decor_tests \
  hotline_back_tests hotline_editor_tests hotline_factory_test hotline_state_module_test hotline_processor_test
ctest --test-dir /tmp/hotline-build -R hotline --output-on-failure
```

Output: `dist/Hotline.vst3` in the repository root, whatever the build folder. The factory, state module and processor
tests load that bundle (on Linux and macOS) and are skipped if it is missing.

**Linux system packages.** VSTGUI needs these to build (the list used by the CI, Ubuntu 24.04):

```bash
sudo apt-get install -y \
  libcairo2-dev libfreetype-dev libfontconfig1-dev libpango1.0-dev \
  libxcb1-dev libxcb-util-dev libxcb-cursor-dev libxcb-keysyms1-dev libxcb-xkb-dev \
  libxkbcommon-dev libxkbcommon-x11-dev \
  libx11-dev libx11-xcb-dev libwayland-dev wayland-protocols \
  libglib2.0-dev libgtkmm-3.0-dev libsqlite3-dev libexpat1-dev
```

To run the editor you need the matching runtime libraries (Cairo, Pango, FreeType, Fontconfig, xcb, xkbcommon). The
editor embeds only in X11 windows: native Wayland windows are refused, so the host must run on X11 or XWayland.

## Technical notes

### Buses, latency and tail

One stereo input and one stereo output (other arrangements are refused). No latency: nothing looks ahead. The reported
tail is the time the longer of the two room tails takes to fall below −60 dB. Block values (device row, Morph and the
user controls) are recomputed every 32 samples and follow their target with a 10 ms smoothing; frequencies move on a
log scale, levels in dB. At Morph 0 every block lands exactly on its pass-through path.

### Saved state (v3)

The project stores `kStateVersion = 3`: the 11 normalized parameter values, then the instance **decor** (the wear seed,
the angles of the four screws as the user's rotation added to the seeded angle, the tape texts), then the **recall
marks** (mode Auto / Manual, whether marks exist, one value per parameter; shared code in
`shared/ui/include/fairy_ui/recall_marks.h`, the same block as Pillow Talk's v4). The stored mode is written with your
RECALL MARKS preference, so an older version reads it; at a load it is ignored and the preference decides. v1 (parameters only) and v2 (no marks)
still load, with defaults for what they lack (no stored marks, mode Auto: the load itself sets the marks at the loaded
values); a missing or 0 seed generates a new one, saved with the next `getState`. An unknown version, short data or a
non-finite parameter refuses the state. Parameters are clamped to [0, 1], angles wrap to [0, 360), tape texts keep
printable ASCII only (at most 14 characters, 6 texts); a non-finite mark takes the parameter's loaded value, a mark flag
other than 0 or 1 refuses the state. Editing the decor (screws, texts, Mark now) marks the project as changed; RECALL
MARKS, a preference, does not.

### Hidden display parameters

The LEVEL box reads read-only hidden parameters (`kIsReadOnly | kIsHidden`), from ID 1000, outside the persistent table
and not saved. If the host does not forward them to the controller, the meters stay still but the plug-in works
normally.

| ID | Symbol | Normalized value |
|---|---|---|
| 1000 / 1001 | `kMeterInL` / `kMeterInR` | input peak L / R, linear over −60 to +6 dB |
| 1002 / 1003 | `kMeterOutL` / `kMeterOutR` | output peak L / R (after Bypass), linear over −60 to +6 dB |
| 1004 | `kClipIn` | 1 when an input sample reached 1.0 or more, held for 2 s of audio time |
| 1005 | `kClipDrive` | 1 when the drive output reached 0.9 with effective drive 10 % or more, held for 2 s |
| 1006 | `kClipOut` | 1 when an output sample reached 1.0 or more, held for 2 s |
| 1007 | `kClipClear` | the only writable one: the editor writes 1 when a clip LED is clicked; the processor clears the clips and answers 0 |

### Graphics

There is no background image: panel, boxes, printing, controls, wear, tapes and screws are drawn by code with the shared
kit in `shared/ui`. The only asset is the grain tile `shared/ui/assets/panel_grain.png`, copied into the bundle
(`Contents/Resources`) after the build; without it the panel is plain `#161617`.

The tape font outlines are not compiled into the plug-in: they are three data files shared by the suite,
`shared/ui/assets/fonts/tape_*.glyphs` (one per font, each under its own licence), copied after the build into
`Contents/Resources` together with the three font licence texts, and read by the editor when it opens. If a file is
missing, that font's text is written with the plain system font. They are generated (needs `fontTools`) by
`shared/ui/tools/gen_tape_fonts.py` from the TTF files listed in `shared/ui/assets/fonts/README.md` (sources, SHA-256 and
licences). From the repository root:

```bash
python3 shared/ui/tools/gen_tape_fonts.py --zeyada Zeyada.ttf --rocksalt RockSalt-Regular.ttf \
  --homemade HomemadeApple-Regular.ttf --out-dir shared/ui/assets/fonts
```

### Render tool

`hotline_render` draws the editor offscreen into a PNG, without a host. It is not built by default:
`cmake --build <build> --target hotline_render`. Options: `bypass`, `characterin=off`, `device=<0..5>`, `mono`,
`meters`, `clips`, `no-grain`, `wear=off|light|heavy`, `seed=<n>`, `tape<slot>=<text>`, `screw<i>=<degrees>`,
`tapefont=<0..2>`, `back=settings|devices|routing|credits`, `flip=<0..1>`, `set=<key>:<index>`, `size=75|90|100|125`
(the PNG drawn at that zoom: 1250 x 588 at 125 %; default 100 %), `recall` (MARK NOW at the current values) then `moved`
(four knobs turned away, so their recall marks show), `recall-mode=auto|manual`, `notes=hide|show`. `wear=`,
`tapefont=`, `notes=` and `recall-mode=` are in-memory overrides of the common preferences (the front and the SETTINGS
tab both show them); without them the defaults are drawn: the tool points `Common.prefs` at a scratch folder of its own
under the system temporary folder, empty at the start and removed when the tool ends, so it never reads, migrates or
writes your common preferences. `set=` writes as a click on the back would: the common choices go to that scratch
`Common.prefs`, but SIZE (`set=4:…`) goes to your own `Hotline.prefs`, so point `XDG_CONFIG_HOME` at a scratch folder
when you use it. The full list is at the top of `tools/render_editor.cpp`.

The back of the HTML preview (`docs/mockups/hotline_rack.html`) matches the editor since 2026-11-02: 470 px tall, tabs
SETTINGS, DEVICES, ROUTING and CREDITS, with the editor's texts and diagram.

### Manual check list

- [ ] Look compared with the preview (front panel) and with `hotline_render` (back panel).
- [ ] Open and close the editor many times (no crash, no hang).
- [ ] Move every control: automation records it and undo reverts it.
- [ ] Listen to the six devices on a vocal; Morph automated from 0 to 100 % without clicks.
- [ ] Meters and the IN, DRV and OUT clip LEDs with a real signal; a click on a clip LED clears them.
- [ ] Wear Off / Light / Heavy; write on a tape; turn the screws; flip to the back; settings that persist.
- [ ] HiDPI (Windows or Linux at 150 to 200 %): size = 1000 x 470 times the factor, sharp.
- [ ] SIZE on the back (75 / 90 / 100 / 125 %): the window resizes at once and stays sharp; SIZE times the host factor
      (for example 125 % at 150 %); closing and opening the editor keeps the choice. Tried so far only against a simulated
      host (tests/test_editor.cpp), including one that refuses the resize.
- [ ] Common preferences: two instances, and Hotline next to another Fairy Tapes plug-in, with both editors open: a WEAR,
      TAPE FONT or RECALL MARKS choice in one reaches the other within about a second; a project saved in Manual and
      reopened with Auto starts from Auto. Tried so far only in the unit tests, not in a real host.
- [ ] Linux: X11 embedding only; with native Wayland the editor is refused.

## Third-party code and licences

Hotline is free software under the GNU General Public License v3.0 ([LICENSE](../../LICENSE)). It has none of The
Stripper's third-party DSP components (no NAM, Dusk Audio, Airwindows, Eigen or nlohmann/json).

| Component | Author | Licence | Used for |
|---|---|---|---|
| VST 3 SDK | Steinberg Media Technologies | MIT | plug-in format, processor and controller |
| VSTGUI | Steinberg Media Technologies | BSD-3-Clause | the editor |
| `fairy_ui` (`shared/ui`) | Fairy Tapes | GPL-3.0 | shared rack controls, meters, wear, tapes, screws, back panel, routing diagram |
| Zeyada (tape font) | Kimberly Geswein | SIL Open Font License 1.1 | handwriting on the tapes; outlines in a separate data file in `Contents/Resources` |
| Rock Salt (tape font) | Font Diner (Sideshow) | Apache-2.0 | handwriting on the tapes; outlines in a separate data file in `Contents/Resources` |
| Homemade Apple (tape font) | Font Diner | Apache-2.0 | handwriting on the tapes; outlines in a separate data file in `Contents/Resources` |
| Freeverb tuning values | Jezar at Dreampoint | Public domain | Room: the comb and allpass delay lengths and the stereo spread (own Schroeder implementation, no Freeverb code) |

The filter coefficients follow the published RBJ Audio EQ Cookbook formulas (own implementation). Font sources and
licence texts: [shared/ui/assets/fonts/README.md](../../shared/ui/assets/fonts/README.md). The whole suite:
[THIRD_PARTY.md](../../THIRD_PARTY.md).

## Documents

- Design spec: [2026-10-10-hotline-design.md](../../docs/superpowers/specs/2026-10-10-hotline-design.md) (the editor is
  covered there too, §4 and §5)
- Plan: [2026-10-10-hotline.md](../../docs/superpowers/plans/2026-10-10-hotline.md)
- HTML preview: [docs/mockups/hotline_rack.html](docs/mockups/hotline_rack.html)
- Common design rules: [docs/DESIGN_SYSTEM.md](../../docs/DESIGN_SYSTEM.md)
