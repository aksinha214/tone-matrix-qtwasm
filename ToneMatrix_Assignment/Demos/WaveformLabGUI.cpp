#include "GUI/MiniGUI.h"
#include "AudioSystem.h"
#include "WaveformSynthesizer.h"
#include "ginteractors.h"
#include "gobjects.h"
#include "gtimer.h"
#include <algorithm>
#include <string>
#include <vector>
using namespace std;
using namespace MiniGUI;

namespace {
    const int kPlotSamples = 720;
    const double kPlotWindowSeconds = 0.010;   // Ten milliseconds, matching the reference lesson.
    const int kSampleRate = 44100;

    class GUI: public ProblemHandler {
    public:
        GUI(GWindow& window): ProblemHandler(window), synth(kSampleRate) {
            AudioSystem::setSampleRate(kSampleRate);

            /* The four radio buttons mirror the waveform selector in Stanford's
             * sound-wave demonstration. Keeping all choices visible avoids a
             * narrow combo box that can be mistaken for a single-waveform tool.
             */
            static int waveformGroupNumber = 0;
            const string waveformGroup = "waveform-shape-" + to_string(++waveformGroupNumber);
            shapeLabel = new GLabel("Wave shape:");
            sineButton = new GRadioButton("Sine", waveformGroup, true);
            squareButton = new GRadioButton("Square", waveformGroup, false);
            triangleButton = new GRadioButton("Triangle", waveformGroup, false);
            sawtoothButton = new GRadioButton("Sawtooth", waveformGroup, false);

            shapeLabel->setPreferredSize(100, 38);
            shapeLabel->setFont("Arial-11-Bold");
            add(shapeLabel, "NORTH");
            for (GRadioButton* button: shapeButtons()) {
                button->setPreferredSize(105, 38);
                button->setFont("Arial-11");
                add(button, "NORTH");
            }

            frequencyLabel = new GLabel("Frequency (Hz)");
            frequencySlider = new GSlider(40, 2000, 440);
            amplitudeLabel = new GLabel("Amplitude (%)");
            amplitudeSlider = new GSlider(0, 100, 35);
            playPauseButton = new GButton("Play");
            stopButton = new GButton("Stop");
            statusLabel = new GLabel("Ready • Sine • 440 Hz • 35% amplitude");

            frequencyLabel->setPreferredSize(112, 38);
            frequencySlider->setPreferredSize(230, 38);
            amplitudeLabel->setPreferredSize(112, 38);
            amplitudeSlider->setPreferredSize(230, 38);
            playPauseButton->setPreferredSize(105, 38);
            stopButton->setPreferredSize(95, 38);
            statusLabel->setPreferredSize(360, 38);

            auto addBottomControl = [this](GInteractor* control) {
                control->setFont("Arial-11");
                add(control, "SOUTH");
            };
            addBottomControl(frequencyLabel);
            addBottomControl(frequencySlider);
            addBottomControl(amplitudeLabel);
            addBottomControl(amplitudeSlider);
            addBottomControl(playPauseButton);
            addBottomControl(stopButton);
            addBottomControl(statusLabel);

            for (GRadioButton* button: shapeButtons()) {
                button->setActionListener([this] { updateSynth(); });
            }
            frequencySlider->setActionListener([this] { updateSynth(); });
            amplitudeSlider->setActionListener([this] { updateSynth(); });
            playPauseButton->setActionListener([this] { togglePlayback(); });
            stopButton->setActionListener([this] { stopAndReset(); });

            visualTimer = new GTimer(30);
            visualTimer->start();
            updateSynth();
        }

        ~GUI() {
            AudioSystem::stop();
            audioRunning = false;
            if (visualTimer) {
                visualTimer->stop();
                delete visualTimer;
                visualTimer = nullptr;
            }
        }

        void timerFired() override {
            /* The audio callback publishes its current oscillator phase.
             * Repainting at 30 FPS turns the trace into a live oscilloscope.
             */
            if (audioRunning) requestRepaint();
        }

