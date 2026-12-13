# Revision 2.1 — fixes after Windows UI feedback

## Reported symptoms addressed

- Keyboard piano was difficult to operate: added mouse-playable keys, click-and-drag note triggering, focus handling and more legible key/control sizing.
- Tone Matrix controls were compressed into one crowded strip: split grid presets/transport from musical controls and increased preferred dimensions.
- Waveform screen appeared to contain only Sine: replaced the closed-state combo-box presentation with four always-visible grouped radio options.
- Waveform trace did not move: published oscillator phase atomically and refreshed the oscilloscope while playing.
- Waveform display showed incorrect cycle coverage: fixed the graph's x mapping so the complete fixed 10 ms window spans the plot width.
- Low-amplitude plucked-string output was difficult to hear when mixed: applied smooth `tanh` output limiting to the keyboard, Tone Matrix and collision mix.

## Files changed

- `Demos/KeyboardGUI.cpp`
- `Demos/ToneMatrixGUI.cpp`
- `Demos/WaveformLabGUI.cpp`
- `Demos/WaveformSynthesizer.h`
- `Demos/WaveformSynthesizer.cpp`
- `Demos/BallDemoGUI.cpp`

## Files deliberately preserved

- The core Karplus–Strong method in `StringInstrument.cpp`.
- The original Stanford `Ball::move()` debugging warm-up method.
- The original Tone Matrix model tests and required class interfaces, except for existing extension methods already in this project.

## Validation status

Source-level checks are included in the preparation notes. This package has not been built with the user's Windows Qt 6.12.1 / MinGW 15.1.0 installation, so the user must run the build and test suite locally.
