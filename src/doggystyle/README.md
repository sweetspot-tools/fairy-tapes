# Fairy Tapes · Doggystyle *(working title)*

Aggressive parallel compression for drum groups and for bass and guitar groups in rock, metal and grindcore. Two
branches with opposite characters run side by side and are blended with the dry signal: dense and loud, without losing
the hits. No latency.

- **Slap:** fast, brutal FET-style compression, up to "All" (20:1). It flattens the group and pushes the transients out.
- **Thump:** heavy VCA-style compression with a slow attack. It lets the kick and snare hit through, then adds body and
  density with tube saturation.
- An optional NAM stage at the end for more dirt.

**Status:** DSP and automated tests are done, without a custom editor (the host's parameter list). Still to check: the
plug-in in a real host, the sound by ear, and the Windows, macOS and CUDA builds.

## When to use it

- **Drum group.** Start with Blend at 50 %, raise the two Amounts, then pick the balance: towards Slap for snap and
  aggression, towards Thump for weight. Use Mix to keep some of the untouched hits.
- **Bass and guitars together.** Raise **Detector HP** so the low end does not pump the group.
- **Grit.** Load a NAM model and switch the NAM stage on after the mix.

## Signal flow

```text
                      +-> Slap  (transformer, FET-style comp) --+
IN -> Input -+--------+                                         +-> Blend -+
             |        +-> Thump (VCA-style comp, tube) ---------+          |
             |                                                             v
             +------------------------ dry ----------------------------> Mix -> NAM (optional) -> Output -> OUT
```

**Detector HP** filters only what the two compressors listen to. Bypass copies the input to the output.

## Controls

15 host parameters, listed with ranges and defaults in [docs/CONTROLS.md](docs/CONTROLS.md), which also explains how to
load a NAM model with `doggystyle.json`.

## Editor

None yet: use the host's generic parameter list.

## Install and build

Pre-built bundles are not published yet. To install a bundle you built, copy `Doggystyle.vst3` into your host's VST3
folder (the root [README](../../README.md#download) lists the folders).

Clone the repository with its submodules (see the root [README](../../README.md#getting-the-sources)): the suite is
configured as a whole, so the system packages listed there are needed too. Build in a scratch folder outside the
repository, and only the targets you need:

```bash
cmake -S . -B /tmp/doggystyle-build -DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON
cmake --build /tmp/doggystyle-build -j2 --target doggystyle doggystyle_tests doggystyle_module_test
ctest --test-dir /tmp/doggystyle-build -R doggystyle --output-on-failure
```

Output: `dist/Doggystyle.vst3` in the repository root. The module test loads a copy of that bundle's binary (Linux and
macOS) and is skipped if it is missing.

## Technical notes

- One stereo input and one stereo output. No latency, NAM stage included: inference runs inside the block.
- The two branches are stereo linked in their detectors. Both always run, whatever the Blend.
- After 200 ms of digital silence the colour stages are reset and the output is exactly zero.
- Input, Output, Mix, Blend and Bypass glide over 10 ms; the other controls apply at the next block.
- Non-finite input samples (NaN, infinity) are treated as silence.
- A NAM model is loaded when the host activates the plug-in, and rebuilt if the sample rate changes.
- Saved state (version 1): the 15 normalized parameters, then the NAM model path (length and UTF-8 bytes).
- NAM stage: `shared/nam_drive`, the same as The Stripper (CUDA with CPU fallback). The model is loaded on a worker
  thread.

## Third-party code and licences

Doggystyle is free software under the GNU General Public License v3.0 ([LICENSE](../../LICENSE)).

| Component | Author | Licence | Used for |
|---|---|---|---|
| VST 3 SDK | Steinberg Media Technologies | MIT | plug-in format, processor and controller |
| Multi-Comp hardware emulation (`shared/hardware_emulation`) | Dusk Audio | GPL-3.0 | transformer stages of Slap, tube stage of Thump |
| NeuralAmpModelerCore, with AudioDSPTools | Steven Atkinson | MIT | NAM stage |
| Eigen | Eigen contributors | MPL-2.0 | NAM core dependency |
| nlohmann/json | Niels Lohmann | MIT | `.nam` files and `doggystyle.json` |

The detector high-pass follows the published RBJ Audio EQ Cookbook formulas (own implementation). The whole suite:
[THIRD_PARTY.md](../../THIRD_PARTY.md).

## Documents

- Controls: [docs/CONTROLS.md](docs/CONTROLS.md)
- Design: [2026-10-09-doggystyle-design.md](../../docs/superpowers/specs/2026-10-09-doggystyle-design.md) (in Italian)
- Plan: [2026-10-09-doggystyle.md](../../docs/superpowers/plans/2026-10-09-doggystyle.md) (in Italian)
- First concept notes: [docs/CONCEPT.md](docs/CONCEPT.md). The design above replaces them where they differ.
