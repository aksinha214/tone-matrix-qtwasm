#include "ToneMatrix.h"
#include "Demos/DrawRectangle.h"
#include "Demos/AudioSystem.h"
#include <cmath>
#include <algorithm>
using namespace std;

/* Color of a light that is off and that is on. */
const Color kLightOffColor( 64,  64,  64);
const Color kLightOnColor (250, 250, 100);

/* Given a row index, returns the frequency of the note played by the
 * instrument at that index.
 *
 * For those of you who are musically inclined: the base frequency is
 * chosen to be a low C. The remaining notes are then repeated major
 * pentatonic scales stacked on top. To see why, note that one half step
 * corresponds to multiplying the frequency by the twelfth root of two.
 * Therefore, multiplying a frequency by pow(2, n / 12.0) corresponds
 * to taking the note n half-steps above the base frequency.
 *
 * Feel free to tinker and tweak these frequencies as an extension.
 * However, don't modify them when working on the base assignment;
 * our test cases make some assumptions based on how they work.
 */
double frequencyForRow(int rowIndex) {
    if (rowIndex < 0) error("Invalid row index: " + to_string(rowIndex));

    /* Pentatonic note offsets from the base note, in number of
     * half steps. Each row lowers the frequency, so we count
     * down by the number of half steps.
     */
    const int kPentatonicSteps[] = {
        0, -3, -5, -8, -10
    };

    /* High C. */
    const double kBaseFrequency = 220 * pow(2, (30.0 + 9.0) / 12.0);

    /* Convert offset to how many octaves down to shift. */
    int octave = rowIndex / 5;

    /* Determine how many half steps we need to shift down. */
    int halfSteps = (-(12 * octave) + kPentatonicSteps[rowIndex % 5]);

    /* Each half step corresponds to scaling the frequency by the twelfth root of
     * two. Therefore, taking a bunch of half steps down is equivalent to
     * multiplying by some power of the twelfth root of two.
     */
    return kBaseFrequency * pow(2.0, halfSteps / 12.0);
}

ToneMatrix::ToneMatrix(int gridSize, int lightSize) {
    // Keep the dimensions because mouse handling and drawing both use them.
    _gridSize = gridSize;
    _lightSize = lightSize;

    // Allocate one boolean for every light in the square grid.
    _grid = new bool[_gridSize * _gridSize];

    // Allocate one string instrument for each row of the matrix.
    _instruments = new StringInstrument[_gridSize];

    // Every light should be off when a new Tone Matrix is created.
    for (int i = 0; i < _gridSize * _gridSize; i++) {
        _grid[i] = false;
    }

    // Store the original top-row pitch so the new tuning control can scale
    // the entire pentatonic row set without changing its relative intervals.
    _baseFrequencyHz = frequencyForRow(0);

    // Tune each row's instrument to the note assigned to that row.
    for (int row = 0; row < _gridSize; row++) {
        _instruments[row] = StringInstrument(frequencyForRow(row));
    }

    // The first mouse drag should paint the same state chosen by the first click.
    _dragValue = false;

    // Start the audio sweep at the leftmost column on the first sample request.
    _currentColumn = 0;
    _visibleColumn.store(0);
    _samplesUntilNextColumn = 0;
}

ToneMatrix::~ToneMatrix() {
    // Free the dynamically allocated light grid.
    delete[] _grid;

    // Free every instrument and its own waveform array.
    delete[] _instruments;
}

void ToneMatrix::mousePressed(int mouseX, int mouseY) {
    lock_guard<mutex> lock(_gridMutex);
    // Convert the mouse's pixel position into a row and a column.
    int row = mouseY / _lightSize;
    int col = mouseX / _lightSize;

    // Find the matching position in the one-dimensional row-major array.
    int index = row * _gridSize + col;

    // A normal click switches the selected light from on to off, or off to on.
    _grid[index] = !_grid[index];

    // Save the new state so dragging paints other lights the same way.
    _dragValue = _grid[index];
}

void ToneMatrix::mouseDragged(int mouseX, int mouseY) {
    lock_guard<mutex> lock(_gridMutex);
    // Convert the new mouse position into its grid coordinates.
    int row = mouseY / _lightSize;
    int col = mouseX / _lightSize;

    // Use the same row-major mapping as mousePressed().
    int index = row * _gridSize + col;

    // Keep the light equal to the state chosen by the most recent mouse press.
    _grid[index] = _dragValue;
}

void ToneMatrix::draw() const {
    lock_guard<mutex> lock(_gridMutex);
    // Visit every row so that every light is drawn exactly once.
    for (int row = 0; row < _gridSize; row++) {
        // Visit every column in the current row.
        for (int col = 0; col < _gridSize; col++) {
            // Convert this row and column into its position in the flat array.
            int index = row * _gridSize + col;

            // Work out the pixel rectangle occupied by this light.
            Rectangle light;
            light.x = col * _lightSize;
            light.y = row * _lightSize;
            light.width = _lightSize;
            light.height = _lightSize;

            // Pick the color that matches the light's current on/off state.
            Color color = _grid[index] ? kLightOnColor : kLightOffColor;

            // Ask the drawing system to paint this light on the screen.
            drawRectangle(light, color);
        }
    }
}

Sample ToneMatrix::nextSample() {
    // A zero counter means a new column should be played on this sample request.
    if (_samplesUntilNextColumn == 0) {
        // Mouse edits can arrive while audio is being generated, so take a short
        // snapshot of this column under the grid mutex before plucking strings.
        {
            lock_guard<mutex> lock(_gridMutex);
            for (int row = 0; row < _gridSize; row++) {
                int index = row * _gridSize + _currentColumn;
                if (_grid[index]) {
                    _instruments[row].pluck();
                }
            }
        }

        // Publish the column that was just triggered so the GUI can outline it.
        _visibleColumn.store(_currentColumn);

        // Move the sweep one column to the right, returning to zero after the last.
        _currentColumn = (_currentColumn + 1) % _gridSize;

        // Wait 8,191 more calls; together with this call, steps are 8,192 samples apart.
        _samplesUntilNextColumn = _samplesPerStep - 1;
    } else {
        // One sample has passed, so reduce the time remaining before the next step.
        _samplesUntilNextColumn--;
    }

    // Mix the current sample from every row into one value for the speakers.
    double mixedSample = 0.0;
    for (int row = 0; row < _gridSize; row++) {
        mixedSample += _instruments[row].nextSample();
    }

    // Return the combined sound sample to the audio system.
    return mixedSample;
}

