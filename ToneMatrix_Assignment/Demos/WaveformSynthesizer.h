#pragma once

#include "Demos/Sample.h"
#include <atomic>

/* A small real-time oscillator used by the Waveform Laboratory demo.
 * Its controls are atomic because the GUI thread updates them while the
 * audio callback reads them on the audio output thread.
 */
class WaveformSynthesizer {
public:
    enum class Shape { SINE = 0, SQUARE, TRIANGLE, SAWTOOTH };

    explicit WaveformSynthesizer(int sampleRate = 44100);

    void setFrequency(double hertz);
    void setAmplitude(double level);   // Normalized to the range [0, 1].
    void setShape(Shape shape);

    double frequency() const;
    double amplitude() const;
    Shape shape() const;

    Sample nextSample();
    double preview(double phase) const;
    double publishedPhase() const;
    void reset();

private:
    double valueAt(double phase, Shape shape) const;

    const int _sampleRate;
    std::atomic<double> _frequency{440.0};
    std::atomic<double> _amplitude{0.35};
    std::atomic<int> _shape{static_cast<int>(Shape::SINE)};
    double _phase = 0.0;  // Accessed only by the audio callback (or after it stops).
    std::atomic<double> _publishedPhase{0.0};
};
