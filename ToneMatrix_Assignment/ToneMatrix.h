#pragma once

#include "Demos/Sample.h"
#include "StringInstrument.h"
#include "GUI/SimpleTest.h"
#include <atomic>
#include <mutex>

/* Type that maintains a Tone Matrix, reacts to mouse movement, draws its
 * lights, and produces the audio sequence represented by those lights.
 */
class ToneMatrix {
public:
    ToneMatrix(int gridSize, int lightSize);
    ~ToneMatrix();

    void mousePressed(int mouseX, int mouseY);
    void mouseDragged(int mouseX, int mouseY);
    void draw() const;
    Sample nextSample();
    void resize(int newGridSize);

    /* Extension controls. These are called while audio is stopped. */
    void clearGrid();
    void resetPlayback();
    void setTempoBpm(int beatsPerMinute);
    void setBaseFrequency(double hertz);
    void setTransposeSemitones(int semitones);
    int currentColumn() const;

private:
    int _gridSize;
    int _lightSize;
    bool* _grid = nullptr;
    StringInstrument* _instruments = nullptr;
    bool _dragValue = false;
    int _currentColumn = 0;
    std::atomic<int> _visibleColumn{0};
    int _samplesUntilNextColumn = 0;
    int _samplesPerStep = 8192;       // Preserve the Stanford assignment default.
    int _transposeSemitones = 0;
    double _baseFrequencyHz = 0.0;
    mutable std::mutex _gridMutex;  // Protects grid edits from the audio callback.

    ALLOW_TEST_ACCESS();
};