void ToneMatrix::resize(int newGridSize) {
    lock_guard<mutex> lock(_gridMutex);
    // A Tone Matrix cannot have zero rows or a negative number of rows.
    if (newGridSize <= 0) {
        error("ToneMatrix size must be positive.");
    }

    // Keep the rows that fit in both the old and the new matrix.
    int rowsToKeep = (_gridSize < newGridSize) ? _gridSize : newGridSize;

    // Make a fresh instrument array with one instrument for every new row.
    StringInstrument* resizedInstruments = new StringInstrument[newGridSize];

    // Copy existing instruments so their current sounds are not lost.
    for (int row = 0; row < rowsToKeep; row++) {
        resizedInstruments[row] = _instruments[row];
    }

    // Give any added rows the frequency that belongs to their row number.
    for (int row = rowsToKeep; row < newGridSize; row++) {
        double tuningRatio = _baseFrequencyHz / frequencyForRow(0);
        double transposition = pow(2.0, _transposeSemitones / 12.0);
        resizedInstruments[row] = StringInstrument(frequencyForRow(row) * tuningRatio * transposition);
    }

    // Prepare a new grid; all new cells start in the off position.
    bool* resizedGrid = new bool[newGridSize * newGridSize];
    for (int i = 0; i < newGridSize * newGridSize; i++) {
        resizedGrid[i] = false;
    }

    // Copy the overlapping top-left part of the old grid into the new grid.
    for (int row = 0; row < rowsToKeep; row++) {
        for (int col = 0; col < rowsToKeep; col++) {
            int oldIndex = row * _gridSize + col;
            int newIndex = row * newGridSize + col;
            resizedGrid[newIndex] = _grid[oldIndex];
        }
    }

    // Release the old arrays after their contents have been copied.
    delete[] _grid;
    delete[] _instruments;

    // Make the Tone Matrix point at the newly allocated arrays.
    _grid = resizedGrid;
    _instruments = resizedInstruments;

    // Store the new dimension; the size of each individual light stays the same.
    _gridSize = newGridSize;

    // Restart playback from the leftmost column using a fresh timing interval.
    _currentColumn = 0;
    _visibleColumn.store(0);
    _samplesUntilNextColumn = 0;
}

void ToneMatrix::clearGrid() {
    lock_guard<mutex> lock(_gridMutex);
    for (int i = 0; i < _gridSize * _gridSize; i++) {
        _grid[i] = false;
    }
}

void ToneMatrix::resetPlayback() {
    _currentColumn = 0;
    _visibleColumn.store(0);
    _samplesUntilNextColumn = 0;
    for (int row = 0; row < _gridSize; row++) {
        _instruments[row].silence();
    }
}

void ToneMatrix::setTempoBpm(int beatsPerMinute) {
    if (beatsPerMinute < 40 || beatsPerMinute > 240) {
        error("ToneMatrix tempo must be between 40 and 240 BPM.");
    }

    /* Each column is a sixteenth-note step: four columns per beat. */
    double samplesPerStep = AudioSystem::sampleRate() * 60.0 /
                            (static_cast<double>(beatsPerMinute) * 4.0);
    _samplesPerStep = max(1, static_cast<int>(round(samplesPerStep)));
    _samplesUntilNextColumn = 0;
}

void ToneMatrix::setBaseFrequency(double hertz) {
    if (!std::isfinite(hertz) || hertz < 100.0 || hertz > 3000.0) {
        error("ToneMatrix top-row frequency must be between 100 and 3000 Hz.");
    }

    _baseFrequencyHz = hertz;
    double tuningRatio = _baseFrequencyHz / frequencyForRow(0);
    double transposition = pow(2.0, _transposeSemitones / 12.0);

    /* This method is called with the audio callback stopped. Rebuild each
     * row at the new absolute tuning while preserving the pentatonic intervals.
     */
    for (int row = 0; row < _gridSize; row++) {
        _instruments[row] = StringInstrument(frequencyForRow(row) * tuningRatio * transposition);
    }
    _samplesUntilNextColumn = 0;
}

void ToneMatrix::setTransposeSemitones(int semitones) {
    if (semitones < -24 || semitones > 24) {
        error("ToneMatrix transpose must be between -24 and +24 semitones.");
    }

    _transposeSemitones = semitones;
    double tuningRatio = _baseFrequencyHz / frequencyForRow(0);
    double multiplier = tuningRatio * pow(2.0, semitones / 12.0);

    /* Rebuild each row's string at its transposed pitch. Call only while the
     * audio callback is stopped, because StringInstrument owns mutable buffers.
     */
    for (int row = 0; row < _gridSize; row++) {
        _instruments[row] = StringInstrument(frequencyForRow(row) * multiplier);
    }
    _samplesUntilNextColumn = 0;
}

int ToneMatrix::currentColumn() const {
    return _visibleColumn.load();
}

/* * * * * Test Cases Below This Point * * * * */
#include "GUI/SimpleTest.h"
#include "Demos/AudioSystem.h"
#include "GUI/TextUtils.h"

PROVIDED_TEST("Milestone 1: ToneMatrix constructor stores the light dimensions.") {
    /* Other tests may have changed the sample rate. This is necessary to ensure that
     * the sample rate is set to a value large enough for all StringInstruments can
     * behave correctly.
     */
    AudioSystem::setSampleRate(44100);

    ToneMatrix matrix1(16, 137);
    EXPECT_EQUAL(matrix1._gridSize, 16);
    EXPECT_EQUAL(matrix1._lightSize, 137);

    ToneMatrix matrix2(5, 106);
    EXPECT_EQUAL(matrix2._gridSize, 5);
    EXPECT_EQUAL(matrix2._lightSize, 106);
}

PROVIDED_TEST("Milestone 1: ToneMatrix constructor sets instrument frequencies.") {
    AudioSystem::setSampleRate(44100);

    ToneMatrix matrix(16, 137);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);

    /* Check that the frequencies are right by computing what they should be and comparing
     * against the expected value.
     */
    for (int i = 0; i < 16; i++) {
        EXPECT_EQUAL(matrix._instruments[i]._length, AudioSystem::sampleRate() / frequencyForRow(i));
    }
}

PROVIDED_TEST("Milestone 1: ToneMatrix constructor initializes lights to off.") {
    AudioSystem::setSampleRate(44100);

    ToneMatrix matrix(13, 137);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);

    for (int i = 0; i < 13 * 13; i++) {
        EXPECT_EQUAL(matrix._grid[i], false);
    }
}

