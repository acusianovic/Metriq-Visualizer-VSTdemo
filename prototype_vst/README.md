# Metriq Visualizer VST Prototype

This folder is a first native-plugin prototype for turning Metriq's visual language into a live audio plugin.

## What it does today

- Builds as a JUCE audio plugin target (`VST3` + `Standalone`)
- Passes audio through unchanged
- Captures live input from the DAW/plugin host
- Computes a few lightweight streaming features:
  - RMS energy
  - spectral centroid
  - dominant-bin estimate
- Renders a plugin editor with:
  - scrolling waveform
  - energy history
  - live status cards

## What it is not yet

- Not a port of the Python desktop app
- Not using the existing `librosa` pipeline
- Not yet reproducing the 3D point-cloud renderer
- Not yet tested in Ableton from this repo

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
cmake -B build -S . -DJUCE_DIR=/path/to/JUCE
cmake --build build --config Release
```

On macOS, the VST3 target is automatically re-signed after JUCE writes its
`moduleinfo.json`, so the built bundle stays loadable by hosts like Ableton.

On macOS, the generated VST3 normally lands under a path like:

```text
build/MetriqVisualizerPrototype_artefacts/Release/VST3/Metriq Visualizer Prototype.vst3
```

To build and install the signed VST3 into the system plugin folder in one step:

```bash
cd prototype_vst
cmake --build build --config Release --target install_vst3
```

That target installs to `/Library/Audio/Plug-Ins/VST3`, so it may prompt for elevated permissions depending on how you run it.

## Why this prototype matters

This proves the hard architectural shift we need for Ableton:

- plugin-safe audio processing
- live feature extraction from host input
- host-embedded visualization
- separation between audio thread and UI thread

## Good next steps

- Add user parameters for mapping and sensitivity
- Replace the simple bars with a geometry renderer
- Add a preset/state layer compatible with plugin automation
- Validate in Ableton Live and tune redraw/performance
