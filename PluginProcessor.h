// ==============================================================================
// PluginProcessor.h - Simple VST2 Host (64-bit plugins only)
// ==============================================================================
#pragma once

#include <JuceHeader.h>

class VST2HostAudioProcessor : public juce::AudioProcessor
{
public:
    VST2HostAudioProcessor();
    ~VST2HostAudioProcessor() override;

    //==============================================================================
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "VST2 Host"; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    //==============================================================================
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    //==============================================================================
    // Plugin hosting functionality
    bool loadVST2Plugin(const juce::File& pluginFile);
    void unloadPlugin();
    bool isPluginLoaded() const;
    juce::String getLoadedPluginName() const;

    // Access to loaded plugin for editor
    juce::AudioPluginInstance* getLoadedPlugin() { return loadedPlugin.get(); }

    // Program/preset management
    int getNumPluginPrograms() const;
    void setPluginProgram(int index);
    juce::String getPluginProgramName(int index) const;

private:
    //==============================================================================
    juce::AudioPluginFormatManager formatManager;
    std::unique_ptr<juce::AudioPluginInstance> loadedPlugin;

    juce::CriticalSection pluginLock;
    juce::AudioBuffer<float> pluginBuffer;

    juce::String loadedPluginPath;
    juce::String loadedPluginName;

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VST2HostAudioProcessor)
};