PROVIDED_TEST("Milestone 1: mousePressed toggles the light at row 0, col 0.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(14, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_EQUAL(matrix._gridSize, 14);

    /* Light should be off. */
    EXPECT_EQUAL(matrix._grid[0], false);

    /* Pressing at position (1, 1) presses the upper-left corner. It's off, so
     * this should turn it on.
     */
    matrix.mousePressed(1, 1);
    EXPECT_EQUAL(matrix._grid[0], true);

    /* Make sure that every other light is still off. */
    for (int row = 0; row < 14; row++) {
        for (int col = 0; col < 14; col++) {
            /* Skip (0, 0) */
            if (row != 0 || col != 0) {
                EXPECT_EQUAL(matrix._grid[14 * row + col], false);
            }
        }
    }

    /* Do this again, which should turn the light back off. */
    matrix.mousePressed(1, 1);
    EXPECT_EQUAL(matrix._grid[0], false);

    /* Make sure that every other light is still off. */
    for (int row = 0; row < 14; row++) {
        for (int col = 0; col < 14; col++) {
            /* Skip (0, 0) */
            if (row != 0 || col != 0) {
                EXPECT_EQUAL(matrix._grid[14 * row + col], false);
            }
        }
    }
}

PROVIDED_TEST("Milestone 1: mousePressed toggles the light at row 9, col 6.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(10, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);

    const int rowIndex = 9;
    const int colIndex = 6;
    const int lightIndex = 10 * rowIndex + colIndex;

    /* Dead center inside the light. */
    const int lightX = 1 + 2 * colIndex;
    const int lightY = 1 + 2 * rowIndex;

    /* Light should be off. */
    EXPECT_EQUAL(matrix._grid[lightIndex], false);

    /* Pressing at position (lightX, lightY) presses the light. It's off, so
     * this should turn it on.
     */
    matrix.mousePressed(lightX, lightY);
    EXPECT_EQUAL(matrix._grid[lightIndex], true);

    /* Make sure that every other light is still off. */
    for (int row = 0; row < 10; row++) {
        for (int col = 0; col < 10; col++) {
            /* Skip (rowIndex, colIndex) */
            if (row != rowIndex || col != colIndex) {
                EXPECT_EQUAL(matrix._grid[10 * row + col], false);
            }
        }
    }

    /* Do this again, which should turn the light back off. */
    matrix.mousePressed(lightX, lightY);
    EXPECT_EQUAL(matrix._grid[lightIndex], false);

    /* Make sure that every other light is still off. */
    for (int row = 0; row < 10; row++) {
        for (int col = 0; col < 10; col++) {
            /* Skip (rowIndex, colIndex) */
            if (row != rowIndex || col != colIndex) {
                EXPECT_EQUAL(matrix._grid[10 * row + col], false);
            }
        }
    }
}

PROVIDED_TEST("Milestone 1: mousePressed works across the top row.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);

    /* Turn all the lights in the top row on. */
    for (int col = 0; col < 16; col++) {
        /* This is the light at index 0 * 16 + col = col within the grid. */
        const int index = col;

        /* This light should be off. */
        EXPECT_EQUAL(matrix._grid[index], false);

        /* Press at x = 2*col + 1, y = 1 to press the light. */
        matrix.mousePressed(2 * col + 1, 1);
        EXPECT_EQUAL(matrix._grid[index], true);
    }

    /* Make sure everything in the top row is still turned on. */
    for (int col = 0; col < 16; col++) {
        EXPECT_EQUAL(matrix._grid[col], true);
    }

    /* Make sure everything not in row 0 is turned off. */
    for (int row = 1; row < 16; row++) {
        for (int col = 0; col < 16; col++) {
            EXPECT_EQUAL(matrix._grid[16 * row + col], false);
        }
    }

    /* Turn all the lights in the top row back off. */
    for (int col = 0; col < 16; col++) {
        /* This is the light at index 0 * 16 + col = col within the grid. */
        const int index = col;

        /* This light should be on. */
        EXPECT_EQUAL(matrix._grid[index], true);

        /* Press at x = 2*col + 1, y = 1 to press the light. */
        matrix.mousePressed(2 * col + 1, 1);
        EXPECT_EQUAL(matrix._grid[index], false);
    }

    /* Make sure all lights are off. */
    for (int row = 0; row < 16; row++) {
        for (int col = 0; col < 16; col++) {
            EXPECT_EQUAL(matrix._grid[16 * row + col], false);
        }
    }
}

PROVIDED_TEST("Milestone 1: mousePressed works across the leftmost column.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);

    /* Turn all the lights in the leftmost column on. */
    for (int row = 0; row < 16; row++) {
        /* This is the light at index 16 * row + col = 16 * row within the grid. */
        const int index = 16 * row;

        /* This light should be off. */
        EXPECT_EQUAL(matrix._grid[index], false);

        /* Press at x = 1, y = 2*row + 1 to press the light. */
        matrix.mousePressed(1, 2 * row + 1);
        EXPECT_EQUAL(matrix._grid[index], true);
    }

    /* Make sure everything in the leftmost column is still turned on. */
    for (int row = 0; row < 16; row++) {
        EXPECT_EQUAL(matrix._grid[16 * row], true);
    }

    /* Make sure everything not in col 0 is turned off. */
    for (int row = 0; row < 16; row++) {
        for (int col = 1; col < 16; col++) {
            EXPECT_EQUAL(matrix._grid[16 * row + col], false);
        }
    }

    /* Turn all the lights in the leftmost column back off. */
    for (int row = 0; row < 16; row++) {
        /* This is the light at index 16 * row + col = 16 * row within the grid. */
        const int index = 16 * row;

        /* This light should be on. */
        EXPECT_EQUAL(matrix._grid[index], true);

        /* Press at x = 1, y = 2*row + 1 to press the light. */
        matrix.mousePressed(1, 2 * row + 1);
        EXPECT_EQUAL(matrix._grid[index], false);
    }

    /* Make sure all lights are off. */
    for (int row = 0; row < 16; row++) {
        for (int col = 0; col < 16; col++) {
            EXPECT_EQUAL(matrix._grid[16 * row + col], false);
        }
    }
}

