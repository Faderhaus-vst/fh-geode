#include "GeodeProcessor.h"
#include "GeodeEditor.h"

juce::AudioProcessorEditor* GeodeProcessor::createEditor() { return new geodeui::Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GeodeProcessor(); }
