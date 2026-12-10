#include "VoiceChangerEditor.h"

using namespace juce;
using namespace fx;

namespace
{
    void setPalette()
    {
        palette().a = { Colour (0xffB5F23A), Colour (0xff5E8A08), Colour (0xff507408) };
        palette().b = { Colour (0xff36E0D0), Colour (0xff179488), Colour (0xff12776E) };
    }

    constexpr float SX = 16, SY = 60, SW = 420, SH = 420;
    constexpr float PX = SX + 30, PY = SY + 34, PW = SW - 60, PH = SH - 64;
    float fxPos (float f) { return PX + PW * (f + 12) / 24; }
    float pyPos (float p) { return PY + PH * (24 - p) / 48; }

    /** Gesichter: Outline auf 40 × 40, Strich 2 (Mockup FACE). */
    const char* faceSvg[] {
        "M20 4a16 16 0 1 0 0.01 0Z M14 16v2 M26 16v2 M13 24q7 7 14 0",
        "M8 11h24v22H8z M20 11V5 M20 4.5a1.5 1.5 0 1 0 0.01 0 M13 17h4v4h-4z M23 17h4v4h-4z M13 27h14 M16 27v3 M20 27v3 M24 27v3 M13 30h14 M5 19v6 M35 19v6",
        "M20 8a14 14 0 1 0 0.01 0Z M9 11l-3-7 7 4 M31 11l3-7-7 4 M12 17l6 3 M28 17l-6 3 M12 27l3-3 3 3 2-3 2 3 3-3 3 3",
        "M20 5a15 14 0 1 0 0.01 0Z M14 16v2 M26 16v2 M10 22a4 4 0 1 0 0.01 0 M30 22a4 4 0 1 0 0.01 0 M16 25q4 3 8 0 M18 26v5h4v-5",
        "M20 4a16 16 0 1 0 0.01 0Z M20 4v32 M14 16v2 M26 16v2 M13 24q7 7 14 0 M8 10q6-8 12-6 M28 13l3-3",
        "M12 11h16v25H12z M24 11V3 M16 16h8 M16 20h8 M16 24h8 M16 31h8",
        "M20 4c9 0 14 6 14 13 0 9-8 19-14 19S6 26 6 17C6 10 11 4 20 4Z M10 15q5 0 7 6-6 0-7-6Z M30 15q-5 0-7 6 6 0 7-6Z M17 29h6" };
    const char* modeIds[] { "clean", "robot", "monster", "chipmunk", "gender", "radio", "alien" };

    Rectangle<float> tile (int i) { return { 452.0f + (i % 4) * 125.0f, 60.0f + (float) (i / 4) * 128.0f, 117, 120 }; }
}

//==============================================================================
class VoiceChangerPage : public Page
{
public:
    explicit VoiceChangerPage (VoiceChangerProcessor& p) : proc (p), presets (p), bypass (p.params)
    {
        auto& st = p.params;
        demo = SystemStats::getEnvironmentVariable ("FH_SNAPSHOT", {}).isNotEmpty();
        if (demo) p.presets().loadFactory (2);   // Vorschaubild: Chipmunk (Pitch +9, Formant +6)
        setPalette();

        character = add (std::make_unique<Ring> (st, "character", "param.character"));
        character->format = [] (float v) { return pct (v * 100); };
        character->activity = [this] { return outMeter.value; };
        pitch = add (std::make_unique<Knob> (st, "pitch", "param.pitch", 56.0f, true));
        pitch->format = [] (float v) { return fx::st (v); };
        formant = add (std::make_unique<Knob> (st, "formant", "param.formant", 56.0f, true));
        formant->format = [] (float v) { return fx::st (v); };
        mix = add (std::make_unique<Knob> (st, "mix", "param.mix", 56.0f));
        mix->format = [] (float v) { return pct (v * 100); };
        output = add (std::make_unique<Knob> (st, "output", "param.output", 56.0f, true));
        output->format = [] (float v) { return db (v); };
        addAndMakeVisible (presets);
        addAndMakeVisible (bypass);

        const float KY = 446;
        character->place (514, KY);
        pitch->place (624, KY);
        formant->place (714, KY);
        mix->place (804, KY);
        output->place (894, KY);

        pitchParam = st.getParameter ("pitch");
        formantParam = st.getParameter ("formant");
        modeParam = st.getParameter ("mode");
    }