PROVIDED_TEST("Milestone 2: mouseDragged turns on all lights in the top row.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);

    /* Press the mouse at (1, 1) to turn on the top-left light. */
    EXPECT_EQUAL(matrix._grid[0], false);
    matrix.mousePressed(1, 1);
    EXPECT_EQUAL(matrix._grid[0], true);

    /* Drag the mouse to (3, 1) to turn on the light at row 0, column 1. */
    EXPECT_EQUAL(matrix._grid[1], false);
    matrix.mouseDragged(3, 1);
    EXPECT_EQUAL(matrix._grid[1], true);

    /* Drag the mouse back to (1, 1). This should not have any effect because
     * the light is already on.
     */
    EXPECT_EQUAL(matrix._grid[0], true);
    matrix.mouseDragged(1, 1);
    EXPECT_EQUAL(matrix._grid[0], true);

    /* Drag the mouse back to (3, 1). This should not have any effect because
     * the light is already on.
     */
    EXPECT_EQUAL(matrix._grid[1], true);
    matrix.mouseDragged(3, 1);
    EXPECT_EQUAL(matrix._grid[1], true);

    /* Drag the mouse across the rest of the top row to turn on all lights. */
    for (int col = 2; col < 16; col++) {
        /* This is the light at index 0 * 16 + col = col within the grid. */
        const int index = col;

        /* This light should be off. */
        EXPECT_EQUAL(matrix._grid[index], false);

        /* Press at x = 2*col + 1, y = 1 to press the light. */
        matrix.mouseDragged(2 * col + 1, 1);
        EXPECT_EQUAL(matrix._grid[index], true);
    }

    /* Make sure everything in the top row is still turned on. */
    for (int col = 0; col < 16; col++) {
        EXPECT_EQUAL(matrix._grid[col], true);
    }

    /* Make sure everything not in row 0 is turned off. */
    for (int row = 1; row < 16; row++) {
        for (int col = 0; col < 16; col++) {
            EXPECT_EQUAL(matrix._grid[16 * row + col], false);
        }
    }

    /* Turn all the lights in the top row back off. Begin by pressing the
     * mouse at row 0, column 15.
     */
    EXPECT_EQUAL(matrix._grid[15], true);
    matrix.mousePressed(2 * 15 + 1, 1);
    EXPECT_EQUAL(matrix._grid[15], false);

    /* Drag the mouse to row 0, column 14, to turn that light off. */
    EXPECT_EQUAL(matrix._grid[14], true);
    matrix.mouseDragged(2 * 14 + 1, 1);
    EXPECT_EQUAL(matrix._grid[14], false);

    /* Drag the mouse back to row 0, column 15, which should have no
     * effect because the light is already off.
     */
    EXPECT_EQUAL(matrix._grid[15], false);
    matrix.mouseDragged(2 * 15 + 1, 1);
    EXPECT_EQUAL(matrix._grid[15], false);

    /* Drag the mouse back to row 0, column 14, which should have no
     * effect because the light is already off.
     */
    EXPECT_EQUAL(matrix._grid[14], false);
    matrix.mouseDragged(2 * 14 + 1, 1);
    EXPECT_EQUAL(matrix._grid[14], false);

    /* Now drag from right to left back across the row to turn all the
     * lights off.
     */
    for (int col = 13; col >= 0; col--) {
        /* This is the light at index 0 * 16 + col = col within the grid. */
        const int index = col;

        /* This light should be on. */
        EXPECT_EQUAL(matrix._grid[index], true);

        /* Press at x = 2*col + 1, y = 1 to press the light. */
        matrix.mousePressed(2 * col + 1, 1);
        EXPECT_EQUAL(matrix._grid[index], false);
    }

    /* Make sure all lights are off. */
    for (int row = 0; row < 16; row++) {
        for (int col = 0; col < 16; col++) {
            EXPECT_EQUAL(matrix._grid[16 * row + col], false);
        }
    }
}

#include "set.h"
#include "Demos/RectangleCatcher.h"
#include "GUI/TextUtils.h"

PROVIDED_TEST("Milestone 3: Draws a grid where all lights are off.") {
    AudioSystem::setSampleRate(44100);

    /* Each cell has size 137 * 137 */
    const int lightSize = 137;
    ToneMatrix matrix(16, lightSize);

    EXPECT_NOT_EQUAL(matrix._grid, nullptr);

    /* RectangleCatcher is a type that captures all rectangles drawn by
     * drawRectangle rather than rendering them to the screen. We'll use
     * this to determine which rectangles are drawn.
     */
    RectangleCatcher catcher;
    matrix.draw();

    /* Scan the rectangles. Confirm that...
     *
     * 1. We didn't get any duplicates.
     * 2. Every rectangle's coordinates are a multiple of lightSize.
     * 3. Every rectangle upper-corner is within the box [0, 0] x [lightSize * 15, lightSize * 15].
     * 4. Every rectangle has width and height equal to lightSize.
     * 5. Every light is given the OFF color.
     */
    Set<DrawnRectangle> drawn;
    for (int i = 0; i < catcher.numDrawn(); i++) {
        /* Check for duplicates. */
        if (drawn.contains(catcher[i])) {
            SHOW_ERROR(format("Duplicate rectangle drawn: %s", catcher[i]));
        }
        drawn += catcher[i];

        /* Check that x and y coordinates are multiples of the light size. */
        auto rectangle = catcher[i].rectangle;
        EXPECT_EQUAL(rectangle.x % lightSize, 0);
        EXPECT_EQUAL(rectangle.y % lightSize, 0);

        /* Check that everything is within the appropriate bounding box. */
        EXPECT_GREATER_THAN_OR_EQUAL_TO(rectangle.x, 0);
        EXPECT_GREATER_THAN_OR_EQUAL_TO(rectangle.y, 0);
        EXPECT_LESS_THAN(rectangle.x, 16 * lightSize);
        EXPECT_LESS_THAN(rectangle.y, 16 * lightSize);

        /* Check the width and height of the rectangles. */
        EXPECT_EQUAL(rectangle.width,  lightSize);
        EXPECT_EQUAL(rectangle.height, lightSize);

        /* Make sure the light is off. */
        auto color = catcher[i].color;
        EXPECT_EQUAL(color, kLightOffColor);
    }

    /* If there are 256 total rectangles, the above constraints ensure that
     * every possible rectangle has been drawn and they've all been drawn
     * once.
     */
    EXPECT_EQUAL(catcher.numDrawn(), 16 * 16);
}

