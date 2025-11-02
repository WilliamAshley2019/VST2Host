// ==============================================================================
// PluginEditor.cpp - Simple VST2 Host
// ==============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
VST2HostAudioProcessorEditor::VST2HostAudioProcessorEditor(VST2HostAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    // Load Plugin Button
    loadPluginButton.setButtonText("Load VST2 Plugin...");
    loadPluginButton.onClick = [this] { loadPluginButtonClicked(); };
    addAndMakeVisible(loadPluginButton);

    // Show Plugin Editor Button
    showPluginEditorButton.setButtonText("Show Plugin GUI");
    showPluginEditorButton.onClick = [this] { showPluginEditorButtonClicked(); };
    addAndMakeVisible(showPluginEditorButton);

    // Unload Plugin Button
    unloadPluginButton.setButtonText("Unload Plugin");
    unloadPluginButton.onClick = [this] { unloadPluginButtonClicked(); };
    addAndMakeVisible(unloadPluginButton);

    // Status Label
    statusLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(statusLabel);

    // Program Selector
    programLabel.setText("Preset:", juce::dontSendNotification);
    programLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(programLabel);

    programSelector.onChange = [this] { programChanged(); };
    addAndMakeVisible(programSelector);

    setSize(600, 200);

    updateStatus();
    updateProgramList();

    // Start timer to update UI
    startTimer(500);
}

VST2HostAudioProcessorEditor::~VST2HostAudioProcessorEditor()
{
    stopTimer();
    pluginEditorWindow.reset();
}

//==============================================================================
void VST2HostAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));

    g.setColour(juce::Colours::white);
    g.setFont(15.0f);

    auto bounds = getLocalBounds().reduced(10);
    g.drawText("VST2 Host Plugin", bounds.removeFromTop(30),
        juce::Justification::centred, true);
}

void VST2HostAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced(10);

    // Title area
    bounds.removeFromTop(30);
    bounds.removeFromTop(10);

    // Button row
    auto buttonRow = bounds.removeFromTop(40);
    loadPluginButton.setBounds(buttonRow.removeFromLeft(180).reduced(5));
    showPluginEditorButton.setBounds(buttonRow.removeFromLeft(140).reduced(5));
    unloadPluginButton.setBounds(buttonRow.removeFromLeft(120).reduced(5));

    bounds.removeFromTop(10);

    // Program selector row
    auto programRow = bounds.removeFromTop(30);
    programLabel.setBounds(programRow.removeFromLeft(60));
    programSelector.setBounds(programRow.removeFromLeft(300).reduced(5));

    bounds.removeFromTop(10);

    // Status label
    statusLabel.setBounds(bounds.removeFromTop(40).reduced(5));
}

//==============================================================================
void VST2HostAudioProcessorEditor::loadPluginButtonClicked()
{
    auto chooserFlags = juce::FileBrowserComponent::openMode |
        juce::FileBrowserComponent::canSelectFiles;

    fileChooser = std::make_unique<juce::FileChooser>(
        "Select a VST2 plugin...",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
#if JUCE_WINDOWS
        "*.dll"
#elif JUCE_MAC
        "*.vst"
#else
        "*"
#endif
    );

    fileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser)
        {
            auto pluginFile = chooser.getResult();

            if (pluginFile != juce::File{})
            {
                if (audioProcessor.loadVST2Plugin(pluginFile))
                {
                    updateStatus();
                    updateProgramList();

                    juce::AlertWindow::showMessageBoxAsync(
                        juce::MessageBoxIconType::InfoIcon,
                        "Success",
                        "Plugin loaded successfully: " + pluginFile.getFileName(),
                        "OK"
                    );
                }
                else
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::MessageBoxIconType::WarningIcon,
                        "Error",
                        "Failed to load plugin: " + pluginFile.getFileName() +
                        "\n\nMake sure:\n" +
                        "- The plugin is a valid VST2 plugin\n" +
                        "- VST2 SDK is enabled in your build\n" +
                        "- The plugin architecture matches (64-bit)",
                        "OK"
                    );
                }
            }
        });
}

void VST2HostAudioProcessorEditor::showPluginEditorButtonClicked()
{
    auto* loadedPlugin = audioProcessor.getLoadedPlugin();

    if (loadedPlugin == nullptr)
    {
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::InfoIcon,
            "No Plugin Loaded",
            "Please load a plugin first.",
            "OK"
        );
        return;
    }

    // Close existing window if open
    if (pluginEditorWindow != nullptr)
    {
        pluginEditorWindow.reset();
    }

    // Check if plugin has an editor
    if (!loadedPlugin->hasEditor())
    {
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::InfoIcon,
            "No Editor Available",
            "This plugin does not have a graphical interface.",
            "OK"
        );
        return;
    }

    // Create the plugin's editor
    if (auto* editor = loadedPlugin->createEditorIfNeeded())
    {
        // Create a window to host the editor
        pluginEditorWindow.reset(new juce::DocumentWindow(
            audioProcessor.getLoadedPluginName() + " Editor",
            juce::Colours::black,
            juce::DocumentWindow::closeButton
        ));

        pluginEditorWindow->setContentOwned(editor, true);
        pluginEditorWindow->setResizable(false, false);
        pluginEditorWindow->setUsingNativeTitleBar(true);
        pluginEditorWindow->centreWithSize(editor->getWidth(), editor->getHeight());
        pluginEditorWindow->setVisible(true);
    }
}

void VST2HostAudioProcessorEditor::unloadPluginButtonClicked()
{
    if (!audioProcessor.isPluginLoaded())
        return;

    // Close editor window
    pluginEditorWindow.reset();

    // Unload the plugin
    audioProcessor.unloadPlugin();

    updateStatus();
    updateProgramList();
}

void VST2HostAudioProcessorEditor::programChanged()
{
    int selectedIndex = programSelector.getSelectedItemIndex();
    if (selectedIndex >= 0)
    {
        audioProcessor.setPluginProgram(selectedIndex);
    }
}

//==============================================================================
void VST2HostAudioProcessorEditor::updateStatus()
{
    if (audioProcessor.isPluginLoaded())
    {
        statusLabel.setText("Loaded: " + audioProcessor.getLoadedPluginName(),
            juce::dontSendNotification);
        statusLabel.setColour(juce::Label::textColourId, juce::Colours::lightgreen);

        showPluginEditorButton.setEnabled(true);
        unloadPluginButton.setEnabled(true);
        programSelector.setEnabled(true);
    }
    else
    {
        statusLabel.setText("No plugin loaded", juce::dontSendNotification);
        statusLabel.setColour(juce::Label::textColourId, juce::Colours::lightgrey);

        showPluginEditorButton.setEnabled(false);
        unloadPluginButton.setEnabled(false);
        programSelector.setEnabled(false);
    }
}

void VST2HostAudioProcessorEditor::updateProgramList()
{
    programSelector.clear();

    if (audioProcessor.isPluginLoaded())
    {
        int numPrograms = audioProcessor.getNumPluginPrograms();

        for (int i = 0; i < numPrograms; ++i)
        {
            juce::String programName = audioProcessor.getPluginProgramName(i);
            programSelector.addItem(programName, i + 1);
        }

        programSelector.setSelectedItemIndex(0, juce::dontSendNotification);
    }
}

void VST2HostAudioProcessorEditor::timerCallback()
{
    // Check if plugin editor window was closed
    if (pluginEditorWindow != nullptr && !pluginEditorWindow->isVisible())
    {
        pluginEditorWindow.reset();
    }
}