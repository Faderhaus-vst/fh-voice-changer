// Messprogramm für FH Voice Changer - prüft die DSP-Klasse direkt (ohne Host).
#include "VoiceChangerDsp.h"
#include "PbTest.h"

using namespace juce;

namespace
{
    constexpr double sr = 48000.0;
    constexpr int block = 512;

    void run (VoiceChangerDsp& dsp, pbtest::Buffer& io, const VoiceChangerDsp::Settings& s)
    {
        for (int start = 0; start < io.getNumSamples(); start += block)
        {
            AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), start, jmin (block, io.getNumSamples() - start));
            dsp.process (view, s);
        }
    }

    float hz (double note) { return (float) (440.0 * std::pow (2.0, (note - 69.0) / 12.0)); }

    pbtest::Buffer voiceTone (double note, double seconds, double note2 = -1.0)
    {
        auto b = pbtest::silence (seconds, sr);
        double ph = 0.0;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double nn = (note2 >= 0.0 && i > b.getNumSamples() / 2) ? note2 : note;
            ph += hz (nn) / sr;
            float v = 0.0f;
            for (int h = 1; h <= 8; ++h)
                v += (0.3f / (float) h) * (float) std::sin (MathConstants<double>::twoPi * ph * h);
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        return b;
    }

    /** Künstlicher Vokal: Pulsfolge durch Formant-Resonatoren (700 / 1200 Hz). */
    pbtest::Buffer vowelTone (double note, double seconds)
    {
        auto b = pbtest::silence (seconds, sr);
        Svf r1, r2;
        r1.set (Svf::Mode::bandpass, 700.0, 6.0, 0.0, sr);
        r2.set (Svf::Mode::bandpass, 1200.0, 8.0, 0.0, sr);
        const int period = (int) std::round (sr / hz (note));
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float p = i % period == 0 ? 1.0f : 0.0f;
            const float y = 1.5f * (r1.process (p) + 0.7f * r2.process (p));
            b.setSample (0, i, y);
            b.setSample (1, i, y);
        }
        return b;
    }

    float mag (const pbtest::Buffer& b, double f, int start, int len = -1) { return pbtest::magnitudeAt (b, f, sr, 0, start, len); }

    /** Schwerpunkt des Spektrums 200 Hz..8 kHz (grob, über einzelne Frequenzen). */
    float centroid (const pbtest::Buffer& b, int start)
    {
        double num = 0.0, den = 0.0;
        for (double f = 200.0; f < 8000.0; f *= 1.02)
        {
            const double m = mag (b, f, start);
            num += f * m * m;
            den += m * m;
        }
        return (float) (num / jmax (1.0e-12, den));
    }
}