PROVIDED_TEST("Milestone 3: Draws a grid where all lights are on.") {
    AudioSystem::setSampleRate(44100);

    /* Each cell has size 137 * 137 */
    const int lightSize = 137;
    ToneMatrix matrix(16, lightSize);

    EXPECT_NOT_EQUAL(matrix._grid, nullptr);

    /* Turn all the lights on. To do so, press at position (137 * col + 1, 137 * row + 1)
     * for all rows and columns.
     */
    for (int row = 0; row < 16; row++) {
        for (int col = 0; col < 16; col++) {
            matrix.mousePressed(lightSize * col + 1, lightSize * row);
            EXPECT_EQUAL(matrix._grid[16 * row + col], true);
        }
    }


    /* RectangleCatcher is a type that captures all rectangles drawn by
     * drawRectangle rather than rendering them to the screen. We'll use
     * this to determine which rectangles are drawn.
     */
    RectangleCatcher catcher;
    matrix.draw();

    /* Scan the rectangles. Confirm that...
     *
     * 1. We didn't get any duplicates.
     * 2. Every rectangle's coordinates are a multiple of lightSize.
     * 3. Every rectangle upper-corner is within the box [0, 0] x [lightSize * 15, lightSize * 15].
     * 4. Every rectangle has width and height equal to lightSize.
     * 5. Every light is given the ON color.
     */
    Set<DrawnRectangle> drawn;
    for (int i = 0; i < catcher.numDrawn(); i++) {
        /* Check for duplicates. */
        if (drawn.contains(catcher[i])) {
            SHOW_ERROR(format("Duplicate rectangle drawn: %s", catcher[i]));
        }
        drawn += catcher[i];

        /* Check that x and y coordinates are multiples of the light size. */
        auto rectangle = catcher[i].rectangle;
        EXPECT_EQUAL(rectangle.x % lightSize, 0);
        EXPECT_EQUAL(rectangle.y % lightSize, 0);

        /* Check that everything is within the appropriate bounding box. */
        EXPECT_GREATER_THAN_OR_EQUAL_TO(rectangle.x, 0);
        EXPECT_GREATER_THAN_OR_EQUAL_TO(rectangle.y, 0);
        EXPECT_LESS_THAN(rectangle.x, 16 * lightSize);
        EXPECT_LESS_THAN(rectangle.y, 16 * lightSize);

        /* Check the width and height of the rectangles. */
        EXPECT_EQUAL(rectangle.width,  lightSize);
        EXPECT_EQUAL(rectangle.height, lightSize);

        /* Make sure the light is off. */
        auto color = catcher[i].color;
        EXPECT_EQUAL(color, kLightOnColor);
    }

    /* If there are 256 total rectangles, the above constraints ensure that
     * every possible rectangle has been drawn and they've all been drawn
     * once.
     */
    EXPECT_EQUAL(catcher.numDrawn(), 16 * 16);
}

PROVIDED_TEST("Milestone 3: Draws a grid with one offset light that's on.") {
    AudioSystem::setSampleRate(44100);

    /* Each cell has size 137 * 137 */
    const int lightSize = 137;
    ToneMatrix matrix(16, lightSize);

    EXPECT_NOT_EQUAL(matrix._grid, nullptr);

    /* Row 9, column 6. */
    const int rowIndex = 9;
    const int colIndex = 6;
    const int lightIndex = 16 * rowIndex + colIndex;

    /* Dead center inside the light. */
    const int lightX = 1 + lightSize * colIndex;
    const int lightY = 1 + lightSize * rowIndex;

    matrix.mousePressed(lightX, lightY);
    EXPECT_EQUAL(matrix._grid[lightIndex], true);

    /* Set up a RectangleCatcher to catch all drawn rectangles. */
    RectangleCatcher catcher;
    matrix.draw();

    /* Confirm we drew 256 rectangles. */
    EXPECT_EQUAL(catcher.numDrawn(), 16 * 16);

    /* Store all rectangles with the ON color. */
    Set<Rectangle> lightsOn;
    for (int i = 0; i < catcher.numDrawn(); i++) {
        if (catcher[i].color == kLightOnColor) {
            lightsOn += catcher[i].rectangle;
        }
    }

    /* There should just be one. */
    EXPECT_EQUAL(lightsOn.size(), 1);
    auto rect = lightsOn.first();

    /* Check its width/height. */
    EXPECT_EQUAL(rect.width,  lightSize);
    EXPECT_EQUAL(rect.height, lightSize);

    /* Confirm it's where it should be. */
    EXPECT_EQUAL(rect.x, colIndex * lightSize);
    EXPECT_EQUAL(rect.y, rowIndex * lightSize);
}

PROVIDED_TEST("Milestone 4: First call to nextSample() plucks appropriate strings.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);

    /* Press the lights in column 0 in all even-numbered rows. */
    for (int row = 0; row < 16; row += 2) {
        int lightIndex = 16 * row;

        /* Should be off. */
        EXPECT_EQUAL(matrix._grid[lightIndex], false);

        /* Now it's on. */
        matrix.mousePressed(1, 2 * row + 1);
        EXPECT_EQUAL(matrix._grid[lightIndex], true);
    }

    /* Confirm that none of the instruments have been plucked by seeing if
     * the first sound sample in each instrument is 0.
     */
    for (int i = 0; i < 16; i++) {
        EXPECT_EQUAL(matrix._instruments[i]._cursor, 0);
        EXPECT_EQUAL(matrix._instruments[i]._waveform[0], 0);
    }

    /* Get the next sample from the Tone Matrix. There are eight instruments
     * active. Each of them, when plucked, returns +0.05 as its sample. We should
     * therefore have our sample come back as +0.40.
     */
    EXPECT_EQUAL(matrix.nextSample(), +0.40);

    /* Inspect the even-numbered instruments. Each should have a cursor at
     * position 1. The sample there should be equal to +0.05.
     */
    for (int row = 0; row < 16; row += 2) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], +0.05);
    }

    /* Inspect the odd-numbered instruments. Their cursors should also have
     * moved forward to position 1, but all the entries should be 0.
     */
    for (int row = 1; row < 16; row += 2) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[0], 0.0);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], 0.0);
    }
}

PROVIDED_TEST("Milestone 4: All strings are sampled at each step.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);

    /* Press the lights in column 0 in all even-numbered rows. */
    for (int row = 0; row < 16; row += 2) {
        int lightIndex = 16 * row;

        /* Should be off. */
        EXPECT_EQUAL(matrix._grid[lightIndex], false);

        /* Now it's on. */
        matrix.mousePressed(1, 2 * row + 1);
        EXPECT_EQUAL(matrix._grid[lightIndex], true);
    }

    /* Confirm that none of the instruments have been plucked by seeing if
     * the first sound sample in each instrument is 0.
     */
    for (int i = 0; i < 16; i++) {
        EXPECT_EQUAL(matrix._instruments[i]._cursor, 0);
        EXPECT_EQUAL(matrix._instruments[i]._waveform[0], 0);
    }

    /* Get the next sample from the Tone Matrix. There are eight instruments
     * active. Each of them, when plucked, returns +0.05 as its sample. We should
     * therefore have our sample come back as +0.40.
     */
    EXPECT_EQUAL(matrix.nextSample(), +0.40);

    /* Inspect the even-numbered instruments. Each should have a cursor at
     * position 1. The sample there should be equal to +0.05.
     */
    for (int row = 0; row < 16; row += 2) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], +0.05);
    }

    /* Inspect the odd-numbered instruments. Their cursors should also have
     * moved forward to position 1, but all the entries should be 0.
     */
    for (int row = 1; row < 16; row += 2) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[0], 0.0);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], 0.0);
    }

    /* Run ten time steps forward, ensuring all the cursors move. */
    for (int i = 2; i < 10; i++) {
        matrix.nextSample();

        for (int row = 0; row < 16; row++) {
            EXPECT_EQUAL(matrix._instruments[row]._cursor, i);
        }
    }
}

