# Metriq Visualizer VST Prototype

This folder is a first native-plugin prototype for turning Metriq's visual language into a live audio plugin.


https://github.com/user-attachments/assets/7dcba35a-e747-4fc1-8708-87bc778e79bc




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
  - derived organic signals for envelope, transient energy, spectral motion, tonal stability, texture density, and low/high balance
- Renders a plugin editor with:
  - a preset-driven 3D geometry viewport
  - host-automatable macro controls for Motion, Life, Bloom, Depth, and Reactivity
  - orbit, zoom, glow, decay-length, curve, FFT, and axis-range controls
  - normalization modes (`Z-Score`, `Fixed`, `Hybrid`)
  - default-visible frame modes (`Axes`, `Ghost Cube`, `Compass`, `Off`) for choosing between analytic reference and cleaner performer visuals
  - a Simple/Advanced UI split for performer controls and detailed tuning
  - always-visible Autoscale/Forget Bounds controls for fast axis framing
  - hover tooltips for presets and parameters
  - a live geometry trail driven by recent feature history
  - longer-lived trail rendering and expanded glow/decay ranges for visual tuning
  - built-in creative presets, including Organic Bloom, Neural Ribbon, Spectral Garden, Pulse Sculpture, Deep Orbit, and Minimal Trace

## What it is not yet

- Not a port of the Python desktop app
- Not using the existing `librosa` pipeline
- Not yet sharing project/preset/state formats with the Python app
- Not yet using the desktop app's OpenGL renderer or export pipeline
- Not yet a full parity recreation of the desktop visualizer
- Not yet importing or exporting desktop `.mvpreset` files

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

## Prebuilt macOS VST3

The `dist/` folder includes a zipped macOS VST3 build for quick testing:

- `dist/Metriq Visualizer Prototype 3D v0.2.32-macOS.vst3.zip`

Unzip it and copy the `.vst3` bundle into `~/Library/Audio/Plug-Ins/VST3` or `/Library/Audio/Plug-Ins/VST3`, then rescan plugins in your DAW. This binary is ad-hoc signed but not Apple Developer ID notarized, so some Macs or hosts may require manual security approval before loading it.

## Current architecture notes

- `src/LiveFeatureExtractor.h` owns the realtime-safe rolling analysis pipeline and snapshot history.
- That extractor stabilizes incoming feature frames before they enter the visible history, and publishes both raw audio descriptors and derived organic controls.
- `src/PluginProcessor.*` keeps audio-thread work minimal, owns the `AudioProcessorValueTreeState`, and persists/restores plugin state for DAW sessions.
- `src/PluginEditor.*` renders the current 3D visualization, attaches controls to plugin parameters, and exposes the Simple/Advanced control layout.
- The editor adaptively lowers trail point count, curve subdivision density, and redraw pressure when FFT, Curve, or Motion settings are high.
- Trail hue, saturation, brightness, halo, and point size are latched per analyzer frame when the leading edge is generated, so older trail segments keep the visual identity they had when they were created while new nodes can keep changing artistically with the music.
- Node color uses a wideband synesthetic palette across red, orange, yellow, green, cyan, blue, violet, and magenta rather than a narrow plasma ramp.
- `CMakeLists.txt` reads `VST_VERSION.txt` so the built product name and bundle identifier change with each version bump.

## Preset guide

Each preset maps recent audio-analysis history into X/Y/Z position, color, and point size. Axes are labeled in the viewport with their role plus `X`, `Y`, or `Z`, which is important when manually scaling the grid.

