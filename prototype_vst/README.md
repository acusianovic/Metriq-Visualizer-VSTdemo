# Metriq Visualizer VST Prototype

This folder is a first native-plugin prototype for turning Metriq's visual language into a live audio plugin.

## What it does today

- Builds as a JUCE audio plugin target (`VST3` + `Standalone`)
- Passes audio through unchanged
- Captures live input from the DAW/plugin host
- Computes a larger realtime feature set in the plugin process, including:
  - RMS energy
  - zero-crossing rate
  - spectral centroid / bandwidth / rolloff / flatness
  - spectral flux and onset strength
  - dominant frequency and pitch estimate
  - chroma summary, chroma entropy, spectral contrast
  - lightweight MFCC-derived traces
- Renders a plugin editor with:
  - a preset-driven 3D geometry viewport
  - orbit, zoom, glow, decay-length, and axis-range controls
  - normalization modes (`Z-Score`, `Fixed`, `Hybrid`)
  - a taller, more compact control layout
  - a live geometry trail driven by recent feature history
  - longer-lived trail rendering and expanded glow/decay ranges for visual tuning

## What it is not yet

- Not a port of the Python desktop app
- Not using the existing `librosa` pipeline
- Not yet sharing project/preset/state formats with the Python app
- Not yet using the desktop app's OpenGL renderer or export pipeline
- Not yet a full parity recreation of the desktop visualizer

That split is intentional: a DAW plugin needs a realtime-safe engine, and the current Python/Qt app is built around offline file analysis and desktop UI primitives.

## Build prerequisites

You need a local JUCE checkout.

Two supported layouts:

1. Put JUCE at `prototype_vst/externals/JUCE`
2. Or configure CMake with `-DJUCE_DIR=/absolute/path/to/JUCE`

You also need `cmake` and a working C++ toolchain.

## Example build

```bash
cd prototype_vst
./build_and_install_vst3.sh -DJUCE_DIR=/path/to/JUCE
```

That wrapper increments `VST_VERSION.txt` before configuring and installing, so every build lands as a new plugin version and helps avoid a host reusing an older prototype identity.

Current version source:

```text
prototype_vst/VST_VERSION.txt
```

On macOS, the VST3 target is automatically re-signed after JUCE writes its
`moduleinfo.json`, so the built bundle stays loadable by hosts like Ableton.

On macOS, the generated VST3 normally lands under a path like:

```text
build/MetriqVisualizerPrototype_artefacts/VST3/Metriq Visualizer Prototype 3D vX.Y.Z.vst3
```

To build and install the signed VST3 into the system plugin folder in one step:

```bash
cd prototype_vst
./build_and_install_vst3.sh
```

That target installs to `/Library/Audio/Plug-Ins/VST3`, so it may prompt for elevated permissions depending on how you run it.

The install target also removes older `Metriq Visualizer Prototype*.vst3` bundles first, so hosts see the newest version as a clean browser entry instead of reusing a stale prototype identity.

## Current architecture notes

- `src/LiveFeatureExtractor.h` owns the realtime-safe rolling analysis pipeline and snapshot history.
- That extractor now stabilizes incoming feature frames before they enter the visible history, so the UI receives steadier live data.
- `src/PluginProcessor.*` keeps audio-thread work minimal and forwards snapshots to the UI.
- `src/PluginEditor.*` renders the current 3D visualization and exposes the prototype controls, including trail glow and decay-length tuning.
- `CMakeLists.txt` reads `VST_VERSION.txt` so the built product name and bundle identifier change with each version bump.

## Why this prototype matters

This proves the hard architectural shift we need for Ableton:

- plugin-safe audio processing
- live feature extraction from host input
- host-embedded visualization
- separation between audio thread and UI thread

## Good next steps

- Add automatable plugin parameters instead of editor-only controls
- Move preset definitions into a reusable state/model layer
- Clean up trace steadiness in `Hybrid` mode so it feels more predictable across different source material
- Validate host behavior across more DAWs and plugin rescans
- Tune redraw cost and feature/update cadence under heavier sessions