PROVIDED_TEST("Milestone 4: The 8192nd call to nextSample() after the first plucks strings.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);

    /* Press the lights in column 1 in all even-numbered rows. */
    for (int row = 0; row < 16; row += 2) {
        int lightIndex = 16 * row + 1;

        /* Should be off. */
        EXPECT_EQUAL(matrix._grid[lightIndex], false);

        /* Now it's on. */
        matrix.mousePressed(3, 2 * row + 1);
        EXPECT_EQUAL(matrix._grid[lightIndex], true);
    }

    /* Run time forward for a bit. */
    for (int time = 0; time < 8192; time++) {
        /* None of the instruments were plucked, so there should be
         * no sound.
         */
        EXPECT_EQUAL(matrix.nextSample(), 0.0);

        /* All sound samples in the instruments should still be zero
         * because nothing has been plucked yet.
         */
        for (int i = 0; i < 16; i++) {
            int cursor = matrix._instruments[i]._cursor;
            EXPECT_EQUAL(matrix._instruments[i]._waveform[cursor], 0);
        }
    }

    /* The next call to matrix.nextSample() will move into the first column.
     * When that happens, we should pluck all even-numbered strings.
     */

    /* Get the next sample from the Tone Matrix. There are eight instruments
     * active. Each of them, when plucked, returns +0.05 as its sample. We should
     * therefore have our sample come back as +0.40.
     *
     * If you are failing this test but all the instruments seem to be properly
     * plucked, make sure that you're resetting the cursor for each instrument
     * to 0 when calling pluck(). Otherwise, the cursors of the different
     * instruments might be in arbitrary positions within each waveform and you
     * may have contributions of +0.05 from some plucked strings and -0.05 from
     * others.
     */
    EXPECT_EQUAL(matrix.nextSample(), +0.40);

    /* Inspect the even-numbered instruments. The current sample should
     * be +0.05.
     */
    for (int row = 0; row < 16; row += 2) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], +0.05);
    }

    /* Inspect the odd-numbered instruments. The item under their cursors should
     * still be 0 because they haven't been plucked yet.
     */
    for (int row = 1; row < 16; row += 2) {
        int cursor = matrix._instruments[row]._cursor;
        EXPECT_EQUAL(matrix._instruments[row]._waveform[cursor], 0.0);
    }
}

#include <cmath>

PROVIDED_TEST("Milestone 4: Each instrument is plucked at the appropriate time.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);

    /* Press the lights all the way down the main diagonal. This will cause each
     * instrument to be plucked when its column comes up.
     */
    for (int row = 0; row < 16; row++) {
        int lightIndex = 16 * row + row;

        /* Should be off. */
        EXPECT_EQUAL(matrix._grid[lightIndex], false);

        /* Now it's on. */
        matrix.mousePressed(2 * row + 1, 2 * row + 1);
        EXPECT_EQUAL(matrix._grid[lightIndex], true);
    }

    /* Run the Tone Matrix for full sweep-through. */
    for (int i = 0; i < 16; i++) {
        /* This call to nextSample() should pluck the instrument
         * in row i. All previous instruments will have been
         * plucked before this, and all future instruments will
         * not have been plucked.
         */
        matrix.nextSample();

        /* Because of the decay rate, none of the previous instrument
         * amplitudes should be +-0.05. If they were, it means they
         * were plucked.
         */
        for (int before = 0; before < i; before++) {
            /* 'fabs' is "floating-point absolute value." It's basically
             * the absolute value function.
             */
            int cursor = matrix._instruments[before]._cursor;
            Sample amplitude = fabs(matrix._instruments[before]._waveform[cursor]);
            EXPECT_LESS_THAN(amplitude, +0.05);
            EXPECT_GREATER_THAN(amplitude, -0.05);
        }

        /* Confirm instrument in row i is plucked. */
        EXPECT_EQUAL(matrix._instruments[i]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[i]._waveform[1], +0.05);

        /* Nothing after us should be plucked. */
        for (int after = i + 1; after < 16; after++) {
            int cursor = matrix._instruments[after]._cursor;
            EXPECT_EQUAL(matrix._instruments[after]._waveform[cursor], 0.0);
        }

        /* Advance time forward 8191 steps. */
        for (int time = 0; time < 8191; time++) {
            matrix.nextSample();
        }
    }
}

PROVIDED_TEST("Milestone 4: nextSample() wraps back around to first column.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);

    /* Set only the top-left light to on. */
    matrix.mousePressed(1, 1);
    EXPECT_EQUAL(matrix._grid[0], true);

    /* Run several loops through the full Tone Matrix cycle. */
    for (int loopsThrough = 0; loopsThrough < 10; loopsThrough++) {
        for (int col = 0; col < 16; col++) {
            /* Column 0 will cause the first string to be plucked. */
            if (col == 0) {
                /* Only the first string vibrates, and we just plucked it. */
                EXPECT_EQUAL(matrix.nextSample(), +0.05);

                /* First string should have been plucked. */
                EXPECT_EQUAL(matrix._instruments[0]._cursor, 1);
                EXPECT_EQUAL(matrix._instruments[0]._waveform[1], +0.05);
            }
            /* Otherwise, nothing was plucked. We can't easily calculate what
             * the amplitude of the sample is.
             */
            else {
                matrix.nextSample();
            }

            /* No other strings should have been plucked. */
            for (int row = 1; row < 16; row++) {
                int cursor = matrix._instruments[row]._cursor;
                EXPECT_EQUAL(matrix._instruments[row]._waveform[cursor], 0.0);
            }

            /* Move through 8191 more samples, which gets to the point where we are
             * about to pluck things again.
             */
            for (int time = 0; time < 8191; time++) {
                matrix.nextSample();
            }
        }
    }
}

