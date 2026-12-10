#pragma once

#include "PbPlugin.h"
#include "VoiceChangerDsp.h"

/** FH Voice Changer: Pitch und Formant getrennt, sieben Charakter-Modi. Latenz 25 ms (gemeldet). */
class VoiceChangerProcessor : public pb::Processor
{
public:
    VoiceChangerProcessor() : pb::Processor (createLayout()) {}

    static const juce::StringArray& modeKeys()
    {
        static const juce::StringArray k { "choice.mode.clean", "choice.mode.robot", "choice.mode.monster", "choice.mode.chipmunk",
                                           "choice.mode.gender", "choice.mode.radio", "choice.mode.alien" };
        return k;
    }

    static pb::Layout createLayout()
    {
        pb::Layout l;
        l.add (pb::floatParam ("pitch", "param.pitch", -24.0f, 24.0f, 0.0f, "st", 0.0f, 1));
        l.add (pb::floatParam ("formant", "param.formant", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1));
        l.add (pb::choiceParam ("mode", "param.mode", modeKeys(), 0));
        l.add (pb::percentParam ("character", "param.character", 0.5f));
        l.add (pb::percentParam ("mix", "param.mix", 1.0f));
        l.add (pb::dbParam ("output", "param.output", -24.0f, 12.0f, 0.0f));
        return l;
    }

    juce::StringArray getEditorParameters() const override { return { "mix" }; }
    juce::Colour getPluginColour() const override { return juce::Colour (0xffb5f23a); }
    juce::AudioProcessorEditor* createEditor() override;

    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "cat.creature", "preset.robot",       { { "mode", 1 }, { "pitch", 0 }, { "character", 70 } } },
            { "cat.creature", "preset.deepMonster", { { "mode", 2 }, { "pitch", -9 }, { "formant", -5 }, { "character", 70 } } },
            { "cat.creature", "preset.chipmunk",    { { "mode", 3 }, { "pitch", 9 }, { "formant", 6 }, { "character", 40 } } },
            { "cat.creature", "preset.alien",       { { "mode", 6 }, { "pitch", 3 }, { "formant", 4 }, { "character", 70 } } },
            { "cat.human",    "preset.femaleToMale", { { "mode", 4 }, { "pitch", -5 }, { "formant", -3 }, { "character", 60 } } },
            { "cat.human",    "preset.maleToFemale", { { "mode", 4 }, { "pitch", 5 }, { "formant", 2.5f }, { "character", 60 } } },
            { "cat.human",    "preset.giantKid",    { { "mode", 0 }, { "pitch", 7 }, { "formant", -4 } } },
            { "cat.device",   "preset.walkieTalkie", { { "mode", 5 }, { "character", 70 } } },
            { "cat.device",   "preset.oldPhone",    { { "mode", 5 }, { "character", 35 }, { "formant", 1 } } },
        };
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
        setDspLatency (dsp.getLatencySamples());
    }
    void resetDsp() override { dsp.reset(); }
    void processDsp (juce::AudioBuffer<float>& buffer) override { dsp.process (buffer, settings()); }

    VoiceChangerDsp::Settings settings() const
    {
        VoiceChangerDsp::Settings s;
        s.pitchSt = param ("pitch");
        s.formantSt = param ("formant");
        s.mode = (VoiceChangerDsp::Mode) juce::jlimit (0, 6, juce::roundToInt (param ("mode")));
        s.character = param ("character");
        s.mix = param ("mix");
        s.outputDb = param ("output");
        return s;
    }

    const VoiceChangerDsp& getDsp() const noexcept { return dsp; }

private:
    VoiceChangerDsp dsp;
};
