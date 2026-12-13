# CS106 Music Studio — Tone Matrix Extensions

This project retains the Stanford CS106B C++/Qt Tone Matrix and adds four related interactive demonstrations:

1. **Tone Matrix** — a step sequencer with Play/Pause, Stop, Clear Grid, master volume, tempo, top-row pitch in hertz, transpose, and the original grid-size choices.
2. **StringInstrument** — the keyboard instrument with Play/Pause, Stop/Silence, master volume, A4 concert tuning, and semitone transpose. Its plucked-string sound continues to use the Karplus–Strong algorithm.
3. **Waveform Laboratory** — a separate oscillator demonstration with sine, square, triangle, and sawtooth shapes, frequency and amplitude controls, a live waveform plot, Play, and Stop.
4. **Bouncing Balls** — a timer-driven simulation with Start/Pause/Resume, Stop, Reset, collision sound on/off, collision volume, and base collision pitch.

The waveform laboratory is deliberately separate from the Tone Matrix's plucked-string sequencer. This keeps the Stanford assignment's Karplus–Strong model intact while providing the waveform controls illustrated by the newer educational reference.

## Required environment

- Stanford CS106 support library **2025.2**
- Qt **6.12.1** Desktop MinGW 64-bit kit (the same kit used to build the Stanford Welcome application)
- MinGW **15.1.0** 64-bit compiler in the user's existing Qt installation
- Qt Multimedia component installed

The project file retains `-lmingwex`, which was needed by the user's current MinGW 15.1.0 installation during the earlier linker issue.

## Windows / Qt Creator setup

1. Extract the `ToneMatrix_Assignment` folder to a short path, for example `P:\Supervisor_MAM\SUP_Assignments\ToneMatrix_Enhanced\ToneMatrix_Assignment`.
2. Keep the Stanford CS106 2025.2 library installation that was verified by the Welcome application. Do not reinstall it if it is still working.
3. In Qt Creator, choose **File → Open File or Project** and open `Tone Matrix.pro` from the extracted source folder.
4. Select **Desktop Qt 6.12.1 MinGW 64-bit**, Debug.
5. Set the build directory outside the source folder, for example `P:\Supervisor_MAM\SUP_Assignments\ToneMatrix_Enhanced_build\Desktop_Qt_6_12_1_MinGW_64_bit_Debug`.
6. Select **Build → Run qmake**, then **Build → Clean Project**, then press **Ctrl+B**.
7. If the build succeeds, press **Ctrl+R** to launch the application.
8. Select each demo from the application menu and use **Run Tests** to run the Stanford and extension tests.

Do not place the build folder inside the source tree. The project file recursively discovers `.cpp` and `.h` files; keeping generated MOC output outside the source folder prevents generated files from being discovered and compiled twice.

## Controls

### Tone Matrix

- **Play/Pause** preserves the current instrument buffers and sequencer position while paused.
- **Stop** silences the row instruments and returns the sweep to the first column.
- **Clear Grid** turns off all cells and silences the current pattern. Space is also a clear shortcut.
- **Volume** is the output gain from 0–100%.
- **Tempo** changes the sixteenth-note step interval. The initial interval remains the Stanford default of 8,192 samples; the displayed 81 BPM is its rounded nominal tempo.
- **Top pitch (Hz)** tunes the top row while preserving the pentatonic interval ratios between rows.
- **Transpose** shifts all row pitches by semitones.
- Grid-size buttons retain the existing resize functionality.

### Keyboard instrument

Click the canvas to activate keyboard input. Use the visible letter-key layout to play notes. **A4 tuning** adjusts the concert reference from 400–480 Hz; **Transpose** shifts the full keyboard by semitones. **Play/Pause** controls the audio stream; **Stop/Silence** clears active strings and pressed-key feedback.

### Waveform Laboratory

