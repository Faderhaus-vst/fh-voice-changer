#include "VoiceChangerDsp.h"

using namespace juce;

void VoiceChangerDsp::prepare (double sampleRate, int, int)
{
    sr = sampleRate;
    engine.prepare (sr, 2);
    dryL.assign ((size_t) engine.getLatency() + 1, 0.0f);
    dryR.assign ((size_t) engine.getLatency() + 1, 0.0f);
    combL.assign ((size_t) (0.03 * sr) + 2, 0.0f);
    combR.assign ((size_t) (0.03 * sr) + 2, 0.0f);
    mixSmooth.reset (sr, 0.03);
    outSmooth.reset (sr, 0.03);
    charSmooth.reset (sr, 0.05);
    reset();
}

void VoiceChangerDsp::reset()
{
    engine.reset();
    std::fill (dryL.begin(), dryL.end(), 0.0f);
    std::fill (dryR.begin(), dryR.end(), 0.0f);
    std::fill (combL.begin(), combL.end(), 0.0f);
    std::fill (combR.begin(), combR.end(), 0.0f);
    dryPos = combPos = 0;
    ringPhase = lfoPhase = 0.0;
    controlCount = 0;
    for (auto* f : { &hp1, &hp2, &lp1, &lp2, &shelf, &tilt })
        f->reset();
    lastMode = -1;
    crackle = 0.0f;
    firstBlock = true;
}

void VoiceChangerDsp::setupFilters (const Settings& s)
{
    const int mode = (int) s.mode;
    if (mode == lastMode && s.character == lastChar && s.formantSt == lastFormant)
        return;
    lastMode = mode; lastChar = s.character; lastFormant = s.formantSt;
    const double c = s.character;

    switch (s.mode)
    {
        case Mode::radio:
            hp1.set (Svf::Mode::highpass, 250.0 + 250.0 * c, 0.8, 0.0, sr);
            hp2.set (Svf::Mode::highpass, 250.0 + 250.0 * c, 0.8, 0.0, sr);
            lp1.set (Svf::Mode::lowpass, 4500.0 - 1800.0 * c, 0.9, 0.0, sr);
            lp2.set (Svf::Mode::lowpass, 4500.0 - 1800.0 * c, 0.9, 0.0, sr);
            shelf.set (Svf::Mode::peak, 1500.0, 1.0, 6.0 * c, sr);
            break;
        case Mode::monster:
            shelf.set (Svf::Mode::lowShelf, 160.0, 0.7, 8.0 * c, sr);
            lp1.set (Svf::Mode::lowpass, 9000.0 - 4000.0 * c, 0.7, 0.0, sr);
            break;
        case Mode::chipmunk:
            shelf.set (Svf::Mode::highShelf, 4000.0, 0.7, 7.0 * c, sr);
            break;
        case Mode::gender:
            // Formant nach oben: heller und luftiger, nach unten: wärmer
            tilt.set (Svf::Mode::highShelf, 2500.0, 0.7, jlimit (-8.0, 8.0, (double) s.formantSt * 1.2 * c), sr);
            shelf.set (Svf::Mode::lowShelf, 200.0, 0.7, jlimit (-6.0, 6.0, -(double) s.formantSt * 0.8 * c), sr);
            break;
        case Mode::robot:
            shelf.set (Svf::Mode::peak, 2200.0, 1.5, 4.0 * c, sr);
            break;
        case Mode::alien:
            shelf.set (Svf::Mode::peak, 3000.0, 2.0, 5.0 * c, sr);
            break;
        case Mode::clean:
        case Mode::numModes:
            break;
    }
}

