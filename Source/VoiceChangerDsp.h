#pragma once

// FH Voice Changer: Tonhöhe (±24 Halbtöne) und Formanten (±12) getrennt per PSOLA, dazu ein Charakter-Modus:
//   Clean      - nur Pitch/Formant
//   Robot      - monotone Tonhöhe (C3 + Pitch) und Ringmodulator
//   Monster    - Sub-Oktave als zweite Stimme, Verzerrung, Bässe
//   Chipmunk   - Höhen und schnelles Flattern
//   Gender     - Klangfarbe folgt der Formant-Richtung (heller/dunkler), etwas Luft
//   Radio      - Telefon-Band 400 Hz-3 kHz, Verzerrung, Knistern
//   Alien      - schnelles Pitch-Wobble, Ringmodulator hoch, Kammfilter mit Stereo-Breite
// "Character" (0..1) bestimmt, wie stark der Modus wirkt. Latenz 25 ms. Ohne JUCE-Processor.

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>
#include "PsolaEngine.h"
#include "Svf.h"

class VoiceChangerDsp
{
public:
    enum class Mode { clean = 0, robot, monster, chipmunk, gender, radio, alien, numModes };

    struct Settings
    {
        float pitchSt = 0.0f;       // -24..24
        float formantSt = 0.0f;     // -12..12
        Mode mode = Mode::clean;
        float character = 0.5f;     // 0..1
        float mix = 1.0f;           // 0 = trocken (um die Latenz verzögert)
        float outputDb = 0.0f;
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>&, const Settings&);

    int getLatencySamples() const noexcept { return engine.getLatency(); }

    // Anzeige
    float getInputPitch() const noexcept  { return inPitch.load(); }
    float getOutputPitch() const noexcept { return outPitch.load(); }
    float getLevel() const noexcept       { return level.load(); }

private:
    void setupFilters (const Settings&);

    double sr = 48000.0;
    fhvox::PsolaEngine engine;
    std::array<fhvox::PsolaEngine::Voice, fhvox::PsolaEngine::maxStreams> voices {};
    std::vector<float> dryL, dryR, combL, combR;
    int dryPos = 0, combPos = 0;
    double ringPhase = 0.0, lfoPhase = 0.0;
    int controlCount = 0;
    Svf hp1, hp2, lp1, lp2, shelf, tilt;
    float lastChar = -1.0f, lastFormant = -100.0f;
    int lastMode = -1;
    juce::Random rng { 99 };
    float crackle = 0.0f;
    juce::SmoothedValue<float> mixSmooth { 1.0f }, outSmooth { 1.0f }, charSmooth { 0.5f };
    bool firstBlock = true;

    std::atomic<float> inPitch { 0.0f }, outPitch { 0.0f }, level { 0.0f };
};
