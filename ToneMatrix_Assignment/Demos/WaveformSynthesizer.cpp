#include "WaveformSynthesizer.h"
#include <algorithm>
#include <cmath>

namespace {
    const double kTwoPi = 6.28318530717958647692;
}

WaveformSynthesizer::WaveformSynthesizer(int sampleRate)
    : _sampleRate(sampleRate > 0 ? sampleRate : 44100) {
}

void WaveformSynthesizer::setFrequency(double hertz) {
    double upperLimit = _sampleRate / 2.0;
    double lowerLimit = std::min(20.0, _sampleRate / 4.0);
    if (!std::isfinite(hertz)) hertz = 440.0;
    _frequency.store(std::max(lowerLimit, std::min(hertz, upperLimit)));
}

void WaveformSynthesizer::setAmplitude(double level) {
    if (!std::isfinite(level)) level = 0.0;
    _amplitude.store(std::max(0.0, std::min(level, 1.0)));
}

void WaveformSynthesizer::setShape(Shape selectedShape) {
    switch (selectedShape) {
        case Shape::SINE:
        case Shape::SQUARE:
        case Shape::TRIANGLE:
        case Shape::SAWTOOTH:
            _shape.store(static_cast<int>(selectedShape));
            break;
        default:
            _shape.store(static_cast<int>(Shape::SINE));
            break;
    }
}

double WaveformSynthesizer::frequency() const {
    return _frequency.load();
}

double WaveformSynthesizer::amplitude() const {
    return _amplitude.load();
}

WaveformSynthesizer::Shape WaveformSynthesizer::shape() const {
    return static_cast<Shape>(_shape.load());
}

Sample WaveformSynthesizer::nextSample() {
    const double frequencyNow = _frequency.load();
    const double amplitudeNow = _amplitude.load();
    const Shape shapeNow = static_cast<Shape>(_shape.load());

    double result = amplitudeNow * valueAt(_phase, shapeNow);
    _phase += frequencyNow / static_cast<double>(_sampleRate);
    if (_phase >= 1.0) _phase -= std::floor(_phase);
    _publishedPhase.store(_phase, std::memory_order_relaxed);
    return result;
}

double WaveformSynthesizer::preview(double phase) const {
    phase -= std::floor(phase);
    return _amplitude.load() * valueAt(phase, shape());
}

double WaveformSynthesizer::publishedPhase() const {
    return _publishedPhase.load(std::memory_order_relaxed);
}

void WaveformSynthesizer::reset() {
    _phase = 0.0;
    _publishedPhase.store(0.0, std::memory_order_relaxed);
}

double WaveformSynthesizer::valueAt(double phase, Shape selectedShape) const {
    switch (selectedShape) {
        case Shape::SINE:
            return std::sin(kTwoPi * phase);
        case Shape::SQUARE:
            return phase < 0.5 ? 1.0 : -1.0;
        case Shape::TRIANGLE:
            return 1.0 - 4.0 * std::abs(phase - 0.5);
        case Shape::SAWTOOTH:
            return 2.0 * phase - 1.0;
    }
    return 0.0;
}

/* Focused tests for the four oscillator shapes. */
#include "GUI/SimpleTest.h"
#include <cmath>

STUDENT_TEST("Waveform oscillator produces the four expected shapes") {
    WaveformSynthesizer synth(4);
    synth.setFrequency(1.0);
    synth.setAmplitude(1.0);

    synth.setShape(WaveformSynthesizer::Shape::SINE);
    EXPECT_LESS_THAN(std::abs(static_cast<double>(synth.nextSample())), 0.000001);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), 1.0);

    synth.reset();
    synth.setShape(WaveformSynthesizer::Shape::SQUARE);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), 1.0);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), 1.0);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), -1.0);

    synth.reset();
    synth.setShape(WaveformSynthesizer::Shape::TRIANGLE);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), -1.0);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), 0.0);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), 1.0);

    synth.reset();
    synth.setShape(WaveformSynthesizer::Shape::SAWTOOTH);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), -1.0);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), -0.5);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), 0.0);
    EXPECT_EQUAL(static_cast<double>(synth.nextSample()), 0.5);
}

STUDENT_TEST("Waveform oscillator clamps amplitude and frequency safely") {
    WaveformSynthesizer synth(44100);
    synth.setFrequency(100000.0);
    synth.setAmplitude(2.0);
    EXPECT_EQUAL(synth.frequency(), 22050.0);
    EXPECT_EQUAL(synth.amplitude(), 1.0);

    synth.setAmplitude(-1.0);
    EXPECT_EQUAL(synth.amplitude(), 0.0);
}


STUDENT_TEST("Published oscillator phase advances for the live display") {
    WaveformSynthesizer synth(4);
    synth.setFrequency(1.0);
    synth.setAmplitude(1.0);

    synth.nextSample();
    EXPECT_EQUAL(synth.publishedPhase(), 0.25);
    synth.nextSample();
    EXPECT_EQUAL(synth.publishedPhase(), 0.50);

    synth.reset();
    EXPECT_EQUAL(synth.publishedPhase(), 0.0);
}

STUDENT_TEST("Waveform oscillator falls back safely for an invalid shape") {
    WaveformSynthesizer synth(44100);
    synth.setShape(static_cast<WaveformSynthesizer::Shape>(99));
    EXPECT_EQUAL(static_cast<int>(synth.shape()),
                 static_cast<int>(WaveformSynthesizer::Shape::SINE));
}
