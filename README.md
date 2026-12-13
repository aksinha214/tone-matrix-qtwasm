# Tone Matrix Studio — Qt/C++ WebAssembly

A C++ and Qt-based musical instrument and Tone Matrix application,
compiled for Windows desktop and WebAssembly.

## Live application

https://tone-matrix-ashen.vercel.app/

## Features

- 16 x 16 Tone Matrix musical sequencer.
- Interactive piano keyboard.
- Physical keyboard and mouse piano input.
- Active-key visual highlighting.
- Karplus–Strong string synthesis.
- Adjustable tuning, transpose and volume.
- Waveform Laboratory.
- Bouncing Balls audio demonstration.

## Project structure

- `ToneMatrix_Assignment/`: Main C++ application source.
- `CS106/Library/`: Supporting Stanford C++ library.
- `CMakeLists.txt`: Root CMake configuration.
- `web-deployment/`: Prebuilt WebAssembly Release application.

## Development environment

The WebAssembly build was prepared using:

- Windows 11
- Qt 6.12.1
- Emscripten 5.0.5
- CMake
- Qt Creator
- C++17

Open the root `CMakeLists.txt` in Qt Creator and select the
appropriate WebAssembly kit to configure the application.

## Web deployment

The `web-deployment` directory contains the generated Release
WebAssembly files and Vercel configuration.

The WebAssembly binary is a prebuilt application. Changes to
the C++ source require rebuilding the application before
updating the web deployment.

## Notes

The CS106 support library retains its original source files
and notices. Check the applicable redistribution permissions
before making the repository public.