    void refresh() override
    {
        setPalette();
        inMeter.push (demo ? 0.4f : proc.getAndResetInputPeak());
        outMeter.push (demo ? 0.8f : proc.getAndResetOutputPeak());
        voiceHold.push (demo || inMeter.value > 0.0f);
        repaint();
    }

    void paint (Graphics& g) override
    {
        const auto& t = tok();
        const String latency = num (proc.getLatencySamples() * 1000.0 / (proc.getProcessingSampleRate() > 0 ? proc.getProcessingSampleRate() : 48000.0), 1) + " ms";
        paintHeader (g, "Voice Changer", bypass.bypassed() ? 0.0f : outMeter.value, latency);
        paintPad (g);
        paintReadout (g);
        paintTiles (g);
        groupHead (g, 452, 336, 492, T ("ui.controls"));
        paintFooter (g, { { "voice", voiceHold.on() } }, T ("ui.hint"), inMeter.value, outMeter.value);
        juce::ignoreUnused (t);
    }

    void paintOverChildren (Graphics& g) override
    {
        if (bypass.bypassed())
        {
            g.setColour (tok().bgBottom.withAlpha (0.6f));
            g.fillRect (0, 50, 960, 520);
        }
    }

    //--- Maus: Morph-Feld ziehen, Modus-Kacheln ----------------------------------------------
    void mouseDown (const MouseEvent& e) override
    {
        for (int i = 0; i < 7; ++i)
            if (tile (i).contains (e.position))
            {
                modeParam->beginChangeGesture();
                modeParam->setValueNotifyingHost (modeParam->convertTo0to1 ((float) i));
                modeParam->endChangeGesture();
                return;
            }
        if (Rectangle<float> (PX, PY, PW, PH).expanded (12).contains (e.position))
        {
            draggingPad = true;
            pitchParam->beginChangeGesture();
            formantParam->beginChangeGesture();
            mouseDrag (e);
        }
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (! draggingPad) return;
        float fv = jlimit (-12.0f, 12.0f, (e.position.x - PX) / PW * 24 - 12);
        float pv = jlimit (-24.0f, 24.0f, 24 - (e.position.y - PY) / PH * 48);
        if (! e.mods.isShiftDown()) { pv = std::round (pv); fv = std::round (fv * 2) / 2; }   // Halbtöne einrasten
        pitchParam->setValueNotifyingHost (pitchParam->convertTo0to1 (pv));
        formantParam->setValueNotifyingHost (formantParam->convertTo0to1 (fv));
    }
    void mouseUp (const MouseEvent&) override
    {
        if (! draggingPad) return;
        draggingPad = false;
        pitchParam->endChangeGesture();
        formantParam->endChangeGesture();
    }
    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (! Rectangle<float> (PX, PY, PW, PH).contains (e.position)) return;
        for (auto* p : { pitchParam, formantParam })
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
            p->endChangeGesture();
        }
    }