- `Organic Bloom`: emphasizes tonal center, loudness bloom, and transient lift. Good for full mixes and melodic material where you want a breathing, flower-like trail.
- `Neural Ribbon`: emphasizes spectral motion, MFCC timbre movement, and texture density. Good for evolving synths, vocals, and complex sound-design layers.
- `Spectral Garden`: balances low/high energy, tonal stability, and brightness. Good for seeing whether a source is bass-heavy, bright, stable, or harmonically diffuse.
- `Pulse Sculpture`: prioritizes onset/transient energy, envelope, and bandwidth. Good for drums, percussion, rhythmic edits, and sidechain-heavy material.
- `Deep Orbit`: blends pitch/chroma orbit, spectral contrast, and bandwidth depth. Good for bass, drones, and wide mixes where slow spectral mass should be visible.
- `Minimal Trace`: uses pitch, envelope, spectral motion, and centroid with a restrained mapping. Good when the display needs to stay readable or CPU use needs to stay low.
- `Pitch / Timbre / Motion`: legacy-style mapping for pitch class, MFCC timbre, and onset/flux movement.
- `Rhythm / Brightness / Texture`: legacy-style mapping for attack, centroid brightness, and flatness/contrast texture.
- `Audio PCA-ish`: legacy-style mapping using MFCC axes and chroma entropy as a lightweight perceptual projection.
- `Spectral Orbit`: legacy-style mapping for pitch, contrast, bandwidth, and flux.

## Settings guide

- `Visual Preset`: selects the feature mapping used for X/Y/Z/color/size.
- `Normalize Mode`: `Z-Score` adapts to the recent signal, `Fixed` uses analytic ranges, and `Hybrid` blends both for steadier results across different material.
- `Frame`: changes the 3D reference overlay. `Axes` shows the full grid, labels, and ticks; `Ghost Cube` keeps a subtle colored perspective frame; `Compass` shows a small rotating XYZ orientation widget; `Off` hides the reference frame.
- `Zoom`: changes camera scale without changing the analytic mapping.
- `Motion`: increases smoothing, curve continuity, and slew limiting. Very high values are automatically budgeted to avoid runaway curve cost.
- `Life`: controls trail persistence, low-signal retention, and comet length. Higher values keep more history visible.
- `Bloom`: increases point/line glow, head halo, and highlight intensity. The bottom end is intentionally quiet; raise it when you want the trail to flare.
- `Depth`: changes camera perspective, cube spread, and perceived 3D depth.
- `Reactivity`: scales how strongly mapped features fill the grid. The mapping is normalized by feature weights so most presets use the grid more consistently before manual axis scaling.
- Node color and size: color combines the preset mapping with spectral motion, texture density, tonal stability, and low/high balance. Point size is driven primarily by RMS/loudness, with transient energy and the preset size mapping adding shape. Louder moments should now create noticeably larger nodes.
- `FFT`: controls frequency resolution. Higher FFT sizes improve low-frequency/pitch detail but cost more CPU and respond more slowly.
- `Orbit`: controls automatic camera rotation speed.
- `Curve`: controls path smoothing and Catmull-Rom subdivision. High values are adaptively capped under load.
- `Glow`: fine-tunes line and point glow intensity. Low values are now restrained for cleaner analytic viewing.
- `Decay`: fine-tunes how quickly older trail points fade.
- `X/Y/Z min/max`: manually scales each axis. This remains the most direct way to frame a visualization for a specific source, especially for extreme dynamics or narrow-band material.
- `Autoscale XYZ`: sets X/Y/Z min/max to the smallest and largest mapped values observed since the last reset, with a small pad. Let the preset run for a representative passage, then press this to quickly fill the grid.
- `Forget Bounds`: clears the remembered autoscale min/max history. Press this after changing presets, changing normalization, or moving to a different source so old bounds do not affect the next autoscale.
- Hover over presets, sliders, selectors, or axis buttons to see what the control does and how the selected preset maps audio features.

## Why this prototype matters

This proves the hard architectural shift we need for Ableton:

- plugin-safe audio processing
- live feature extraction from host input
- host-embedded visualization
- separation between audio thread and UI thread

## Good next steps

- Validate host automation recording/playback across Ableton, Logic, Reaper, and FL Studio
- Move mapping preset definitions into a reusable state/model header once the creative set settles
- Add DAW-facing parameter labels/ranges for more polished host automation lanes
- Validate host behavior across more DAWs and plugin rescans
- Tune redraw cost and feature/update cadence under heavier sessions