Choose Sine, Square, Triangle, or Sawtooth. Adjust frequency (40–2,000 Hz) and amplitude (0–100%). The plot shows a fixed 10 ms signal window, so the number of visible cycles changes with frequency and the trace height changes with amplitude. Play starts continuous audio and Stop ends it.

### Bouncing Balls

Start begins the timer-driven animation. Pause stops the timer and collision audio; Resume continues the motion. Stop removes the balls; Reset creates a fresh set. Enable or disable collision sound and adjust its volume and base pitch.

## Main implementation files

- `ToneMatrix.cpp`, `ToneMatrix.h` — grid, sequencer, tempo, absolute pitch, transpose, and tests.
- `StringInstrument.cpp`, `StringInstrument.h` — original Karplus–Strong instrument plus a safe silence operation.
- `Demos/ToneMatrixGUI.cpp` — Tone Matrix controls and UI event wiring.
- `Demos/KeyboardGUI.cpp` — keyboard instrument controls and thread-safe pluck requests.
- `Demos/WaveformSynthesizer.cpp`, `.h` — waveform oscillator and focused tests.
- `Demos/WaveformLabGUI.cpp` — waveform selection, parameter controls, waveform plot, and playback.
- `Demos/BallDemoGUI.cpp`, `Ball.cpp`, `Ball.h` — timer-based ball motion, collision events, and collision audio.
- `Demos/AudioSystem.cpp`, `.h` — stream replacement and safe initial pointer state.
- `Demos/GUIConfig.h` — demo menu and test registration.

## Design and real-time considerations

- The Tone Matrix grid is protected while the audio callback reads a playback column and the GUI edits cells.
- Audio-thread controls such as output gain and oscillator parameters use atomic values.
- String buffers are retuned or cleared only after the active audio stream has been stopped.
- Keyboard plucks and ball collisions are passed to the audio callback through atomic event flags; the GUI thread does not directly mutate a string buffer while the callback is sampling it.
- Bouncing Balls uses a Qt timer instead of a blocking animation loop, so the controls remain responsive.
- The original `StringInstrument` ring-buffer algorithm remains the Karplus–Strong implementation required by the assignment.

## Validation checklist

After building on the target Windows machine:

1. Run all provided CS106 tests and confirm the StringInstrument and ToneMatrix tests pass.
2. Run the WaveformSynthesizer extension tests.
3. Verify Tone Matrix click/drag drawing, grid resizing, Play/Pause, Stop, Clear, tempo, pitch, transpose, and volume.
4. Verify all four waveform shapes and compare the frequency/amplitude changes by ear and by the displayed plot.
5. Verify keyboard note response, A4 tuning, transpose, volume, pause/resume, and Stop/Silence.
6. Verify Bouncing Balls start, pause, resume, stop, reset, and collision sound controls.
7. Capture screenshots and record the actual test output before preparing any report or supervisor demonstration.

## Build verification note

This archive was prepared and statically reviewed in a non-Windows environment. The Qt/MinGW Windows executable has **not** been built or run here. The user's machine must perform the Qt Creator build and tests. Treat the first Windows build/test output as the definitive validation and resolve any compiler or device-specific issue before presenting the project as complete.

## Revision 2.1 — interaction and presentation refinements

This revision incorporates the first Windows UI review. The StringInstrument piano keys can now be triggered by mouse click/drag as well as the labeled computer keys. The keyboard has been enlarged and its controls use explicit preferred dimensions. The Tone Matrix presets and transport controls are separated from its volume, tempo, pitch and transpose controls. The Waveform Laboratory now presents Sine, Square, Triangle and Sawtooth as four visible radio choices; its graph uses a correct fixed 10 ms time window and follows the oscillator's published phase while audio is playing. The Bouncing Balls controls have also been enlarged and grouped into accessible transport and sound-control rows.

For detailed file-level changes and manual verification steps, see `EXTENDED_FEATURE_IMPLEMENTATION_GUIDE.md` and `REVISION_2_1_CHANGELOG.md`.
