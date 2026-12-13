#include "ToneMatrix.h"
#include "AudioSystem.h"
#include "GUI/MiniGUI.h"
#include "DrawRectangle.h"
#include "gthread.h"
#include "ginteractors.h"
#include "gtimer.h"
#include "map.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <iterator>
#include <string>
using namespace std;
using namespace MiniGUI;

namespace {
    const Color kBackgroundColor(0x10, 0x10, 0x10);
    const int kMinSize = 5;
    const double kWindowBorderPadding = 20;
    const int kGridSizes[] = {4, 6, 8, 9, 12, 16, 18};

    class GUI: public ProblemHandler {
    public:
        GUI(GWindow& window) : ProblemHandler(window) {
            static int groupIndex = 0;
            groupIndex++;
            const string radioGroup = "tone-matrix-grid-" + to_string(groupIndex);

            /* Grid presets and transport controls occupy a dedicated upper row. */
            for (int size: kGridSizes) {
                auto* button = new GRadioButton(to_string(size) + " × " + to_string(size),
                                                radioGroup, size == 16);
                button->setPreferredSize(76, 38);
                button->setFont("Arial-10");
                sizeMap[button] = size;
                add(button, "NORTH");
            }

            playPauseButton = new GButton("Play");
            stopButton = new GButton("Stop");
            clearButton = new GButton("Clear Grid");
            playPauseButton->setPreferredSize(105, 38);
            stopButton->setPreferredSize(95, 38);
            clearButton->setPreferredSize(120, 38);
            playPauseButton->setFont("Arial-11-Bold");
            stopButton->setFont("Arial-11");
            clearButton->setFont("Arial-11");
            add(playPauseButton, "NORTH");
            add(stopButton, "NORTH");
            add(clearButton, "NORTH");

            /* Larger controls make the sequencer usable on a classroom projector. */
            volumeLabel = new GLabel("Volume");
            volumeSlider = new GSlider(0, 100, 70);
            tempoLabel = new GLabel("Tempo (BPM)");
            tempoSlider = new GSlider(40, 180, 81);
            pitchLabel = new GLabel("Top pitch (Hz)");
            pitchSlider = new GSlider(100, 3000, 2093);
            transposeLabel = new GLabel("Transpose (semitones)");
            transposeSlider = new GSlider(-12, 12, 0);
            statusLabel = new GLabel("Ready • 81 BPM • 2093 Hz • Transpose 0 st");

            volumeLabel->setPreferredSize(78, 42);
            volumeSlider->setPreferredSize(190, 42);
            tempoLabel->setPreferredSize(108, 42);
            tempoSlider->setPreferredSize(190, 42);
            pitchLabel->setPreferredSize(112, 42);
            pitchSlider->setPreferredSize(190, 42);
            transposeLabel->setPreferredSize(154, 42);
            transposeSlider->setPreferredSize(165, 42);
            statusLabel->setPreferredSize(310, 42);

            auto addBottomControl = [this](GInteractor* control) {
                control->setFont("Arial-11");
                add(control, "SOUTH");
            };
            addBottomControl(volumeLabel);
            addBottomControl(volumeSlider);
            addBottomControl(tempoLabel);
            addBottomControl(tempoSlider);
            addBottomControl(pitchLabel);
            addBottomControl(pitchSlider);
            addBottomControl(transposeLabel);
            addBottomControl(transposeSlider);
            addBottomControl(statusLabel);

            AudioSystem::setSampleRate(44100);

            /* Measure the canvas after both control rows have been installed. */
            int minDimension = min(window.getCanvasWidth(), window.getCanvasHeight()) -
                               2 * kWindowBorderPadding;
            gridSize = 16;
            cellSize = max(kMinSize, minDimension / *max_element(begin(kGridSizes), end(kGridSizes)));
            matrix = new ToneMatrix(gridSize, cellSize);
            updateGridOrigin();

            setDrawFunction([&](Rectangle bounds, Color color) {
                window.setColor(color.toRGB());
                window.fillRect(bounds.x + baseX, bounds.y + baseY, bounds.width, bounds.height);
                window.setColor(Color(color.red() / 2, color.green() / 2, color.blue() / 2).toRGB());
                window.drawRect(bounds.x + baseX, bounds.y + baseY, bounds.width, bounds.height);
            });

            playPauseButton->setActionListener([this] { togglePlayback(); });
            stopButton->setActionListener([this] { stopAndReset(); });
            clearButton->setActionListener([this] { clearPattern(); });
            volumeSlider->setActionListener([this] {
                volume.store(volumeSlider->getValue() / 100.0, memory_order_relaxed);
            });
            tempoSlider->setActionListener([this] { changeTempo(); });
            pitchSlider->setActionListener([this] { changePitch(); });
            transposeSlider->setActionListener([this] { changeTranspose(); });
            window.setKeyListener([this](GEvent event) {
                if (event.getEventType() == KEY_PRESSED && event.getKeyCode() == 32) {
                    clearPattern();
                }
            });

            timer = new GTimer(30);
            timer->start();
            volume.store(0.70, memory_order_relaxed);
            audioRunning = false;  // Let the user start the sequence explicitly.
            updateStatus();
        }

        ~GUI() {
            AudioSystem::stop();
            audioRunning = false;
            if (timer) {
                timer->stop();
                delete timer;
                timer = nullptr;
            }
            window().setKeyListener([](GEvent){});
            delete matrix;
            setDrawFunction(nullptr);
        }