PROVIDED_TEST("Milestone 5: resize() chooses instruments of correct frequencies.") {
    AudioSystem::setSampleRate(44100);

    /* Initially, a 4x4 grid. */
    ToneMatrix matrix(4, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_EQUAL(matrix._gridSize, 4);
    EXPECT_EQUAL(matrix._lightSize, 2);

    /* Check the existing frequencies. */
    for (int row = 0; row < 4; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._length, AudioSystem::sampleRate() / frequencyForRow(row));
    }

    /* Now expand up to 20 rows. */
    matrix.resize(20);
    EXPECT_EQUAL(matrix._gridSize, 20);
    EXPECT_EQUAL(matrix._lightSize, 2); // Unchanged

    /* Check the new frequencies. */
    for (int row = 0; row < 20; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._length, AudioSystem::sampleRate() / frequencyForRow(row));
    }

    /* Now resize back down to 3 instruments. */
    matrix.resize(3);
    EXPECT_EQUAL(matrix._gridSize, 3);
    EXPECT_EQUAL(matrix._lightSize,     2); // Unchanged

    /* Check the new frequencies. */
    for (int row = 0; row < 3; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._length, AudioSystem::sampleRate() / frequencyForRow(row));
    }
}

PROVIDED_TEST("Milestone 5: resize() preserves existing instruments.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(16, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);

    /* Press the lights all the way down the first column. This will cause all
     * instruments to play on the first call to nextSample().
     */
    for (int row = 0; row < 16; row++) {
        int lightIndex = 16 * row + 0;

        /* Should be off. */
        EXPECT_EQUAL(matrix._grid[lightIndex], false);

        /* Now it's on. */
        matrix.mousePressed(1, 2 * row + 1);
        EXPECT_EQUAL(matrix._grid[lightIndex], true);
    }

    /* Sample the Tone Matrix once to pluck all the instruments. */
    matrix.nextSample();

    /* All instruments should have been plucked, which we can measure
     * by looking at the underlying waveforms.
     */
    for (int row = 0; row < 16; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], +0.05);
    }

    /* Now, resize the matrix down from 16 instruments to 8. This should
     * preserve the first eight instruments.
     */
    matrix.resize(8);
    EXPECT_EQUAL(matrix._gridSize, 8);
    EXPECT_EQUAL(matrix._lightSize, 2);

    /* All instruments should have been plucked, which we can measure
     * by looking at the underlying waveforms.
     */
    for (int row = 0; row < 8; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], +0.05);
    }
}

PROVIDED_TEST("Milestone 5: resize() extends existing instruments with new ones.") {
    AudioSystem::setSampleRate(44100);

    /* Make each light 2x2. This makes the light at position 2*col + 1, 2*row + 1 dead
     * center in the middle of position (row, col).
     */
    ToneMatrix matrix(8, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);

    /* Press the lights all the way down the first column. This will cause all
     * instruments to play on the first call to nextSample().
     */
    for (int row = 0; row < 8; row++) {
        int lightIndex = 8 * row + 0;

        /* Should be off. */
        EXPECT_EQUAL(matrix._grid[lightIndex], false);

        /* Now it's on. */
        matrix.mousePressed(1, 2 * row + 1);
        EXPECT_EQUAL(matrix._grid[lightIndex], true);
    }

    /* Sample the Tone Matrix once to pluck all the instruments. */
    matrix.nextSample();

    /* All instruments should have been plucked, which we can measure
     * by looking at the underlying waveforms.
     */
    for (int row = 0; row < 8; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], +0.05);
    }

    /* Now, resize the matrix up from 8 instruments to 15. This should leave
     * the first 8 instruments the same and add seven new ones.
     */
    matrix.resize(15);
    EXPECT_EQUAL(matrix._gridSize, 15);
    EXPECT_EQUAL(matrix._lightSize, 2);

    /* First eight instruments should remain plucked. */
    for (int row = 0; row < 8; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 1);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[1], +0.05);
    }

    /* Next seven instruments should be unplucked. */
    for (int row = 8; row < 15; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 0);
        EXPECT_EQUAL(matrix._instruments[row]._waveform[0], 0.0);
    }
}

PROVIDED_TEST("Milestone 5: resize() preserves old lights when expanding.") {
    AudioSystem::setSampleRate(44100);

    ToneMatrix matrix(2, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);
    EXPECT_EQUAL(matrix._gridSize, 2);

    /* Turn every light in the grid on. The grid should now look like
     * this:
     *
     *    ON ON
     *    ON ON
     *
     */
    for (int i = 0; i < 4; i++) {
        matrix._grid[i] = true;
    }

    /* Now resize the grid to dimension 3x3. Preserving the lights
     * should result in a grid that looks like this:
     *
     *    ON ON __
     *    ON ON __
     *    __ __ __
     */
    matrix.resize(3);
    EXPECT_EQUAL(matrix._gridSize, 3);

    EXPECT_EQUAL(matrix._grid[0],  true);
    EXPECT_EQUAL(matrix._grid[1],  true);
    EXPECT_EQUAL(matrix._grid[2], false);
    EXPECT_EQUAL(matrix._grid[3],  true);
    EXPECT_EQUAL(matrix._grid[4],  true);
    EXPECT_EQUAL(matrix._grid[5], false);
    EXPECT_EQUAL(matrix._grid[6], false);
    EXPECT_EQUAL(matrix._grid[7], false);
    EXPECT_EQUAL(matrix._grid[8], false);
}

PROVIDED_TEST("Milestone 5: resize() preserves old lights when contracting.") {
    AudioSystem::setSampleRate(44100);

    ToneMatrix matrix(3, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);
    EXPECT_EQUAL(matrix._gridSize, 3);

    /* Turn every light in the grid on. The grid should now look like
     * this:
     *
     *    ON ON ON
     *    ON ON ON
     *    ON ON ON
     */
    for (int i = 0; i < 9; i++) {
        matrix._grid[i] = true;
    }

    /* Now resize the grid to dimension 2x2. Preserving the lights
     * should result in a grid that looks like this:
     *
     *    ON ON
     *    ON ON
     */
    matrix.resize(2);
    EXPECT_EQUAL(matrix._gridSize, 2);

    EXPECT_EQUAL(matrix._grid[0],  true);
    EXPECT_EQUAL(matrix._grid[1],  true);
    EXPECT_EQUAL(matrix._grid[2],  true);
    EXPECT_EQUAL(matrix._grid[3],  true);
}

