#include "Ball.h"
#include "StringInstrument.h"
#include "AudioSystem.h"
#include "GUI/MiniGUI.h"
#include "ginteractors.h"
#include <QTimer>
#include <QObject>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>
using namespace MiniGUI;
using namespace std;

namespace {
    static GCanvas* theCanvas = nullptr;
    const int kBallCount = 10;
    const int kFrameIntervalMs = 20;

    class GUI: public ProblemHandler {
    public:
        GUI(GWindow& window): ProblemHandler(window) {
            theCanvas = window.getCanvas();
            AudioSystem::setSampleRate(44100);

            collisionInstruments.reserve(kBallCount);
            for (int i = 0; i < kBallCount; i++) pendingCollisions[i].store(false);
            createCollisionInstruments(220.0);

            playPauseButton = new GButton("Start");
            pauseStopButton = new GButton("Stop");
            resetButton = new GButton("Reset");
            soundCheckBox = new GCheckBox("Collision sound", true);
            volumeLabel = new GLabel("Collision volume");
            volumeSlider = new GSlider(0, 100, 55);
            pitchLabel = new GLabel("Base pitch (Hz)");
            pitchSlider = new GSlider(100, 800, 220);
            statusLabel = new GLabel("Ready • 10 balls • 50 FPS");

            playPauseButton->setPreferredSize(110, 40);
            pauseStopButton->setPreferredSize(100, 40);
            resetButton->setPreferredSize(100, 40);
            soundCheckBox->setPreferredSize(175, 40);
            playPauseButton->setFont("Arial-11-Bold");
            pauseStopButton->setFont("Arial-11");
            resetButton->setFont("Arial-11");
            soundCheckBox->setFont("Arial-11");
            add(playPauseButton, "NORTH");
            add(pauseStopButton, "NORTH");
            add(resetButton, "NORTH");
            add(soundCheckBox, "NORTH");

            volumeLabel->setPreferredSize(130, 40);
            volumeSlider->setPreferredSize(220, 40);
            pitchLabel->setPreferredSize(120, 40);
            pitchSlider->setPreferredSize(220, 40);
            statusLabel->setPreferredSize(360, 40);
            auto addBottomControl = [this](GInteractor* control) {
                control->setFont("Arial-11");
                add(control, "SOUTH");
            };
            addBottomControl(volumeLabel);
            addBottomControl(volumeSlider);
            addBottomControl(pitchLabel);
            addBottomControl(pitchSlider);
            addBottomControl(statusLabel);

            playPauseButton->setActionListener([this] { toggleSimulation(); });
            pauseStopButton->setActionListener([this] { stopSimulation(); });
            resetButton->setActionListener([this] { resetSimulation(); });
            soundCheckBox->setActionListener([this] {
                if (soundCheckBox->isChecked() && simulationRunning) startAudio();
                else stopAudio();
            });
            volumeSlider->setActionListener([this] {
                volume.store(volumeSlider->getValue() / 100.0);
            });
            pitchSlider->setActionListener([this] { retuneCollisionInstruments(); });

            volume.store(0.55);
            timer = new QTimer();
            timer->setInterval(kFrameIntervalMs);
            QObject::connect(timer, &QTimer::timeout, timer, [this] { advanceFrame(); });
            repaint();
        }

        ~GUI() {
            if (timer) {
                timer->stop();
                delete timer;
                timer = nullptr;
            }
            stopAudio();
            theCanvas = nullptr;
        }

        void repaint() override {
            clearWindow();
            if (balls.empty()) {
                auto message = TextRender::construct(
                    "Press Start to run the collision simulation. Toggle Collision sound to hear each wall impact.",
                    canvasBounds(), Font(FontFamily::SANS_SERIF, FontStyle::NORMAL, 17, Color::fromHex(0x303840)));
                message->alignCenterHorizontally();
                message->alignCenterVertically();
                message->draw(window());
            } else {
                drawBalls();
            }
        }

    private:
        Rectangle currentBounds() const {
            return {0, 0, static_cast<int>(window().getCanvasWidth()),
                    static_cast<int>(window().getCanvasHeight())};
        }

        void createBalls() {
            balls.clear();
            Rectangle bounds = currentBounds();
            for (int i = 0; i < kBallCount; i++) balls.emplace_back(i, bounds);
            drawBalls();
        }

        void drawBalls() {
            clearWindow();
            for (const Ball& ball: balls) ball.draw();
            updateWindow();
        }