        void mousePressed(double x, double y) override {
            window().requestFocus();
            int mouseX = static_cast<int>(x - baseX);
            int mouseY = static_cast<int>(y - baseY);
            if (insideGrid(mouseX, mouseY)) {
                matrix->mousePressed(mouseX, mouseY);
                requestRepaint();
            }
        }

        void mouseDragged(double x, double y) override {
            int mouseX = static_cast<int>(x - baseX);
            int mouseY = static_cast<int>(y - baseY);
            if (insideGrid(mouseX, mouseY)) {
                matrix->mouseDragged(mouseX, mouseY);
                requestRepaint();
            }
        }

        void repaint() override {
            window().clearCanvas();
            window().setColor(kBackgroundColor.toRGB());
            window().fillRect(canvasBounds());
            matrix->draw();
            window().setColor(0x79DFFF);
            window().drawRect(baseX + matrix->currentColumn() * cellSize, baseY,
                              cellSize, cellSize * gridSize);
        }

        void timerFired() override {
            if (audioRunning) requestRepaint();
        }

        void windowResized() override {
            updateGridOrigin();
            requestRepaint();
        }

        void changeOccurredIn(GObservable* source) override {
            if (!sizeMap.containsKey(source)) return;

            bool resumeAfterChange = audioRunning;
            stopAudio();
            gridSize = sizeMap[source];
            /* ToneMatrix stores its light pixel size at construction time, so
             * keep that value unchanged when selecting another grid dimension.
             */
            updateGridOrigin();
            matrix->resize(gridSize);
            requestRepaint();
            if (resumeAfterChange) startAudio();
            updateStatus();
        }

    private:
        bool insideGrid(int x, int y) const {
            return x >= 0 && y >= 0 && x < cellSize * gridSize && y < cellSize * gridSize;
        }

        void updateGridOrigin() {
            baseX = static_cast<int>(kWindowBorderPadding +
                    (window().getCanvasWidth() - 2 * kWindowBorderPadding - cellSize * gridSize) / 2);
            baseY = static_cast<int>(kWindowBorderPadding +
                    (window().getCanvasHeight() - 2 * kWindowBorderPadding - cellSize * gridSize) / 2);
        }

        void startAudio() {
            AudioSystem::stop();
            AudioSystem::play([this](double* buffer, int toRead) {
                const double gain = volume.load(memory_order_relaxed);
                for (int i = 0; i < toRead; i++) {
                    buffer[i] = tanh(matrix->nextSample() * gain * 5.0);
                }
            });
            audioRunning = true;
            playPauseButton->setText("Pause");
            updateStatus();
            requestRepaint();
        }

        void stopAudio() {
            if (audioRunning) AudioSystem::stop();
            audioRunning = false;
            if (playPauseButton) playPauseButton->setText("Play");
        }

        void togglePlayback() {
            if (audioRunning) stopAudio();
            else startAudio();
            updateStatus();
        }

        void stopAndReset() {
            stopAudio();
            matrix->resetPlayback();
            requestRepaint();
            updateStatus();
        }

        void clearPattern() {
            bool resumeAfterChange = audioRunning;
            stopAudio();
            matrix->clearGrid();
            matrix->resetPlayback();
            requestRepaint();
            if (resumeAfterChange) startAudio();
            updateStatus();
        }

        void changeTempo() {
            bool resumeAfterChange = audioRunning;
            stopAudio();
            matrix->setTempoBpm(tempoSlider->getValue());
            if (resumeAfterChange) startAudio();
            updateStatus();
        }

        void changePitch() {
            bool resumeAfterChange = audioRunning;
            stopAudio();
            matrix->setBaseFrequency(pitchSlider->getValue());
            if (resumeAfterChange) startAudio();
            updateStatus();
        }

        void changeTranspose() {
            bool resumeAfterChange = audioRunning;
            stopAudio();
            matrix->setTransposeSemitones(transposeSlider->getValue());
            if (resumeAfterChange) startAudio();
            updateStatus();
        }

        void updateStatus() {
            const string state = audioRunning ? "Playing" : "Stopped";
            statusLabel->setText(state + " • " + to_string(tempoSlider->getValue()) +
                                 " BPM • Top " + to_string(pitchSlider->getValue()) + " Hz • Transpose " +
                                 to_string(transposeSlider->getValue()) + " st");
        }

        int baseX = 0;
        int baseY = 0;
        int cellSize = 0;
        int gridSize = 16;
        ToneMatrix* matrix = nullptr;
        bool audioRunning = false;
        atomic<double> volume{0.70};
        Map<GObservable*, int> sizeMap;
        GButton* playPauseButton = nullptr;
        GButton* stopButton = nullptr;
        GButton* clearButton = nullptr;
        GLabel* volumeLabel = nullptr;
        GSlider* volumeSlider = nullptr;
        GLabel* tempoLabel = nullptr;
        GSlider* tempoSlider = nullptr;
        GLabel* pitchLabel = nullptr;
        GSlider* pitchSlider = nullptr;
        GLabel* transposeLabel = nullptr;
        GSlider* transposeSlider = nullptr;
        GLabel* statusLabel = nullptr;
        GTimer* timer = nullptr;
    };
}

GRAPHICS_HANDLER("Tone Matrix", GWindow& window) {
    return make_shared<GUI>(window);
}
