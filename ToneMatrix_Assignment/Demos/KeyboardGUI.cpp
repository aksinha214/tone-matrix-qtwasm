
#include "GUI/MiniGUI.h"
#include "StringInstrument.h"
#include "AudioSystem.h"
#include "GUI/Color.h"
#include "ginteractors.h"
#include "vector.h"
#include "map.h"
#include "set.h"
#include "gtimer.h"
#include "gthread.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>
#include <string>

using namespace std;
using namespace MiniGUI;

namespace {
const double kDefaultConcertA = 440.0;
const double kKeyboardScale = 1.28;

constexpr char kKeyboardFile[] = "res/keyboard.txt";

const Font kKeyFont(
    FontFamily::SANS_SERIF,
    FontStyle::BOLD,
    21,
    Color::fromHex(0x808080)
    );

const Font kInstructionFont(
    FontFamily::SANS_SERIF,
    FontStyle::NORMAL,
    15,
    Color::fromHex(0x28323A)
    );

const double kInstructionHeight = 34;

struct Key {
    GRectangle bounds;
    bool isWhite;
    string label;
    int stepsUp;
    StringInstrument instrument;
};

const Color kWhiteKeyColor = Color::WHITE();
const Color kBlackKeyColor = Color::BLACK();
const Color kActiveKeyColor = Color::fromHex(0x46B982);

class GUI : public ProblemHandler {
public:
    GUI(GWindow& window) : ProblemHandler(window) {
        AudioSystem::setSampleRate(44100);

        loadKeys();
        computeBounds();
        recomputeCenter();

        volumeLabel = new GLabel("Master volume");
        volumeSlider = new GSlider(0, 100, 70);

        tuningLabel = new GLabel("A4 tuning (Hz)");
        tuningSlider = new GSlider(400, 480, 440);

        transposeLabel = new GLabel("Transpose (semitones)");
        transposeSlider = new GSlider(-12, 12, 0);

        playPauseButton = new GButton("Pause");
        stopButton = new GButton("Stop / Silence");

        statusLabel = new GLabel(
            "Playing • A4 440 Hz • Transpose 0 semitones"
            );

        volumeLabel->setPreferredSize(112, 40);
        volumeSlider->setPreferredSize(190, 40);

        tuningLabel->setPreferredSize(112, 40);
        tuningSlider->setPreferredSize(170, 40);

        transposeLabel->setPreferredSize(155, 40);
        transposeSlider->setPreferredSize(160, 40);

        playPauseButton->setPreferredSize(105, 40);
        stopButton->setPreferredSize(145, 40);
        statusLabel->setPreferredSize(340, 40);

        auto addBottomControl = [this](GInteractor* control) {
            control->setFont("Arial-11");
            add(control, "SOUTH");
        };

        addBottomControl(volumeLabel);
        addBottomControl(volumeSlider);
        addBottomControl(tuningLabel);
        addBottomControl(tuningSlider);
        addBottomControl(transposeLabel);
        addBottomControl(transposeSlider);
        addBottomControl(playPauseButton);
        addBottomControl(stopButton);
        addBottomControl(statusLabel);

        volumeSlider->setActionListener([this] {
            volume.store(
                volumeSlider->getValue() / 100.0,
                memory_order_relaxed
                );
        });

        tuningSlider->setActionListener([this] {
            applyTuning();
        });

        transposeSlider->setActionListener([this] {
            applyTuning();
        });

        playPauseButton->setActionListener([this] {
            togglePlayback();
        });

        stopButton->setActionListener([this] {
            stopAndSilence();
        });

        window.setKeyListener([this](GEvent event) {
            if (!GThread::iAmRunningOnTheQtGuiThread()) {
                error("Keyboard event arrived on the wrong thread.");
            }

            keyEvent(event);
        });

        timer = new GTimer(16);
        timer->start();

        volume.store(0.70, memory_order_relaxed);

        mode = Mode::ACTIVE;

        startAudio();

        window.requestFocus();
        window.getCanvas()->requestFocus();
    }

    ~GUI() {
        AudioSystem::stop();
        audioRunning = false;

        GThread::runOnQtGuiThread([this] {
            window().setKeyListener([](GEvent) {});

            if (timer) {
                timer->stop();
                delete timer;
                timer = nullptr;
            }
        });
    }

    void timerFired() override {
        if (shouldRepaint) {
            shouldRepaint = false;
            requestRepaint();
        }
    }

    void repaint() override {
        window().clearCanvas();

        if (mode == Mode::ACTIVE) {
            drawKeyboard();
        } else {
            drawWaitingMessage();
        }
    }

