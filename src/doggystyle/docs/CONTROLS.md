# Doggystyle: controls

These are the 15 parameters of Doggystyle. The editor shows them as knobs, buttons and the Ratio faces (see the [README](../README.md#editor)); they also show up in the host's generic parameter list and can be automated.

| Parameter | Range | Default | What it does |
|---|---|---|---|
| Bypass | Off / On | Off | The output is the input. |
| Input | -12.0 to +12.0 dB | 0.0 dB | Level into both branches and into the dry signal. |
| Slap Amount | 0 to 100 % | 50 % | Input gain of the Slap branch (0 to +30 dB) into a fixed threshold; the level is compensated. |
| Slap Ratio | 4, 8, 12, 20, All | 12 | All = 20:1 with attack and release halved and a harder-driven output transformer. |
| Slap Attack | 0.02 to 0.80 ms | 0.06 ms | |
| Slap Release | 20 to 1100 ms | 81 ms | |
| Thump Amount | 0 to 100 % | 40 % | Lowers the threshold (-6 to -30 dB) and drives the tube stage harder; the level is compensated. |
| Thump Attack | 5.0 to 60.0 ms | 13.5 ms | Slow settings let the hit through. |
| Thump Release | 40 to 800 ms | 179 ms | Two stages: part of the reduction comes back four times faster. |
| Detector HP | 20 to 250 Hz | 80 Hz | High-pass (12 dB/oct) on the detectors of both branches only, never on the audio: keeps the kick or bass from pumping the whole group. |
| Blend (Slap-Thump) | 0 to 100 % | 50 % | 0 % = Slap only, 100 % = Thump only, constant power. |
| Mix | 0 to 100 % | 100 % | 0 % = dry (after Input), 100 % = compressed. |
| NAM Bypass | Off / On | On | On = the NAM stage is skipped. On the panel it is the **IN** button of the NAM box, inverted (IN lit = Off). |
| NAM Drive | 0 to 100 % | 30 % | How hard the signal is pushed into the model (0 to +20 dB), level compensated. |
| Output | -12.0 to +12.0 dB | 0.0 dB | Last in the chain. |

The level compensation keeps a steady signal at -18 dBFS RMS close to its input level whatever the Amount, with the
default attack and release. Other time settings change how much gets through, and so the level.

## Loading a NAM model

**From the panel.** Click the paper-tape strip in the NAM box: the model browser opens over the panel, with the folders
you added (**FOLDERS...** on the back, under SETTINGS, NAM MODELS, adds, removes and lists them; they are kept for you in
the suite's `Common.prefs`, not in the project). Pick a `.nam` file and press LOAD, then turn the **IN** button of the NAM box
on. The strip shows the model name; `Loading...` while it loads; `No model`; or the error (for example a file that is not
a NAM model). With an error or no model the NAM stage passes the signal through. The model path is saved with the
project.

**`doggystyle.json` (fallback, for hosts or setups without the editor).** Put a file called `doggystyle.json` **next to
the plug-in binary**, inside the bundle:

| System | Folder |
|---|---|
| Windows | `Doggystyle.vst3\Contents\x86_64-win\` |
| macOS | `Doggystyle.vst3/Contents/MacOS/` |
| Linux | `Doggystyle.vst3/Contents/x86_64-linux/` |

```json
{ "nam_model": "/home/me/nam/my-amp.nam" }
```

- A relative path starts from the folder of `doggystyle.json`. On Windows write `/` or `\\` in the path.
- The file is read when the plug-in is inserted. A missing or invalid file, or a model that does not exist, is ignored.
- Then set **NAM Bypass** to Off (the IN button of the NAM box on).
- The model path is saved with the project and wins over `doggystyle.json` when the project is reopened. A project saved
  without a model takes the one of `doggystyle.json`. A model chosen on the panel replaces it for that project.
- Replacing the bundle with a new build or download may remove the file: keep a copy.
