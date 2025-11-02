// PluginEditor.h
#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class VSTHostAudioProcessorEditor : public juce::AudioProcessorEditor,
    private juce::Timer
{
public:
    VSTHostAudioProcessorEditor(VSTHostAudioProcessor&);
    ~VSTHostAudioProcessorEditor() override;

    //==============================================================================
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    //==============================================================================
    VSTHostAudioProcessor& audioProcessor;

    // UI Components
    juce::TextButton loadPluginButton;
    juce::TextButton showPluginEditorButton;
    juce::TextButton unloadPluginButton;
    juce::Label statusLabel;
    juce::ComboBox programSelector;
    juce::Label programLabel;

    // Hosted plugin editor window
    std::unique_ptr<juce::DocumentWindow> pluginEditorWindow;

    // Callbacks
    void loadPluginButtonClicked();
    void showPluginEditorButtonClicked();
    void unloadPluginButtonClicked();
    void programChanged();

    // Updates
    void updateStatus();
    void updateProgramList();
    void timerCallback() override;

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VSTHostAudioProcessorEditor)
};