    void keyEvent(GEvent event) {
        if (!GThread::iAmRunningOnTheQtGuiThread()) {
            error(
                "Keyboard event processing must occur on the Qt GUI thread."
                );
        }

        int keyCode = event.getKeyCode();
        char keyCharacter = static_cast<char>(keyCode);

        if (keyCharacter >= 'a' && keyCharacter <= 'z') {
            keyCharacter = static_cast<char>(
                toupper(static_cast<unsigned char>(keyCharacter))
                );
        }

        if (!letterToKey.containsKey(keyCharacter)) {
            return;
        }

        shared_ptr<Key> key = letterToKey[keyCharacter];

        if (event.getEventType() == KEY_PRESSED) {

            // Ignore automatic repeat events for an already-held key.
            if (physicalKeysDown.insert(keyCharacter).second) {
                pendingPlucks[key->label]->store(
                    true,
                    memory_order_relaxed
                    );
            }

            physicalActive.add(key->label);
            active.add(key->label);

            shouldRepaint = true;
        }
        else if (event.getEventType() == KEY_RELEASED) {

            physicalKeysDown.erase(keyCharacter);
            physicalActive.remove(key->label);

            if (mouseHeldKey != key->label) {
                active.remove(key->label);
            }

            shouldRepaint = true;
        }
    }

    void mousePressed(double x, double y) override {
        mode = Mode::ACTIVE;

        window().requestFocus();
        window().getCanvas()->requestFocus();

        playMouseKeyAt(x, y);
        shouldRepaint = true;
    }

    void mouseDragged(double x, double y) override {
        playMouseKeyAt(x, y);
    }

    void mouseReleased(double, double) override {
        releaseMouseKey();
    }

    void windowResized() override {
        recomputeCenter();
        requestRepaint();
    }

private:
    enum class Mode {
        WAITING,
        ACTIVE
    };

    void loadKeys() {
        ifstream input(kKeyboardFile);

        if (!input) {
            error("Cannot open keyboard file for reading.");
        }

        string keyText;
        int stepsUp;
        double x, y, width, height;
        bool isWhite;

        while (input >> keyText
               >> stepsUp
               >> x
               >> y
               >> width
               >> height
               >> boolalpha
               >> isWhite) {

            double frequency =
                kDefaultConcertA * pow(2.0, (3 + stepsUp) / 12.0);

            auto key = make_shared<Key>(
                Key{
                    {x, y, width, height},
                    isWhite,
                    keyText,
                    stepsUp,
                    StringInstrument(frequency)
                }
                );

            keys += key;

            letterToKey[keyText[0]] = key;

            pendingPlucks[keyText] =
                make_shared<atomic<bool>>(false);
        }
    }

    void computeBounds() {
        keyboardWidth = 0;
        keyboardHeight = 0;

        for (auto key : keys) {
            keyboardWidth = max(
                keyboardWidth,
                key->bounds.x + key->bounds.width
                );

            keyboardHeight = max(
                keyboardHeight,
                key->bounds.y + key->bounds.height
                );
        }
    }

    void recomputeCenter() {
        instructionBounds = {
            0,
            window().getCanvasHeight() - kInstructionHeight,
            window().getCanvasWidth(),
            kInstructionHeight
        };

        auto bounds = canvasBounds();
        bounds.height -= kInstructionHeight;

        baseX =
            (bounds.width - keyboardWidth * kKeyboardScale) / 2.0;

        baseY =
            (bounds.height - keyboardHeight * kKeyboardScale) / 2.0;
    }

    void playMouseKeyAt(double x, double y) {
        if (mode != Mode::ACTIVE) {
            return;
        }

        double localX = (x - baseX) / kKeyboardScale;
        double localY = (y - baseY) / kKeyboardScale;

        shared_ptr<Key> hit;

        // Search backwards so black keys receive priority.
        for (int i = keys.size() - 1; i >= 0; --i) {
            auto key = keys[i];
            const GRectangle& box = key->bounds;

            if (localX >= box.x &&
                localX < box.x + box.width &&
                localY >= box.y &&
                localY < box.y + box.height) {

                hit = key;
                break;
            }
        }

        if (!hit) {
            releaseMouseKey();
            return;
        }

        if (mouseHeldKey == hit->label) {
            return;
        }

        releaseMouseKey();

        mouseHeldKey = hit->label;

        pendingPlucks[hit->label]->store(
            true,
            memory_order_relaxed
            );

        active.add(hit->label);

        shouldRepaint = true;
    }

    void releaseMouseKey() {
        if (mouseHeldKey.empty()) {
            return;
        }

        if (!physicalActive.contains(mouseHeldKey)) {
            active.remove(mouseHeldKey);
        }

        mouseHeldKey.clear();
        shouldRepaint = true;
    }

    // Start the continuous piano audio stream.
    void startAudio() {
        AudioSystem::stop();

        AudioSystem::play([this](double* buffer, int toRead) {
            const double gain =
                volume.load(memory_order_relaxed);

            const int keyCount = keys.size();

            // Poll pending key presses in small sample blocks.
            constexpr int kPluckCheckInterval = 64;

            for (int blockStart = 0;
                 blockStart < toRead;
                 blockStart += kPluckCheckInterval) {

                // Process newly pressed physical or mouse piano keys.
                for (int j = 0; j < keyCount; j++) {
                    auto key = keys[j];

                    auto pending = pendingPlucks[key->label];

                    if (pending->exchange(
                            false,
                            memory_order_relaxed)) {

                        key->instrument.pluck();
                    }
                }

                const int blockEnd = min(
                    blockStart + kPluckCheckInterval,
                    toRead
                    );

                // Generate the next audio samples.
                for (int i = blockStart; i < blockEnd; i++) {
                    Sample mixed = 0.0;

                    for (int j = 0; j < keyCount; j++) {
                        mixed += keys[j]->instrument.nextSample();
                    }

                    buffer[i] = tanh(mixed * gain * 5.0);
                }
            }
        });

        audioRunning = true;

        playPauseButton->setText("Pause");

        updateStatus();
    }

