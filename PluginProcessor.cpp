// ==============================================================================
// PluginProcessor.cpp - Simple VST2 Host (64-bit plugins only)
// ==============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
VST2HostAudioProcessor::VST2HostAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    // Add VST2 format support
    formatManager.addDefaultFormats();

    // Note: Requires VST2 SDK path set in Projucer or CMake
}

VST2HostAudioProcessor::~VST2HostAudioProcessor()
{
    unloadPlugin();
}

//==============================================================================
void VST2HostAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const juce::ScopedLock lock(pluginLock);

    pluginBuffer.setSize(2, samplesPerBlock);

    if (loadedPlugin != nullptr)
    {
        loadedPlugin->setPlayConfigDetails(
            getTotalNumInputChannels(),
            getTotalNumOutputChannels(),
            sampleRate,
            samplesPerBlock
        );

        loadedPlugin->prepareToPlay(sampleRate, samplesPerBlock);
    }
}

void VST2HostAudioProcessor::releaseResources()
{
    const juce::ScopedLock lock(pluginLock);

    if (loadedPlugin != nullptr)
        loadedPlugin->releaseResources();
}

void VST2HostAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
    juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::ScopedLock lock(pluginLock);

    // If no plugin is loaded, clear the buffer
    if (loadedPlugin == nullptr)
    {
        buffer.clear();
        return;
    }

    // Process through the loaded plugin
    loadedPlugin->processBlock(buffer, midiMessages);
}

//==============================================================================
bool VST2HostAudioProcessor::loadVST2Plugin(const juce::File& pluginFile)
{
    const juce::ScopedLock lock(pluginLock);

    // Unload any existing plugin
    unloadPlugin();

    if (!pluginFile.existsAsFile())
    {
        DBG("Plugin file does not exist: " + pluginFile.getFullPathName());
        return false;
    }

    juce::String errorMessage;

    // Try to load the plugin
    juce::OwnedArray<juce::PluginDescription> descriptions;

    for (auto* format : formatManager.getFormats())
    {
        format->findAllTypesForFile(descriptions, pluginFile.getFullPathName());

        if (descriptions.size() > 0)
        {
            // Use the first description found
            auto* description = descriptions[0];

            // Create the plugin instance
            loadedPlugin = format->createInstanceFromDescription(
                *description,
                getSampleRate(),
                getBlockSize(),
                errorMessage
            );

            if (loadedPlugin != nullptr)
            {
                // Successfully loaded
                loadedPluginPath = pluginFile.getFullPathName();
                loadedPluginName = pluginFile.getFileNameWithoutExtension();

                // Configure the plugin
                loadedPlugin->setPlayConfigDetails(
                    getTotalNumInputChannels(),
                    getTotalNumOutputChannels(),
                    getSampleRate(),
                    getBlockSize()
                );

                // Prepare if we're already playing
                if (getSampleRate() > 0)
                    loadedPlugin->prepareToPlay(getSampleRate(), getBlockSize());

                DBG("Successfully loaded plugin: " + loadedPluginName);
                return true;
            }
        }
    }

    DBG("Failed to load plugin: " + errorMessage);
    return false;
}

void VST2HostAudioProcessor::unloadPlugin()
{
    const juce::ScopedLock lock(pluginLock);

    if (loadedPlugin != nullptr)
    {
        loadedPlugin->releaseResources();
        loadedPlugin.reset();
        loadedPluginPath.clear();
        loadedPluginName.clear();
    }
}

bool VST2HostAudioProcessor::isPluginLoaded() const
{
    return loadedPlugin != nullptr;
}

juce::String VST2HostAudioProcessor::getLoadedPluginName() const
{
    return loadedPluginName;
}

int VST2HostAudioProcessor::getNumPluginPrograms() const
{
    if (loadedPlugin != nullptr)
        return loadedPlugin->getNumPrograms();
    return 0;
}

void VST2HostAudioProcessor::setPluginProgram(int index)
{
    if (loadedPlugin != nullptr)
        loadedPlugin->setCurrentProgram(index);
}

juce::String VST2HostAudioProcessor::getPluginProgramName(int index) const
{
    if (loadedPlugin != nullptr)
        return loadedPlugin->getProgramName(index);
    return {};
}

//==============================================================================
void VST2HostAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    const juce::ScopedLock lock(pluginLock);

    juce::MemoryOutputStream stream(destData, true);

    // Save the plugin path
    stream.writeString(loadedPluginPath);

    // Save the plugin state if loaded
    if (loadedPlugin != nullptr)
    {
        juce::MemoryBlock pluginState;
        loadedPlugin->getStateInformation(pluginState);

        stream.writeInt((int)pluginState.getSize());
        stream.write(pluginState.getData(), pluginState.getSize());
    }
    else
    {
        stream.writeInt(0);
    }
}

void VST2HostAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    const juce::ScopedLock lock(pluginLock);

    juce::MemoryInputStream stream(data, static_cast<size_t>(sizeInBytes), false);

    // Load the plugin path
    juce::String pluginPath = stream.readString();

    if (pluginPath.isNotEmpty())
    {
        juce::File pluginFile(pluginPath);
        if (pluginFile.existsAsFile())
        {
            if (loadVST2Plugin(pluginFile))
            {
                // Restore plugin state
                int stateSize = stream.readInt();
                if (stateSize > 0 && loadedPlugin != nullptr)
                {
                    juce::MemoryBlock pluginState(static_cast<size_t>(stateSize));
                    stream.read(pluginState.getData(), static_cast<size_t>(stateSize));
                    loadedPlugin->setStateInformation(pluginState.getData(), stateSize);
                }
            }
        }
    }
}

//==============================================================================
juce::AudioProcessorEditor* VST2HostAudioProcessor::createEditor()
{
    return new VST2HostAudioProcessorEditor(*this);
}

//==============================================================================
// This creates new instances of the plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VST2HostAudioProcessor();
}