# Paperface 50 Emulation

An unofficial, non-commercial software emulation of the **Serge Paperface 50th
Anniversary Edition** modular synthesizer system — all three panels (HELIOS
voice, PARIS-FLASH slopes, TEMPO DI ROMA sequencing) — as fully
banana-patchable AU/VST3 plugins for macOS, written in C++/JUCE.

![Full system UI](docs/ui_preview.png)

Everything is patchable exactly as on the hardware: drag banana cables between
any jacks, stack outputs, build feedback patches. Nothing sounds until you
patch it. Behavior follows the official *Paperface 50 user manual* v0.1
(Random\*Source, Dec 2023); the panel UI is a from-scratch programmatic
redrawing in the style of that manual's panel drawings — no scanned or
copied assets.

| Plugin | Type | Formats |
|---|---|---|
| **Paperface 50** | Instrument (`aumu Pf50 Bktv`) | AU · VST3 · Standalone |
| **Paperface 50 FX** | Music effect (`aumf Pf5F Bktv`) | AU · VST3 · Standalone |

## Install (no build needed)

Grab the latest files from the **[Releases page](../../releases/latest)**:

* **macOS** (11 or later, Apple Silicon and Intel): download `Paperface50-<version>-macOS.pkg` and open it. If
  Gatekeeper objects (the installer is not notarized), right-click the file and choose *Open*. Tick what you want:
  the instrument and/or the FX version, each as AU, VST3 and/or standalone app. Rescan plug-ins in your DAW.
  `Paperface50-<version>-macOS-bundles.zip` has the raw bundles and a manual-install note.
* **Windows** (x64, built by CI when available): download `Paperface50-<version>-Windows-x64.zip`, unzip, copy the
  `.vst3` folders to `C:\Program Files\Common Files\VST3\`.

The plug-ins appear under **Renky Denk Audio › Paperface 50 / Paperface 50 FX**. Nothing sounds until you patch it.

## Status

**v1.3.0** (branch, not released) — a bigger, resizable window and presets.
- **Window:** drag the corner to make the panel larger or smaller; it always keeps its
  proportions. Once the window reaches the size of your screen it stops growing and the
  panel scrolls. There is also a zoom menu (50-300 %), - / + buttons, pinch, and
  Cmd-scroll. The zoom is saved with the session. Plain scrolling now moves the panel;
  hold Option to scroll a knob.
- **Presets:** SAVE stores every knob, switch and cable as a `.pf50preset` file in
  `~/Music/Renky Denk Audio/Paperface 50/Presets`, shared by both plug-ins. The menu lists
  factory patches and your own, `<` and `>` step through them, and a star marks unsaved
  changes. Factory patches now start from a clean panel.
- **Panel:** HELIOS, PARIS-FLASH and TEMPO DI ROMA are now the same size (the two
  narrower ones are spaced out), labels are larger, and knobs have tooltips.
- The sound engine is unchanged from v1.2.0.

**v1.2.0** (branch, not released) — combines v1.1.0 with the factory-patch level
fix and three DSP changes: FX latency is reported to the host, knobs move smoothly
instead of in block-sized steps, and the triple waveshaper folds at 2x oversampling.
Saved patches keep their settings; patches using the waveshaper sound cleaner at
high notes and drive, and routes through it are 3 samples longer (reported to the host).

**v1.1.0** — VCV Rack-style cable gestures (see [Patching](#patching)), stable
cable colours and jack tooltips; DSP unchanged from v1.0, and saved sessions
are compatible both ways (v1.0 sessions open in v1.1 and vice versa).

**v1.0.0** — feature-complete first release. All hard gates green on macOS
arm64: 73/73 headless DSP verification tests (1V/oct tracking ≤3 cents,
12 dB/oct filter slopes, ring-mod carrier suppression, feedback-stress
NaN-free, bit-exact state round-trip, ~55× realtime single-core on M2 Max),
`auval` PASS for both Audio Units. The v2 program — component-level circuit
modeling with tiered accuracy (static curves → semi-physical → full DK/WDF →
neural hero blocks) and a computed CPU budget for M-series chips — is in
[`docs/PF50_V2_PLAN.md`](docs/PF50_V2_PLAN.md) with an editable cost model in
[`docs/PF50_v2_cost_model.xlsx`](docs/PF50_v2_cost_model.xlsx).

## How this was built

The project was built end-to-end by Claude (Anthropic) as the demonstration
run of a **Gauntlet Loop** — Matt Shumer's builder/critic iteration technique
— in its *Verifiable Gauntlet* variant: hard gates (compile, the 73-assertion
DSP suite, `auval`, install) were written and frozen **before** any
implementation code, and the panel UI had to survive blind comparison by
fresh critic agents against the manual's drawings until a critic preferred
it. The frozen gauntlet and the complete round log (including the two failed
rounds and what they caught) are preserved in [`gauntlet/`](gauntlet/) —
read `LOG.md` for the honest history. Technique credit: Matt Shumer
([Claude-of-Duty](https://github.com/mshumer/Claude-of-Duty)); variants drawn
from [robonuggets/gauntlet-loop](https://github.com/robonuggets/gauntlet-loop)
(CC BY 4.0) and [martbln/benchmark-loop](https://github.com/martbln/benchmark-loop).

## Building from source

Requirements: macOS (arm64 tested; Linux builds VST3/Standalone), CMake ≥3.22,
Xcode command-line tools, and JUCE 8 — a checkout at `~/JUCE` is used if
present, otherwise CMake fetches JUCE 8.0.6.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/pf50_gauntlet          # run the 73-assertion DSP verification suite
./build/pf50_uxtests_artefacts/Release/pf50_uxtests   # editor UX suite (cable gestures, tooltips, state)
auval -v aumu Pf50 Bktv        # after copying the AU into ~/Library/Audio/Plug-Ins/Components
```

