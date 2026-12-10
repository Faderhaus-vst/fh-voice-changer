#include "VoiceChangerProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VoiceChangerProcessor(); }
