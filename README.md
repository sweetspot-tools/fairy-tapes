# Fairy Tapes

A suite of VST3 audio plug-ins with an analog, hands-on feel. Each plug-in does one job with a few controls, behind a
rack-style panel with worn paint, paper tape you can write on and screws you can turn.

Published by **Sweetspot Tools** ([github.com/sweetspot-tools](https://github.com/sweetspot-tools)). VST3 vendor
"Sweetspot Tools", macOS bundle identifiers `com.sweetspot-tools.fairytapes.<plugin>`.

**License:** GNU General Public License v3.0 (GPL-3.0), full text in [LICENSE](LICENSE). Third-party code, fonts and
their licences: [THIRD_PARTY.md](THIRD_PARTY.md).

> **Work in progress.** The plug-ins are under active development and not released yet. Each README states what works
> and what is still to be checked in a host.

## The plug-ins

|  | Plug-in | Put it on | What it does | Status |
|---|---|---|---|---|
| <img src="src/the-stripper/docs/images/panel.png" width="240" alt="The Stripper"> | [The Stripper](src/the-stripper/) | single tracks, groups, mix bus | Channel strip: filters, 4-band EQ, compression, drive through a NAM model or tape, limiter and gate. One switch picks Channel or Mix bus voicing. | DSP and editor done; host, Windows/macOS and CUDA checks pending |
| <img src="src/pillow-talk/docs/images/panel.png" width="240" alt="Pillow Talk"> | [Pillow Talk](src/pillow-talk/) | vocals, or a return bus | Tape echo that ducks its own repeats while the singer sings and lets them bloom in the pauses. No send automation. | Done; manual check in hosts pending |
| <img src="src/hotline/docs/images/panel.png" width="240" alt="Hotline"> | [Hotline](src/hotline/) | vocals, intros, any track | Makes the sound come out of a megaphone, phone, walkie-talkie, AM radio, station PA or cheap speaker. One Morph knob goes from clean to device. | Done; manual check in hosts pending |
| <img src="src/deep-throat/docs/images/panel.png" width="240" alt="Deep Throat"> | [Deep Throat](src/deep-throat/) | vocals: speech, singing, screams | Vocal channel strip with three modes: level rider, breath reduction, corrective EQ, de-esser, compressor and tone. | DSP and editor done; manual check in hosts pending |
| <img src="src/happy-ending/docs/images/panel.png" width="240" alt="Happy Ending"> | [Happy Ending](src/happy-ending/) | the master bus | Mastering chain: fine EQ, vibe EQ, glue compressor, clipper, limiter and final loudness, with LUFS metering and a fixed ceiling. | Audio engine and editor done; by-ear tuning and host check pending |
| <img src="src/doggystyle/docs/images/panel.png" width="240" alt="Doggystyle"> | [Doggystyle](src/doggystyle/) | drum groups, bass and guitar groups | Aggressive parallel compression with two opposite characters, plus an optional NAM stage with the model chosen on the panel. | DSP and editor done; host and by-ear checks pending |

Each README has a picture of the panel, the signal flow diagram (the ROUTING page of the panel), the controls and the
build commands. The pictures are rendered from the HTML previews by
[docs/mockups/render_previews.js](docs/mockups/render_previews.js); Doggystyle's come from the editor itself, drawn offscreen by
its `doggystyle_render` tool.

## Download

The easiest way will be [Sweetspot Center](https://github.com/sweetspot-tools/sweetspot-center), a desktop app that installs and updates the plug-ins from these releases.

Pre-built binaries are **not** in this repository. They will be published in the
**[GitHub Releases](https://github.com/sweetspot-tools/fairy-tapes/releases)**, each built from the tagged source.
Until then, build from source (below) or take the CI artifacts (see [CI](#ci-github-actions)).

To install, copy the `.vst3` bundle into your host's VST3 folder:

| System | Folder |
|---|---|
| Windows | `C:\Program Files\Common Files\VST3` |
| macOS | `~/Library/Audio/Plug-Ins/VST3` (or `/Library/Audio/Plug-Ins/VST3`) |
| Linux | `~/.vst3` (or `/usr/lib/vst3`) |

The macOS builds are universal (Apple Silicon and Intel) and need macOS 11 or newer.

On Linux the editors embed only in X11 windows: the host must run on X11 or XWayland.

## Getting the sources

```bash
git clone --recurse-submodules https://github.com/sweetspot-tools/fairy-tapes.git
cd fairy-tapes
# if you cloned without --recurse-submodules:
git submodule update --init --recursive
```

This fetches what the build needs: `vendors/vst3sdk` (VST 3 SDK and VSTGUI) and `vendors/NeuralAmpModelerCore` (with
its own dependencies).

`vendors/airwindows` and `vendors/dusk-audio-plugins` are **reference sources**: their code is already ported into
`src/` and `shared/`, so they are marked `update = none` and skipped by the commands above. They stay as submodules to
record the exact upstream commit the ports came from. To fetch them (to compare with the original or port another
algorithm):

```bash
git submodule update --init --checkout vendors/airwindows vendors/dusk-audio-plugins
```

Do not move a submodule to another commit by accident (`git pull` inside it): change a pinned commit only on purpose,
then adjust the CMake source lists and run the tests.

## Build

Requirements: CMake 3.25 or newer and a C++20 compiler (Visual Studio 2022, Xcode, GCC or Clang). On Linux, the
system packages VSTGUI needs (list used by the CI, Ubuntu 24.04):

```bash
sudo apt-get install -y \
  libcairo2-dev libfreetype-dev libfontconfig1-dev libpango1.0-dev \
  libxcb1-dev libxcb-util-dev libxcb-cursor-dev libxcb-keysyms1-dev libxcb-xkb-dev \
  libxkbcommon-dev libxkbcommon-x11-dev \
  libx11-dev libx11-xcb-dev libwayland-dev wayland-protocols \
  libglib2.0-dev libgtkmm-3.0-dev libsqlite3-dev libexpat1-dev
```

Build one plug-in with CMake (the build folder can live anywhere; `GPU_NAM_DISABLE_CUDA=ON` skips the optional CUDA
path of The Stripper):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON
cmake --build build --config Release -j2 --target hotline
```

On macOS the build is universal by default; add `-DCMAKE_OSX_ARCHITECTURES=arm64` (or `x86_64`) to build one architecture
faster.

Targets: `the_stripper`, `pillow_talk`, `hotline`, `deep_throat`, `happy_ending`, `doggystyle`. Each bundle is written to `dist/`
(`TheStripper.vst3`, `PillowTalk.vst3`, `Hotline.vst3`, `DeepThroat.vst3`, `HappyEnding.vst3`, `Doggystyle.vst3`). Building every target
at once needs a lot of memory: build the ones you need.

The scripts in the root wrap the same steps and run the tests first:

```bash
./build.sh              # all plug-ins
./build.sh the-stripper # one plug-in
./build.sh --configure  # configure only
```

On Windows, `build.bat` does the same from a "x64 Native Tools Command Prompt for VS" (`build.bat the-stripper`).

## Tests

Each plug-in has its test targets (for example `the_stripper_tests`, `hotline_tests`); the plug-in READMEs list them.
Build the ones you need, then run `ctest --test-dir build --output-on-failure` (add `-R <plugin>` to filter). Tests stay
green before and after every change, and new code comes with a test.

## CI (GitHub Actions)

A push or pull request to `master` builds the suite on Linux, Windows and macOS
([.github/workflows/build.yml](.github/workflows/build.yml)). The workflow checks out the submodules, builds, and
uploads one artifact per plug-in and system: `the-stripper-<os>`, `pillow-talk-<os>`, `deep-throat-<os>`,
`hotline-<os>`, `happy-ending-<os>`, `doggystyle-<os>` with `<os>` = `linux`, `windows` or `macos`. The CI does not run `ctest`.

To use a build: open the run, **Summary**, **Artifacts**, download the one for your system, unzip it and copy the
`.vst3` folder into your host's VST3 folder.

## Releases

One GitHub release per plug-in, built by [.github/workflows/release.yml](.github/workflows/release.yml):

- **Tag:** `<plugin>-v<MAJOR.MINOR.PATCH>`, with `<plugin>` the folder under `src/` (`the-stripper-v1.2.0`,
  `happy-ending-v1.0.0`), pushed on a commit that is on `master`.
- **Version:** the tag must match `project(<Bundle> VERSION x.y.z)` in `src/<plugin>/CMakeLists.txt` and the string in
  `src/<plugin>/src/version.h`. The script below keeps the three aligned.
- **Assets:** one zip per platform, `<Bundle>-<version>-<platform>.zip` with `<platform>` = `windows`, `macos` or
  `linux` (`TheStripper-1.2.0-windows.zip`). Each holds the `.vst3` bundle, `LICENSE`, `THIRD_PARTY.md` and `LICENSES/`.
  The Sweetspot Tools website builds its download buttons from these names, so the workflow refuses any other name.

Releases are made only with [tools/release/release.sh](tools/release/release.sh). Do not create or push the tags by hand.

```bash
tools/release/release.sh --all --dry-run  # show the current and the proposed versions, change nothing
tools/release/release.sh the-stripper     # one plug-in, or --all for every plug-in with something new
```

1. On `pre-release`, the script proposes the version from the commits, writes it to the two files and commits.
2. Push `pre-release` and merge it into `master`.
3. When the Build on `master` is green, run the script again. It asks whether the plug-in was tried in a host, then creates
   and pushes the tag, which starts the release workflow.
4. Merge `master` back into `pre-release`.

The naming rule and the packing live in [tools/release/release.py](tools/release/release.py) (tests:
`python -m pytest tools/release`). macOS builds are not signed or notarized yet.

## Repository layout

- **`src/`**: one folder per plug-in, with its README, `docs/` (notes, HTML preview of the panel, images) and `tests/`.
- **`shared/`**: code shared by the plug-ins: `gpu_nam` (NAM on GPU, CUDA), `nam_drive`, `inflator` and `ui`
  (`fairy_ui`, `fairy_ui_widgets`: the controls, wear, tape, screws and back panel drawn by code).
- **`vendors/`**: third-party repositories as git submodules, pinned to a commit. See [THIRD_PARTY.md](THIRD_PARTY.md).
- **`LICENSES/`**: licence texts of ported third-party code whose source is not in a fetched submodule.
- **`docs/`**: shared design rules ([DESIGN_SYSTEM.md](docs/DESIGN_SYSTEM.md)), the page with every preview
  ([docs/mockups/index.html](docs/mockups/index.html), open it from a local web server rooted in the repository) and
  the design specs and plans in `docs/superpowers/` (in Italian).
- **`build/`** and **`dist/`**: build output, not in the repository (gitignored).

The panel and signal flow images in each README are rendered from the HTML previews by
[docs/mockups/render_previews.js](docs/mockups/render_previews.js); Doggystyle's come from the editor itself, drawn offscreen by
its `doggystyle_render` tool.

## Branches

- **master** is the released line; it only receives merges of **pre-release**.
- **pre-release** collects the work; feature branches (`feat/<plugin>`, `fix/<topic>`, `docs/<topic>`) start from it
  and merge back into it when needed.
- CI runs on push and pull request to `master`.

## Development

- Conventions for contributors and coding agents: [CLAUDE.md](CLAUDE.md) and [.cursorrules](.cursorrules).
- Local settings go in `.env` (gitignored); [.env.example](.env.example) lists the keys.

## Trademarks

VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other countries. Hardware and product
names that appear in the documentation describe a sound or a style; their owners do not endorse these plug-ins.