int main()
{
    pbtest::Report r ("FH Voice Changer");
    const int start = (int) (0.4 * sr);

    //--- 1. Pitch ----------------------------------------------------------------------------
    for (float st : { 12.0f, -12.0f, 7.0f, 24.0f, -24.0f })
    {
        VoiceChangerDsp dsp;
        dsp.prepare (sr, block, 2);
        VoiceChangerDsp::Settings s;
        s.pitchSt = st;
        auto x = voiceTone (57, 1.2);
        run (dsp, x, s);
        const float target = hz (57 + st), wrong = hz (57);
        bool ok = false;
        if (st > -13.0f)
            ok = mag (x, target, start) > 3.0f * mag (x, wrong * 1.06f, start) && mag (x, target, start) > 0.02f;
        else
            // sehr tief (55 Hz): PSOLA-Ausgang liegt auf dem 55-Hz-Obertonraster (3. Oberton da, Zwischenfrequenz nicht)
            ok = mag (x, target * 3.0f, start) > 3.0f * mag (x, target * 3.5f, start) && mag (x, target * 3.0f, start) > 0.005f;
        r.check (ok, "Pitch " + String (st, 0) + " st: A3 wird zu " + pbtest::fmt (target, 1) + " Hz");
    }

    //--- 2. Formant getrennt von der Tonhöhe -------------------------------------------------
    {
        VoiceChangerDsp up, down;
        up.prepare (sr, block, 2);
        down.prepare (sr, block, 2);
        VoiceChangerDsp::Settings s;
        s.formantSt = 8.0f;
        auto a = vowelTone (50, 1.2);
        run (up, a, s);
        s.formantSt = -8.0f;
        auto b = vowelTone (50, 1.2);
        run (down, b, s);
        const float ca = centroid (a, start), cb = centroid (b, start);
        r.check (ca > cb * 1.4f, "Formant +8 gegen -8: Klangschwerpunkt " + pbtest::fmt (ca, 0) + " Hz gegen " + pbtest::fmt (cb, 0) + " Hz");
        r.check (mag (a, hz (50), start) > 3.0f * mag (a, hz (51), start), "Formant ändert die Tonhöhe nicht (D3 bleibt D3)");
    }

    //--- 3. Robot: monoton ----------------------------------------------------------------------
    {
        VoiceChangerDsp dsp;
        dsp.prepare (sr, block, 2);
        VoiceChangerDsp::Settings s;
        s.mode = VoiceChangerDsp::Mode::robot;
        s.character = 0.0f;   // ohne Ringmodulator: reine Monotonie
        auto x = voiceTone (57, 2.0, 62);   // A3, dann D4
        run (dsp, x, s);
        const int len = (int) (0.5 * sr);
        const bool first = mag (x, hz (48), (int) (0.4 * sr), len) > 3.0f * mag (x, hz (57), (int) (0.4 * sr), len);
        const bool second = mag (x, hz (48), (int) (1.4 * sr), len) > 3.0f * mag (x, hz (62), (int) (1.4 * sr), len);
        r.check (first && second, "Robot: A3 und D4 werden beide zu C3 (monoton)");
    }

    //--- 4. Radio: Telefonband ------------------------------------------------------------
    {
        VoiceChangerDsp dsp;
        dsp.prepare (sr, block, 2);
        VoiceChangerDsp::Settings s;
        s.mode = VoiceChangerDsp::Mode::radio;
        s.character = 0.7f;
        auto x = voiceTone (40, 1.2);   // E2, Grundton 82 Hz
        const auto ref = x;
        run (dsp, x, s);
        const float lowIn = mag (ref, hz (40), start - 1200), lowOut = mag (x, hz (40), start);
        r.check (lowOut < lowIn * 0.05f, "Radio: Grundton 82 Hz um " + pbtest::fmt (pbtest::toDb (lowIn / jmax (1.0e-9f, lowOut)), 1) + " dB abgesenkt");
    }

    //--- 5. Monster: Sub-Oktave ----------------------------------------------------------
    {
        VoiceChangerDsp dsp;
        dsp.prepare (sr, block, 2);
        VoiceChangerDsp::Settings s;
        s.mode = VoiceChangerDsp::Mode::monster;
        s.character = 1.0f;
        auto x = voiceTone (57, 1.2);
        run (dsp, x, s);
        r.check (mag (x, hz (45), start) > 0.02f, "Monster: Oktave darunter (A2) ist da");
    }

    //--- 6. Mix 0 / Latenz, keine NaN ---------------------------------------------------------
    {
        VoiceChangerDsp dsp;
        dsp.prepare (sr, block, 2);
        VoiceChangerDsp::Settings s;
        s.mix = 0.0f;
        s.pitchSt = 12.0f;
        s.mode = VoiceChangerDsp::Mode::alien;
        auto x = pbtest::noise (0.5, sr, 0.5f);
        const auto ref = x;
        run (dsp, x, s);
        const int lat = dsp.getLatencySamples();
        float diff = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = lat; i < x.getNumSamples(); ++i)
                diff = jmax (diff, std::abs (x.getSample (ch, i) - ref.getSample (ch, i - lat)));
        r.check (diff == 0.0f, "Mix 0: Ausgang = Eingang um " + String (lat) + " Samples (25 ms) verzögert (Abweichung " + pbtest::fmt (diff, 9) + ")");

        bool finite = true;
        for (int m = 0; m < 7; ++m)
            for (float ch : { 0.0f, 1.0f })
            {
                VoiceChangerDsp d;
                d.prepare (sr, block, 2);
                VoiceChangerDsp::Settings t;
                t.mode = (VoiceChangerDsp::Mode) m;
                t.character = ch;
                t.pitchSt = m % 2 == 0 ? 24.0f : -24.0f;
                t.formantSt = m % 2 == 0 ? -12.0f : 12.0f;
                t.outputDb = 12.0f;
                auto a = pbtest::noise (0.3, sr, 1.0f, 2, m + 3);
                run (d, a, t);
                auto b = voiceTone (36 + m * 6, 0.3);
                run (d, b, t);
                finite = finite && pbtest::allFinite (a) && pbtest::allFinite (b);
            }
        r.check (finite, "keine NaN/Inf: alle 7 Modi, Charakter 0/100 %, Pitch ±24, Formant ±12, Rauschen und Töne");

        VoiceChangerDsp q;
        q.prepare (sr, block, 2);
        auto z = pbtest::silence (0.5, sr);
        VoiceChangerDsp::Settings t;
        t.mode = VoiceChangerDsp::Mode::monster;
        run (q, z, t);
        r.check (pbtest::peak (z) < 1.0e-5f, "Stille bleibt still (Monster)");
    }

    return r.finish();
}