        void toggleSimulation() {
            if (simulationRunning) {
                timer->stop();
                simulationRunning = false;
                stopAudio();
                playPauseButton->setText("Resume");
                statusLabel->setText("Paused • " + to_string(balls.size()) + " balls");
            } else {
                if (balls.empty()) createBalls();
                timer->start();
                simulationRunning = true;
                if (soundCheckBox->isChecked()) startAudio();
                playPauseButton->setText("Pause");
                statusLabel->setText("Running • " + to_string(balls.size()) + " balls");
            }
        }

        void stopSimulation() {
            timer->stop();
            simulationRunning = false;
            balls.clear();
            stopAudio();
            playPauseButton->setText("Start");
            statusLabel->setText("Stopped • Press Start to begin again");
            clearWindow();
            requestRepaint();
        }

        void resetSimulation() {
            timer->stop();
            simulationRunning = false;
            stopAudio();
            createBalls();
            playPauseButton->setText("Start");
            statusLabel->setText("Reset • " + to_string(balls.size()) + " balls ready");
        }

        void createCollisionInstruments(double baseFrequency) {
            collisionInstruments.clear();
            collisionInstruments.reserve(kBallCount);
            for (int i = 0; i < kBallCount; i++) {
                double frequency = baseFrequency * pow(2.0, i / 12.0);
                collisionInstruments.emplace_back(frequency);
            }
        }

        void retuneCollisionInstruments() {
            bool resumeAfterChange = audioRunning;
            stopAudio();
            createCollisionInstruments(pitchSlider->getValue());
            if (resumeAfterChange && simulationRunning && soundCheckBox->isChecked()) startAudio();
        }

        void startAudio() {
            if (audioRunning || !soundCheckBox->isChecked()) return;
            AudioSystem::stop();
            AudioSystem::play([this](double* buffer, int toRead) {
                const double gain = volume.load();
                for (int sample = 0; sample < toRead; sample++) {
                    double mixed = 0.0;
                    for (size_t i = 0; i < collisionInstruments.size(); i++) {
                        if (pendingCollisions[i].exchange(false)) collisionInstruments[i].pluck();
                        mixed += collisionInstruments[i].nextSample();
                    }
                    buffer[sample] = tanh(mixed * gain * 5.0);
                }
            });
            audioRunning = true;
        }

        void stopAudio() {
            if (audioRunning) AudioSystem::stop();
            audioRunning = false;
            for (auto& instrument: collisionInstruments) instrument.silence();
            for (int i = 0; i < kBallCount; i++) pendingCollisions[i].store(false);
        }

        void advanceFrame() {
            if (!simulationRunning) return;
            bool collisionOccurred = false;
            for (size_t i = 0; i < balls.size(); i++) {
                if (balls[i].moveAndReportCollision()) {
                    collisionOccurred = true;
                    if (soundCheckBox->isChecked()) pendingCollisions[i].store(true);
                }
            }
            drawBalls();
            if (collisionOccurred) statusLabel->setText("Running • Collision detected");
        }

        GButton* playPauseButton = nullptr;
        GButton* pauseStopButton = nullptr;
        GButton* resetButton = nullptr;
        GCheckBox* soundCheckBox = nullptr;
        GLabel* volumeLabel = nullptr;
        GSlider* volumeSlider = nullptr;
        GLabel* pitchLabel = nullptr;
        GSlider* pitchSlider = nullptr;
        GLabel* statusLabel = nullptr;
        QTimer* timer = nullptr;
        vector<Ball> balls;
        vector<StringInstrument> collisionInstruments;
        atomic<bool> pendingCollisions[kBallCount];
        atomic<double> volume{0.55};
        bool simulationRunning = false;
        bool audioRunning = false;
    };
}

void drawCenteredText(double x, double y, double width, double height, const string& text) {
    if (theCanvas) {
        Font font(FontFamily::SERIF, FontStyle::BOLD, 18, Color::WHITE());
        auto render = TextRender::construct(text, {x, y, width, height}, font);
        render->alignCenterHorizontally();
        render->alignCenterVertically();
        render->draw(theCanvas);
    }
}

void drawOval(int x, int y, int width, int height) {
    if (theCanvas) {
        theCanvas->setColor("blue");
        theCanvas->fillOval(x, y, width, height);
    }
}

void clearWindow() {
    if (theCanvas) clearDisplay(theCanvas, Color::WHITE());
}

void updateWindow() {
    if (theCanvas) theCanvas->repaint();
}


GRAPHICS_HANDLER("Bouncing Balls", GWindow& window) {
    return make_shared<GUI>(window);
}