Measurement bench (null tests vs `main`, aliasing, THD, filter response, DC,
latency, denormals, CPU; non-zero exit on regression; also runs in CI):

```bash
python3 bench/run_bench.py --plugin-bench build   # report in bench/out/report.md
```

See [`bench/README.md`](bench/README.md).

Built plugins land in `build/*_artefacts/Release/{AU,VST3,Standalone}`; copy
the `.component` and `.vst3` bundles into `~/Library/Audio/Plug-Ins/`.

## Quick start in a DAW

Load **Paperface 50** in an instrument slot, open **PATCHES** (top right),
choose *First Voice*, play MIDI. Audio reaches the DAW only through the I/O
strip's **OUT L/R** jacks or a FILTER's **BAL. OUT** tap — like the hardware,
silence means "patch something." See [Patching](#patching) for the cable gestures. Knobs:
drag, ⇧ fine, double-click reset. The whole patch (cables + knobs) saves with
the host project. Module-by-module reference: [`docs/PANEL_SPEC.md`](docs/PANEL_SPEC.md);
deliberate engineering interpretations of under-documented panel details are
logged in `gauntlet/LOG.md`.

## Patching

Cables work like VCV Rack (the same model as Serge Animal TKB v2.0.2):

- **Drag from an output** to an input to add a cable. Outputs feed any number of inputs.
- **Drag from a patched input** to pick up its most recent cable. Drop it on another input
  to move it, or on empty panel to delete it; dropping it back (or on a jack it can't
  connect to) leaves it where it was. Repeat to peel stacked cables off newest-first.
- **⌘-drag** (Ctrl on Windows) **a patched output** to move the output end of its most
  recent cable; **⌘-drag a patched input** to stack another cable on it. Stacked cables on
  one input sum, like banana plugs.
- The ROUTER's bidirectional A0 / A1 / B jacks behave like inputs for these gestures.
- Output-to-output and input-to-input cables carry no signal, so the panel refuses them.
- **Right-click a jack** to remove its most recent cable, a specific one (newest listed
  first), or all of them. **CLEAR** in the header removes every cable but keeps the knobs.
- Each cable's colour comes from the two jacks it connects, so it never changes when other
  cables come and go; a picked-up cable keeps its colour while you drag it.
- Hover a jack for a tooltip naming it and the gestures it supports.

## Legal

This is a fan-made, unofficial emulation for personal, non-commercial use,
built from the publicly available user manual. It is **not affiliated with,
endorsed by, or connected to** Serge Modular, Random\*Source, or Serge
Tcherepnin. *Serge* and related marks are the property of their owners; they
are used here only to describe what this software emulates.

- **Code license:** [GNU AGPL-3.0](LICENSE). The project uses the
  [JUCE framework](https://github.com/juce-framework/JUCE) under its AGPLv3
  open-source option (JUCE's bundled VST3 SDK fork is MIT-licensed). JUCE is
  not vendored in this repository; it is fetched at configure time.
- **No manufacturer assets are included or redistributed**: no manual PDF, no
  panel scans, no photographs, no firmware, no schematics. The UI is drawn
  programmatically; `docs/PANEL_SPEC.md` is a factual functional summary with
  brief cited quotations.
- The circuits' *behavior* is emulated from public documentation and
  published analyses (e.g., Gormond, Esqueda, Pöntynen & Parker's DAFx-18
  Triple Waveshaper study; Stinchcombe's VCS analysis) — functional behavior
  of 1970s circuits is not subject to copyright, and the Serge lineage has a
  long, deliberate DIY/open heritage (CGS et al.).
- If you are a rights holder and object to anything here, open an issue and
  it will be addressed promptly, including takedown if asked.

Buy the hardware if you can — nothing here replaces banana cables you can
actually touch.

## Credits

Design lineage: Serge Tcherepnin (1972–73) and Random\*Source (50th
Anniversary redesigns). Emulation: built by Claude (Anthropic) for
Mark Renker / Renky Denk Audio, August 2026. Gauntlet Loop technique:
Matt Shumer.
