// ==============================================================================
// PluginEditor.h - Simple VST2 Host
// ==============================================================================
#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class VST2HostAudioProcessorEditor : public juce::AudioProcessorEditor,
    private juce::Timer
{
public:
    VST2HostAudioProcessorEditor(VST2HostAudioProcessor&);
    ~VST2HostAudioProcessorEditor() override;

    //==============================================================================
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    //==============================================================================
    VST2HostAudioProcessor& audioProcessor;

    // UI Components
    juce::TextButton loadPluginButton;
    juce::TextButton showPluginEditorButton;
    juce::TextButton unloadPluginButton;
    juce::Label statusLabel;
    juce::ComboBox programSelector;
    juce::Label programLabel;

    // Hosted plugin editor window
    std::unique_ptr<juce::DocumentWindow> pluginEditorWindow;

    // File chooser (must persist during async operation)
    std::unique_ptr<juce::FileChooser> fileChooser;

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
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VST2HostAudioProcessorEditor)
};