    // Stop the continuous audio stream.
    void stopAudio() {
        if (audioRunning) {
            AudioSystem::stop();
        }

        audioRunning = false;

        if (playPauseButton) {
            playPauseButton->setText("Play");
        }
    }

    void togglePlayback() {
        if (audioRunning) {
            stopAudio();
        } else {
            startAudio();
        }

        updateStatus();
    }

    void stopAndSilence() {
        stopAudio();

        for (auto key : keys) {
            key->instrument.silence();

            pendingPlucks[key->label]->store(
                false,
                memory_order_relaxed
                );
        }

        active.clear();
        physicalActive.clear();
        physicalKeysDown.clear();
        mouseHeldKey.clear();

        shouldRepaint = true;

        updateStatus();
    }

    void applyTuning() {
        bool resumeAfterChange = audioRunning;

        stopAudio();

        const int semitones = transposeSlider->getValue();

        concertA = tuningSlider->getValue();

        for (auto key : keys) {
            double frequency =
                concertA * pow(
                    2.0,
                    (3 + key->stepsUp + semitones) / 12.0
                    );

            key->instrument = StringInstrument(frequency);

            if (active.contains(key->label)) {
                key->instrument.pluck();
            }
        }

        if (resumeAfterChange) {
            startAudio();
        }

        updateStatus();
    }

    void updateStatus() {
        const string state =
            audioRunning ? "Playing" : "Paused";

        statusLabel->setText(
            state +
            " • A4 " +
            to_string(static_cast<int>(concertA)) +
            " Hz • Transpose " +
            to_string(transposeSlider->getValue()) +
            " semitones • Click keys or use A–' keys"
            );
    }

    void drawKeyboard() {
        for (const auto& key : keys) {
            Color color;

            if (active.contains(key->label)) {
                color = kActiveKeyColor;
            }
            else if (key->isWhite) {
                color = kWhiteKeyColor;
            }
            else {
                color = kBlackKeyColor;
            }

            GRectangle bounds = key->bounds;

            bounds.x = baseX + bounds.x * kKeyboardScale;
            bounds.y = baseY + bounds.y * kKeyboardScale;

            bounds.width *= kKeyboardScale;
            bounds.height *= kKeyboardScale;

            window().setColor(color.toRGB());
            window().fillRect(bounds);

            window().setColor(Color::BLACK().toRGB());
            window().drawRect(bounds);

            auto render = TextRender::construct(
                key->label,
                bounds,
                kKeyFont
                );

            render->alignCenterHorizontally();
            render->alignBottom();
            render->draw(window());
        }

        auto render = TextRender::construct(
            "Click and hold a piano key, or use "
            "A S D F G H J K L ; ' and W E T Y U O P",
            instructionBounds,
            kInstructionFont
            );

        render->alignCenterHorizontally();
        render->alignCenterVertically();
        render->draw(window());
    }

    void drawWaitingMessage() {
        auto render = TextRender::construct(
            "Click the keyboard area to activate the instrument.",
            canvasBounds(),
            kKeyFont
            );

        render->alignCenterVertically();
        render->alignCenterHorizontally();
        render->draw(window());
    }

    // Keyboard dimensions and drawing positions.
    double keyboardWidth = 0;
    double keyboardHeight = 0;
    double baseX = 0;
    double baseY = 0;

    double concertA = kDefaultConcertA;

    GRectangle instructionBounds;

    // Piano key collection and input mappings.
    Vector<shared_ptr<Key>> keys;

    Map<char, shared_ptr<Key>> letterToKey;
    Map<string, shared_ptr<atomic<bool>>> pendingPlucks;

    Set<string> active;
    Set<string> physicalActive;

    set<char> physicalKeysDown;

    string mouseHeldKey;

    // GUI update timer.
    GTimer* timer = nullptr;

    Mode mode = Mode::ACTIVE;

    // Audio and GUI state.
    atomic<double> volume{0.70};

    bool audioRunning = false;
    bool shouldRepaint = false;

    // GUI controls.
    GLabel* volumeLabel = nullptr;
    GSlider* volumeSlider = nullptr;

    GLabel* tuningLabel = nullptr;
    GSlider* tuningSlider = nullptr;

    GLabel* transposeLabel = nullptr;
    GSlider* transposeSlider = nullptr;

    GButton* playPauseButton = nullptr;
    GButton* stopButton = nullptr;

    GLabel* statusLabel = nullptr;
};
}

GRAPHICS_HANDLER("StringInstrument", GWindow& window) {
    return make_shared<GUI>(window);
}