PROVIDED_TEST("Milestone 5: resize() resets the left-to-right sweep.") {
    AudioSystem::setSampleRate(44100);

    ToneMatrix matrix(3, 2);
    EXPECT_NOT_EQUAL(matrix._grid, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments, nullptr);
    EXPECT_NOT_EQUAL(matrix._instruments[0]._waveform, nullptr);
    EXPECT_EQUAL(matrix._gridSize, 3);

    /* Turn on the lights in the second column. */
    matrix._grid[1] = matrix._grid[4] = matrix._grid[7] = true;

    /* Play some sounds for a bit, nothing should be generated. */
    for (int i = 0; i < 1000; i++) {
        EXPECT_EQUAL(matrix.nextSample(), 0);
    }

    /* Resize down to a 2x2 grid. */
    matrix.resize(2);
    EXPECT_EQUAL(matrix._gridSize, 2);

    /* Confirm the lights are as follows:
     *
     *   __ ON
     *   __ ON
     *
     */
    EXPECT_EQUAL(matrix._grid[0], false);
    EXPECT_EQUAL(matrix._grid[1],  true);
    EXPECT_EQUAL(matrix._grid[2], false);
    EXPECT_EQUAL(matrix._grid[3],  true);

    /* Play 8,192 samples. Nothing should happen. */
    for (int i = 0; i < 8192; i++) {
        EXPECT_EQUAL(matrix.nextSample(), 0);
    }

    /* The next one, though, should trigger something. */
    double result = matrix.nextSample();
    EXPECT_GREATER_THAN(result, 0);
}


STUDENT_TEST("My test: dragging paints lights using the last click state") {
    // Use a standard sample rate because the matrix creates its row instruments.
    AudioSystem::setSampleRate(44100);

    // Make a small matrix so the light coordinates are easy to calculate.
    ToneMatrix matrix(2, 2);

    // The first click turns the top-left light on.
    matrix.mousePressed(1, 1);
    EXPECT_EQUAL(matrix._grid[0], true);

    // Dragging to the next light should paint it on as well.
    matrix.mouseDragged(3, 1);
    EXPECT_EQUAL(matrix._grid[1], true);

    // A second click on the first light switches the paint state to off.
    matrix.mousePressed(1, 1);
    EXPECT_EQUAL(matrix._grid[0], false);

    // The next drag should now turn the other light off.
    matrix.mouseDragged(3, 1);
    EXPECT_EQUAL(matrix._grid[1], false);
}

STUDENT_TEST("My test: the playback sweep advances every 8192 samples") {
    // Make sure each row instrument is created with a usable sample rate.
    AudioSystem::setSampleRate(44100);

    // A two-column matrix is enough to check the sweep and its wraparound.
    ToneMatrix matrix(2, 2);

    // Before playback starts, the sweep points at column zero and is ready to play.
    EXPECT_EQUAL(matrix._currentColumn, 0);
    EXPECT_EQUAL(matrix._samplesUntilNextColumn, 0);

    // The first sample request plays column zero and moves the pointer to column one.
    matrix.nextSample();
    EXPECT_EQUAL(matrix._currentColumn, 1);
    EXPECT_EQUAL(matrix._samplesUntilNextColumn, 8191);

    // The next 8191 requests use the same step without advancing the column.
    for (int i = 0; i < 8191; i++) {
        matrix.nextSample();
    }
    EXPECT_EQUAL(matrix._currentColumn, 1);
    EXPECT_EQUAL(matrix._samplesUntilNextColumn, 0);

    // One more request plays column one and wraps the sweep back to column zero.
    matrix.nextSample();
    EXPECT_EQUAL(matrix._currentColumn, 0);
    EXPECT_EQUAL(matrix._samplesUntilNextColumn, 8191);
}

STUDENT_TEST("Extension: clearing a grid removes every active light") {
    AudioSystem::setSampleRate(44100);
    ToneMatrix matrix(3, 10);
    matrix._grid[0] = true;
    matrix._grid[4] = true;
    matrix._grid[8] = true;
    matrix.clearGrid();
    for (int i = 0; i < 9; i++) EXPECT_EQUAL(matrix._grid[i], false);
}

STUDENT_TEST("Extension: tempo control converts BPM to sixteenth-note samples") {
    AudioSystem::setSampleRate(44100);
    ToneMatrix matrix(2, 10);
    matrix.setTempoBpm(120);
    EXPECT_EQUAL(matrix._samplesPerStep, 5513);
    matrix.nextSample();
    EXPECT_EQUAL(matrix._samplesUntilNextColumn, 5512);
}

STUDENT_TEST("Extension: stop resets the sweep and silences every row") {
    AudioSystem::setSampleRate(44100);
    ToneMatrix matrix(2, 10);
    matrix._grid[0] = true;
    matrix.nextSample();
    matrix.resetPlayback();
    EXPECT_EQUAL(matrix._currentColumn, 0);
    EXPECT_EQUAL(matrix._samplesUntilNextColumn, 0);
    for (int row = 0; row < matrix._gridSize; row++) {
        EXPECT_EQUAL(matrix._instruments[row]._cursor, 0);
        for (int i = 0; i < matrix._instruments[row]._length; i++) {
            EXPECT_EQUAL(matrix._instruments[row]._waveform[i], 0.0);
        }
    }
}

STUDENT_TEST("Extension: transpose changes the frequency buffer size") {
    AudioSystem::setSampleRate(44100);
    ToneMatrix matrix(2, 10);
    int originalLength = matrix._instruments[0]._length;
    matrix.setTransposeSemitones(12);
    EXPECT_EQUAL(matrix._transposeSemitones, 12);
    EXPECT_EQUAL(matrix._instruments[0]._length, originalLength / 2);
}


STUDENT_TEST("Extension: absolute pitch control preserves the matrix scale") {
    AudioSystem::setSampleRate(44100);
    ToneMatrix matrix(3, 10);
    matrix.setBaseFrequency(1000.0);
    EXPECT_EQUAL(matrix._baseFrequencyHz, 1000.0);
    EXPECT_EQUAL(matrix._instruments[0]._length, 44);

    matrix.setTransposeSemitones(12);
    EXPECT_EQUAL(matrix._instruments[0]._length, 22);
}


STUDENT_TEST("Extension: the display column follows the last triggered step") {
    AudioSystem::setSampleRate(44100);
    ToneMatrix matrix(2, 10);
    EXPECT_EQUAL(matrix.currentColumn(), 0);
    matrix.nextSample();
    EXPECT_EQUAL(matrix.currentColumn(), 0);
    for (int i = 0; i < 8191; i++) matrix.nextSample();
    matrix.nextSample();
    EXPECT_EQUAL(matrix.currentColumn(), 1);
    matrix.resetPlayback();
    EXPECT_EQUAL(matrix.currentColumn(), 0);
}
