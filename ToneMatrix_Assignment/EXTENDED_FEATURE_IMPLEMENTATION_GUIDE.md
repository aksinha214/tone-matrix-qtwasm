# Tone Matrix Extensions — Revision 2.1

This revision addresses the first Windows demonstration feedback: the piano can be played with either the computer keyboard or the mouse, the Tone Matrix controls are split into readable control rows, and the waveform laboratory shows all four wave choices and a moving oscilloscope trace during playback.

## Build environment

- Qt 6.12.1
- Desktop MinGW 64-bit (the same kit used for the CS106 2025.2 library)
- C++11
- Stanford CS106 library 2025.2
- Audio output through the supplied Qt `QAudioSink`-based `AudioSystem`

Open `Tone Matrix.pro` in Qt Creator. Keep the build directory outside the source tree because the project recursively discovers `.cpp` and `.h` files.

## What changed in this revision

### StringInstrument keyboard

Files: `Demos/KeyboardGUI.cpp`

- Keyboard keys are larger on screen.
- The drawn keys are mouse-playable; click-and-hold and click-drag trigger notes.
- Physical key input is normalized to uppercase key codes and protects against Qt key auto-repeat causing repeated plucks.
- The canvas requests focus when clicked, making subsequent physical-key input more reliable.
- Controls have explicit preferred sizes for volume, A4 tuning, semitone transpose, pause/play and stop/silence.
- The original `StringInstrument` Karplus–Strong algorithm is retained.
- A soft output limiter improves audibility when notes are combined without abrupt hard clipping.

### Tone Matrix

Files: `Demos/ToneMatrixGUI.cpp`

- Grid-size presets and transport controls use a separate upper control row.
- Volume, tempo, top-row pitch and transpose controls use a larger lower row.
- The application starts stopped so the Play button clearly starts the sequence.
- Click and click-drag editing remain enabled; Space clears the grid.
- Stop resets the playback position; Pause preserves it.
- The light pixel size is not changed when the grid dimension changes, keeping the GUI cell geometry consistent with the model's stored light size.
- A soft output limiter gives the low-amplitude Karplus–Strong samples a useful listening level.

### Waveform Laboratory

Files: `Demos/WaveformLabGUI.cpp`, `Demos/WaveformSynthesizer.h`, `Demos/WaveformSynthesizer.cpp`

- Four visible radio choices are provided: Sine, Square, Triangle and Sawtooth. This replaces the narrow chooser that displayed only its current selection in the closed state.
- Frequency and amplitude controls have larger preferred sizes.
- The plot uses a fixed 10 ms display window. The x-coordinate is mapped linearly across the full plot width; frequency controls the number of cycles visible in that window.
- The oscillator publishes its current phase through an atomic snapshot. A 30 ms GUI timer redraws the trace while audio is playing, so the waveform visibly moves.
- Play/Pause preserves oscillator phase; Stop resets phase to zero.
- Shape, frequency and amplitude remain live-adjustable while playing.
- A focused test checks that the published phase advances and resets.

### Bouncing Balls

Files: `Demos/BallDemoGUI.cpp`, `Ball.cpp`, `Ball.h`

- Larger transport controls: Start/Pause/Resume, Stop and Reset.
- Collision sound can be enabled or disabled.
- Collision volume and base pitch have larger controls.
- Animation remains timer-driven, so the GUI stays responsive.
- The extension uses `Ball::moveAndReportCollision()` for clamped wall collisions. The original `Ball::move()` warm-up behaviour is preserved for the Stanford debugging exercise.
- Collision plucks are mixed with a soft limiter.

## Suggested manual verification

1. Build the project with `Ctrl+B` and resolve any compiler diagnostics before running it.
2. Run the Stanford test suite. Record the actual result rather than assuming the tests pass.
3. In StringInstrument, click a white key, click a black key, then press the corresponding labeled computer keys. Confirm key highlighting and sound. Test mouse-dragging across several keys.
4. In Tone Matrix, draw a short pattern, press Play, and confirm the cyan playhead advances and the pattern produces notes. Test Pause, Play, Stop, Clear Grid, Space, each grid preset, tempo, volume and pitch controls.
5. In Waveform Laboratory, select each of the four visible shapes. Confirm the trace changes shape; press Play and confirm the trace moves. Change frequency and verify the number of cycles in the 10 ms window changes. Change amplitude and verify the trace height changes. Test Pause and Stop.
6. In Bouncing Balls, press Start, Pause, Resume, Stop and Reset. Enable/disable collision sound and test volume and base pitch.
7. Revisit each demo after switching away from it to confirm audio stops when the demo closes.

## Important validation note

The source package is prepared for the user's Windows Qt setup, but the complete Qt/MinGW application cannot be executed in this Linux file-preparation environment. A successful Windows Qt Creator build and the actual Stanford test report are still required before describing the application as fully verified.