private:
    template <typename C> C* add (std::unique_ptr<C> c) { addAndMakeVisible (*c); auto* raw = c.get(); owned.emplace_back (std::move (c)); return raw; }

    void paintPad (Graphics& g)
    {
        const auto& t = tok();
        stage (g, { SX, SY, SW, SH }, T ("ui.pad"), false);
        const float pitchV = proc.param ("pitch"), formV = proc.param ("formant");
        g.setColour (t.dark ? Colour (0x38000000) : Colour (0x99ffffff));
        g.fillRoundedRectangle (PX, PY, PW, PH, 6);
        g.setColour (t.line);
        g.drawRoundedRectangle (PX + .5f, PY + .5f, PW - 1, PH - 1, 6, 1.0f);
        const float dx = fxPos (formV), dy = pyPos (pitchV), cx0 = fxPos (0), cy0 = pyPos (0);
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (Rectangle<float> (PX, PY, PW, PH).toNearestInt());
            g.setGradientFill (ColourGradient (A (t.dark ? .16f : .14f), dx, dy, A (0), dx + 120, dy, true));
            g.fillEllipse (dx - 120, dy - 120, 240, 240);
        }
        for (int f = -12; f <= 12; f += 3) { g.setColour (f == 0 ? t.line2 : t.grid); g.fillRect (fxPos ((float) f), PY, 1.0f, PH); }
        for (int p = -24; p <= 24; p += 6) { g.setColour (p == 0 ? t.line2 : t.grid); g.fillRect (PX, pyPos ((float) p), PW, 1.0f); }
        text (g, T ("ui.higher"), PX + PW / 2, PY - 8, 10, 700, t.muted, Anchor::middle, .14f, true);
        text (g, T ("ui.lower"), PX + PW / 2, PY + PH + 18, 10, 700, t.muted, Anchor::middle, .14f, true);
        {
            Graphics::ScopedSaveState ss (g);
            g.addTransform (AffineTransform::rotation (-MathConstants<float>::halfPi, PX - 10, PY + PH / 2));
            text (g, T ("ui.bigger"), PX - 10, PY + PH / 2, 10, 700, t.muted, Anchor::middle, .14f, true);
        }
        {
            Graphics::ScopedSaveState ss (g);
            g.addTransform (AffineTransform::rotation (MathConstants<float>::halfPi, PX + PW + 18, PY + PH / 2));
            text (g, T ("ui.smaller"), PX + PW + 18, PY + PH / 2, 10, 700, t.muted, Anchor::middle, .14f, true);
        }
        text (g, T ("ui.cTL"), PX + 8, PY + 18, 12, 600, t.faint);
        text (g, T ("ui.cTR"), PX + PW - 8, PY + 18, 12, 600, t.faint, Anchor::end);
        text (g, T ("ui.cBL"), PX + 8, PY + PH - 10, 12, 600, t.faint);
        text (g, T ("ui.cBR"), PX + PW - 8, PY + PH - 10, 12, 600, t.faint, Anchor::end);
        // Fadenkreuz von der Mitte zum Punkt
        g.setColour (A (t.dark ? .07f : .06f));
        g.fillRect (Rectangle<float> (Point<float> (cx0, cy0), Point<float> (dx, dy)));
        g.setColour (A (.6f));
        g.drawLine (cx0, dy, dx, dy, 1.5f);
        g.drawLine (dx, cy0, dx, dy, 1.5f);
        g.setColour (A (.18f));
        g.fillEllipse (dx - 26, dy - 26, 52, 52);
        g.setColour (t.thumb);
        g.fillEllipse (dx - 11, dy - 11, 22, 22);
        g.setColour (ACC());
        g.drawEllipse (dx - 11, dy - 11, 22, 22, 3.0f);
        g.fillEllipse (dx - 4, dy - 4, 8, 8);
        String chipText;
        if (roundToInt (proc.param ("mode")) == 1)   // Robot: Zielton C3 + Pitch
            chipText = "C3 " + sgn (pitchV, 0) + String::fromUTF8 (" \xe2\x86\x92 ") + noteName (48 + std::round (pitchV));
        else
            chipText = fx::st (pitchV) + " " + dot() + " F " + fx::st (formV);
        chip (g, dx, jmin (dy + 22, PY + PH - 26), chipText, Anchor::middle);
    }

    void paintReadout (Graphics& g)
    {
        const auto& t = tok();
        const auto& d = proc.getDsp();
        const float RY = 490;
        g.setColour (t.panel);
        g.fillRoundedRectangle (SX, RY, SW, 70, 12);
        g.setColour (t.line2);
        g.drawRoundedRectangle (SX + .5f, RY + .5f, SW - 1, 69, 12, 1.0f);
        const float inP = demo ? 57.0f : d.getInputPitch();
        const float outP = demo ? 57.0f + std::round (proc.param ("pitch")) : d.getOutputPitch();
        const String dash = String::fromUTF8 ("\xe2\x80\x93");
        text (g, T ("ui.yours"), SX + 16, RY + 22, 10.5f, 700, t.muted, Anchor::start, .14f, true);
        text (g, inP > 0 ? noteName (inP) : dash, SX + 16, RY + 54, 28, 700, ACC2T());
        Path arrow;
        arrow.startNewSubPath (SX + 150, RY + 44); arrow.lineTo (SX + 206, RY + 44);
        arrow.startNewSubPath (SX + 198, RY + 37); arrow.lineTo (SX + 207, RY + 44); arrow.lineTo (SX + 198, RY + 51);
        g.setColour (t.muted);
        g.strokePath (arrow, PathStrokeType (2, PathStrokeType::curved, PathStrokeType::rounded));
        text (g, T ("ui.becomes"), SX + 240, RY + 22, 10.5f, 700, t.muted, Anchor::start, .14f, true);
        text (g, outP > 0 ? noteName (outP) : dash, SX + 240, RY + 54, 28, 700, ACCT());
        voiceLine (g, SX + SW - 70, RY + 38, bypass.bypassed() ? 0.0f : outMeter.value, ACC(), 1.1f);
    }

    void paintTiles (Graphics& g)
    {
        const auto& t = tok();
        const int active = roundToInt (proc.param ("mode"));
        for (int i = 0; i < 7; ++i)
        {
            const auto r = tile (i);
            const bool on = i == active;
            g.setColour (on ? A (t.dark ? .14f : .10f) : t.panel);
            g.fillRoundedRectangle (r, 10);
            if (on)
            {
                g.setGradientFill (ColourGradient (A (.18f), r.getCentreX(), r.getY() + r.getHeight() * .3f, A (0),
                                                   r.getCentreX() + r.getWidth() * .7f, r.getY() + r.getHeight() * .3f, true));
                g.fillRoundedRectangle (r.reduced (1), 9);
            }
            g.setColour (on ? ACC() : t.line2);
            g.drawRoundedRectangle (r.reduced (on ? .75f : .5f), 10, on ? 1.5f : 1.0f);
            auto face = Drawable::parseSVGPath (faceSvg[i]);
            face.applyTransform (AffineTransform::translation (r.getX() + 38.5f, r.getY() + 20));
            g.setColour (on ? ACC() : t.muted);
            g.strokePath (face, PathStrokeType (2, PathStrokeType::curved, PathStrokeType::rounded));
            text (g, T (VoiceChangerProcessor::modeKeys()[i]), r.getX() + 58.5f, r.getY() + 98, 10.5f, 700,
                  on ? (t.dark ? ACC() : t.text) : t.muted, Anchor::middle, .13f, true);
        }
        // 8. Kachel: Beschreibung des aktiven Modus
        const auto r = tile (7);
        Path frame, dashed;
        frame.addRoundedRectangle (r.reduced (.5f), 10);
        const float d34[] { 3.0f, 4.0f };
        PathStrokeType (1.0f).createDashedStroke (dashed, frame, d34, 2);
        g.setColour (t.line);
        g.fillPath (dashed);
        const String id = modeIds[jlimit (0, 6, active)];
        text (g, T (VoiceChangerProcessor::modeKeys()[jlimit (0, 6, active)]), r.getX() + 12, r.getY() + 24, 13, 700, ACCT());
        text (g, T ("desc." + id + ".1"), r.getX() + 12, r.getY() + 46, 11.5f, 400, t.muted);
        text (g, T ("desc." + id + ".2"), r.getX() + 12, r.getY() + 61, 11.5f, 400, t.muted);
        text (g, T (active == 0 ? "desc.clean.3" : "desc.char.1"), r.getX() + 12, r.getY() + 86, 11.5f, 400, t.faint);
        text (g, T (active == 0 ? "desc.clean.4" : "desc.char.2"), r.getX() + 12, r.getY() + 101, 11.5f, 400, t.faint);
    }

    VoiceChangerProcessor& proc;
    bool demo = false, draggingPad = false;
    PresetBar presets;
    Bypass bypass;
    std::vector<std::unique_ptr<Component>> owned;
    Ring* character = nullptr;
    Knob *pitch = nullptr, *formant = nullptr, *mix = nullptr, *output = nullptr;
    RangedAudioParameter *pitchParam = nullptr, *formantParam = nullptr, *modeParam = nullptr;
    Meter inMeter, outMeter;
    Hold voiceHold;
};

AudioProcessorEditor* VoiceChangerProcessor::createEditor() { return new Editor (*this, std::make_unique<VoiceChangerPage> (*this)); }