        void repaint() override {
            window().clearCanvas();
            window().setColor(0x101820);
            window().fillRect(canvasBounds());

            const double left = 48;
            const double right = window().getCanvasWidth() - 48;
            const double top = 70;
            const double bottom = window().getCanvasHeight() - 88;
            const double center = (top + bottom) / 2.0;
            const double plotHeight = bottom - top;
            const double amplitudePixels = max(20.0, plotHeight * 0.42);

            /* Subtle oscilloscope grid. */
            window().setColor(0x26343B);
            for (int division = 0; division <= 10; division++) {
                double x = left + (right - left) * division / 10.0;
                GLine* line = new GLine(x, top, x, bottom);
                line->setColor(0x26343B);
                window().add(line);
            }
            for (int division = 0; division <= 4; division++) {
                double y = top + plotHeight * division / 4.0;
                GLine* line = new GLine(left, y, right, y);
                line->setColor(0x26343B);
                window().add(line);
            }

            GLine* axis = new GLine(left, center, right, center);
            axis->setColor(0x81919A);
            window().add(axis);

            const double frequency = synth.frequency();
            const double startingPhase = synth.publishedPhase();
            const double cyclesAcrossScreen = frequency * kPlotWindowSeconds;

            for (int i = 0; i < kPlotSamples; i++) {
                const double t0 = static_cast<double>(i) / kPlotSamples;
                const double t1 = static_cast<double>(i + 1) / kPlotSamples;
                const double phase0 = startingPhase + t0 * cyclesAcrossScreen;
                const double phase1 = startingPhase + t1 * cyclesAcrossScreen;
                const double x0 = left + (right - left) * t0;
                const double x1 = left + (right - left) * t1;
                const double y0 = center - synth.preview(phase0) * amplitudePixels;
                const double y1 = center - synth.preview(phase1) * amplitudePixels;
                GLine* segment = new GLine(x0, y0, x1, y1);
                segment->setColor(0x5BE7C4);
                window().add(segment);
            }

            const string titleText = "Waveform Laboratory";
            auto title = TextRender::construct(titleText, {left, 16, right - left, 36},
                                                Font(FontFamily::SANS_SERIF, FontStyle::BOLD, 23, Color::WHITE()));
            title->alignCenterHorizontally();
            title->alignCenterVertically();
            title->draw(window());

            const string hint = audioRunning
                ? "Live signal • 10 ms display window • Adjust shape, frequency and amplitude while playing"
                : "Press Play to hear the oscillator and watch its phase move across the signal display";
            auto instruction = TextRender::construct(hint, {left, window().getCanvasHeight() - 48,
                                                              right - left, 28},
                                                      Font(FontFamily::SANS_SERIF, FontStyle::NORMAL, 14, Color::WHITE()));
            instruction->alignCenterHorizontally();
            instruction->alignCenterVertically();
            instruction->draw(window());
        }

    private:
        vector<GRadioButton*> shapeButtons() const {
            return {sineButton, squareButton, triangleButton, sawtoothButton};
        }

        WaveformSynthesizer::Shape selectedShape() const {
            if (squareButton && squareButton->isSelected()) return WaveformSynthesizer::Shape::SQUARE;
            if (triangleButton && triangleButton->isSelected()) return WaveformSynthesizer::Shape::TRIANGLE;
            if (sawtoothButton && sawtoothButton->isSelected()) return WaveformSynthesizer::Shape::SAWTOOTH;
            return WaveformSynthesizer::Shape::SINE;
        }

        string selectedShapeName() const {
            switch (selectedShape()) {
                case WaveformSynthesizer::Shape::SINE: return "Sine";
                case WaveformSynthesizer::Shape::SQUARE: return "Square";
                case WaveformSynthesizer::Shape::TRIANGLE: return "Triangle";
                case WaveformSynthesizer::Shape::SAWTOOTH: return "Sawtooth";
            }
            return "Sine";
        }

        void updateSynth() {
            synth.setFrequency(frequencySlider->getValue());
            synth.setAmplitude(amplitudeSlider->getValue() / 100.0);
            synth.setShape(selectedShape());
            updateStatus();
            requestRepaint();
        }

        void startAudio() {
            AudioSystem::stop();
            AudioSystem::play([this](double* buffer, int toRead) {
                for (int i = 0; i < toRead; i++) buffer[i] = synth.nextSample();
            });
            audioRunning = true;
            playPauseButton->setText("Pause");
            updateStatus();
            requestRepaint();
        }

        void pauseAudio() {
            if (audioRunning) AudioSystem::stop();
            audioRunning = false;
            playPauseButton->setText("Play");
            updateStatus();
            requestRepaint();
        }

        void togglePlayback() {
            if (audioRunning) pauseAudio();
            else startAudio();
        }

        void stopAndReset() {
            if (audioRunning) AudioSystem::stop();
            audioRunning = false;
            synth.reset();
            playPauseButton->setText("Play");
            updateStatus();
            requestRepaint();
        }

        void updateStatus() {
            const string state = audioRunning ? "Playing" : "Stopped";
            statusLabel->setText(state + " • " + selectedShapeName() + " • " +
                                 to_string(frequencySlider->getValue()) + " Hz • " +
                                 to_string(amplitudeSlider->getValue()) + "% amplitude");
        }

        WaveformSynthesizer synth;
        GTimer* visualTimer = nullptr;
        GLabel* shapeLabel = nullptr;
        GRadioButton* sineButton = nullptr;
        GRadioButton* squareButton = nullptr;
        GRadioButton* triangleButton = nullptr;
        GRadioButton* sawtoothButton = nullptr;
        GLabel* frequencyLabel = nullptr;
        GSlider* frequencySlider = nullptr;
        GLabel* amplitudeLabel = nullptr;
        GSlider* amplitudeSlider = nullptr;
        GButton* playPauseButton = nullptr;
        GButton* stopButton = nullptr;
        GLabel* statusLabel = nullptr;
        bool audioRunning = false;
    };
}

GRAPHICS_HANDLER("Waveform Laboratory", GWindow& window) {
    return make_shared<GUI>(window);
}
