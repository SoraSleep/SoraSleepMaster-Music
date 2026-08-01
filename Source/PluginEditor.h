#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class SoraSleepMasterAudioProcessorEditor : public juce::AudioProcessorEditor,
                                            private juce::Timer
{
public:
    explicit SoraSleepMasterAudioProcessorEditor(SoraSleepMasterAudioProcessor&);
    ~SoraSleepMasterAudioProcessorEditor() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    void configureComboBox(juce::ComboBox& comboBox, const juce::StringArray& labels);
    void configureSlider(juce::Slider& slider, const juce::String& suffix = {});
    void configureLabel(juce::Label& label, const juce::String& text);
    void loadSelectedFactoryPreset();
    void updatePresetLabel();
    void timerCallback() override;
    void drawOutputMeter(juce::Graphics& g, juce::Rectangle<int> area);
    void drawWaveformDisplay(juce::Graphics& g, juce::Rectangle<int> area);

    SoraSleepMasterAudioProcessor& audioProcessor;

    juce::Label titleLabel;
    juce::Label presetLabel;
    juce::Label genreLabel;
    juce::Label intensityLabel;
    juce::Label inputGainLabel;
    juce::Label outputGainLabel;
    juce::Label toneLabel;
    juce::Label punchLabel;
    juce::Label warmthLabel;
    juce::Label widthLabel;
    juce::Label loudnessLabel;
    juce::Label glueLabel;
    juce::Label multibandLabel;
    juce::Label limiterDriveLabel;
    juce::Label ceilingLabel;
    juce::Label meterLabel;

    juce::ComboBox genreComboBox;
    juce::ComboBox intensityComboBox;

    juce::Slider inputGainSlider;
    juce::Slider outputGainSlider;
    juce::Slider toneSlider;
    juce::Slider punchSlider;
    juce::Slider warmthSlider;
    juce::Slider widthSlider;
    juce::Slider loudnessSlider;
    juce::Slider glueSlider;
    juce::Slider multibandSlider;
    juce::Slider limiterDriveSlider;
    juce::Slider ceilingSlider;

    juce::TextButton previousPresetButton{ "<" };
    juce::TextButton nextPresetButton{ ">" };

    juce::ToggleButton bypassToggle{ "Bypass" };
    juce::ToggleButton processingToggle{ "Processing" };
    juce::ToggleButton previewToggle{ "Preview" };
    juce::ToggleButton maximizerToggle{ "Maximizer" };

    std::unique_ptr<ButtonAttachment> bypassAttachment;
    std::unique_ptr<ButtonAttachment> processingAttachment;
    std::unique_ptr<ButtonAttachment> previewAttachment;
    std::unique_ptr<ComboBoxAttachment> genreAttachment;
    std::unique_ptr<ComboBoxAttachment> intensityAttachment;
    std::unique_ptr<SliderAttachment> inputGainAttachment;
    std::unique_ptr<SliderAttachment> outputGainAttachment;
    std::unique_ptr<SliderAttachment> toneAttachment;
    std::unique_ptr<SliderAttachment> punchAttachment;
    std::unique_ptr<SliderAttachment> warmthAttachment;
    std::unique_ptr<SliderAttachment> widthAttachment;
    std::unique_ptr<SliderAttachment> loudnessAttachment;
    std::unique_ptr<ButtonAttachment> maximizerAttachment;
    std::unique_ptr<SliderAttachment> glueAttachment;
    std::unique_ptr<SliderAttachment> multibandAttachment;
    std::unique_ptr<SliderAttachment> limiterDriveAttachment;
    std::unique_ptr<SliderAttachment> ceilingAttachment;

    bool isLoadingPreset = false;
    juce::Rectangle<int> meterBounds;
    juce::Rectangle<int> visualBounds;
    std::vector<float> liveWaveHistory;
    double wavePhase = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoraSleepMasterAudioProcessorEditor)
};