void VoiceChangerDsp::process (AudioBuffer<float>& io, const Settings& s)
{
    const int n = io.getNumSamples();
    const int chans = jmin (2, io.getNumChannels());
    if (n == 0 || chans == 0)
        return;

    setupFilters (s);
    mixSmooth.setTargetValue (jlimit (0.0f, 1.0f, s.mix));
    outSmooth.setTargetValue (Decibels::decibelsToGain (s.outputDb));
    charSmooth.setTargetValue (jlimit (0.0f, 1.0f, s.character));
    if (firstBlock)
    {
        mixSmooth.setCurrentAndTargetValue (mixSmooth.getTargetValue());
        outSmooth.setCurrentAndTargetValue (outSmooth.getTargetValue());
        charSmooth.setCurrentAndTargetValue (charSmooth.getTargetValue());
        firstBlock = false;
    }

    auto* l = io.getWritePointer (0);
    auto* r = io.getWritePointer (chans > 1 ? 1 : 0);
    const int lat = (int) dryL.size() - 1;
    const int controlEvery = jmax (16, (int) (0.002 * sr));
    const double formantFactor = std::pow (2.0, jlimit (-12.0f, 12.0f, s.formantSt) / 12.0);
    float peak = 0.0f;
    std::array<float, fhvox::PsolaEngine::maxStreams> out {};

    for (int i = 0; i < n; ++i)
    {
        const float ch = charSmooth.getNextValue();
        if (controlCount-- <= 0)
        {
            controlCount = controlEvery;
            auto& main = voices[0];
            main.active = true;
            main.formant = formantFactor;
            main.targetMidi = -1.0;
            main.shiftSt = jlimit (-24.0f, 24.0f, s.pitchSt);
            main.detuneCents = 0.0;
            if (s.mode == Mode::robot)
                main.targetMidi = 48.0 + std::round (s.pitchSt);            // monoton: C3 + Pitch
            if (s.mode == Mode::alien)
                main.detuneCents = 150.0 * ch * std::sin (lfoPhase);          // Wobble bis ±1,5 Halbtöne
            if (s.mode == Mode::chipmunk)
                main.detuneCents = 25.0 * ch * std::sin (lfoPhase * 1.7);

            auto& sub = voices[1];
            sub.active = s.mode == Mode::monster;
            sub.shiftSt = main.shiftSt - 12.0;
            sub.formant = formantFactor * 0.8;
            sub.targetMidi = -1.0;

            const double inP = engine.getPitch();
            inPitch.store ((float) inP);
            outPitch.store (inP > 0.0 ? (float) (main.targetMidi >= 0.0 ? main.targetMidi : inP + main.shiftSt) : 0.0f);
        }
        lfoPhase += MathConstants<double>::twoPi * (s.mode == Mode::alien ? 7.0 : 11.0) / sr;
        if (lfoPhase > MathConstants<double>::twoPi) lfoPhase -= MathConstants<double>::twoPi;

        const float inL = l[i], inR = chans > 1 ? r[i] : l[i];
        float dryMono = 0.0f;
        engine.processSample (0.5f * (inL + inR), voices.data(), out.data(), dryMono);
        float w = out[0];
        float wl = 0.0f, wr = 0.0f;

        switch (s.mode)
        {
            case Mode::robot:
            {
                ringPhase += MathConstants<double>::twoPi * (60.0 + 60.0 * ch) / sr;
                const float ring = (float) std::sin (ringPhase);
                w = w * (1.0f - ch) + w * ring * ch * 1.4f;
                w = shelf.process (w);
                break;
            }
            case Mode::monster:
            {
                w = w + out[1] * (0.4f + 0.6f * ch);
                const float drive = 1.0f + 6.0f * ch;
                w = std::tanh (w * drive) / std::tanh (drive) * 0.8f;
                w = lp1.process (shelf.process (w));
                break;
            }
            case Mode::chipmunk:
                w = shelf.process (w);
                break;
            case Mode::gender:
                w = tilt.process (shelf.process (w));
                w += (rng.nextFloat() * 2.0f - 1.0f) * std::abs (w) * 0.15f * ch * (s.formantSt > 0.0f ? 1.0f : 0.0f);
                break;
            case Mode::radio:
            {
                w = hp2.process (hp1.process (w));
                w = lp2.process (lp1.process (w));
                const float drive = 1.0f + 10.0f * ch;
                w = std::tanh (shelf.process (w) * drive) / std::tanh (drive) * 0.7f;
                if (rng.nextFloat() < 0.0004f * ch) crackle = 0.25f * ch;
                crackle *= 0.995f;
                w += (rng.nextFloat() * 2.0f - 1.0f) * (crackle + 0.004f * ch);
                break;
            }
            case Mode::alien:
            {
                ringPhase += MathConstants<double>::twoPi * (500.0 + 900.0 * ch) / sr;
                w = w * (1.0f - 0.6f * ch) + w * (float) std::sin (ringPhase) * 0.6f * ch;
                w = shelf.process (w);
                // Kammfilter, links und rechts verschieden (Breite)
                const int size = (int) combL.size();
                const int dl = (int) (0.0031 * sr), dr = (int) (0.0047 * sr);
                const float cl = combL[(size_t) ((combPos - dl + size) % size)];
                const float cr = combR[(size_t) ((combPos - dr + size) % size)];
                wl = w + 0.6f * ch * cl;
                wr = w + 0.6f * ch * cr;
                combL[(size_t) combPos] = wl * 0.5f;
                combR[(size_t) combPos] = wr * 0.5f;
                combPos = (combPos + 1) % size;
                break;
            }
            case Mode::clean:
            case Mode::numModes:
                break;
        }
        if (s.mode != Mode::alien)
            wl = wr = w;

        dryL[(size_t) dryPos] = inL;
        dryR[(size_t) dryPos] = inR;
        const int rd = (dryPos + 1) % (lat + 1);
        const float dL = dryL[(size_t) rd], dR = dryR[(size_t) rd];
        dryPos = rd;

        const float m = mixSmooth.getNextValue(), g = outSmooth.getNextValue();
        const float oL = (dL + (wl - dL) * m) * g, oR = (dR + (wr - dR) * m) * g;
        l[i] = chans > 1 ? oL : 0.5f * (oL + oR);
        if (chans > 1) r[i] = oR;
        peak = jmax (peak, std::abs (oL), std::abs (oR));
    }
    if (! std::isfinite (peak))
        reset();
    level.store (peak);
}
