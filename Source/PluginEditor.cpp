#include "PluginEditor.h"

namespace
{
    constexpr auto panelInset = 24;
    constexpr auto rowHeight = 34;
    constexpr auto labelHeight = 22;

    juce::Colour bg() { return juce::Colour(0xff050811); }
    juce::Colour panel() { return juce::Colour(0xff0b1422); }
    juce::Colour panelAlt() { return juce::Colour(0xff0e1a2c); }
    juce::Colour line() { return juce::Colour(0xff20324a); }
    juce::Colour neonBlue() { return juce::Colour(0xff2388ff); }
    juce::Colour neonCyan() { return juce::Colour(0xff3ff4ff); }
    juce::Colour neonSoft() { return juce::Colour(0xff7ab8ff); }
    juce::Colour neonGreen() { return juce::Colour(0xff73ffd4); }
    juce::Colour warningPink() { return juce::Colour(0xffff5aa8); }
}

SoraSleepMasterAudioProcessorEditor::SoraSleepMasterAudioProcessorEditor(SoraSleepMasterAudioProcessor& processor)
    : AudioProcessorEditor(&processor), audioProcessor(processor)
{
    configureLabel(titleLabel, "SoraSleep Master");
    titleLabel.setFont(juce::Font(28.0f, juce::Font::bold));
    titleLabel.setJustificationType(juce::Justification::centredLeft);

    configureLabel(presetLabel, {});
    presetLabel.setFont(juce::Font(16.0f, juce::Font::bold));

    configureLabel(genreLabel, "Genre");
    configureLabel(intensityLabel, "Intensity");
    configureLabel(inputGainLabel, "Input");
    configureLabel(outputGainLabel, "Output");
    configureLabel(toneLabel, "Tone");
    configureLabel(punchLabel, "Punch");
    configureLabel(warmthLabel, "Warmth");
    configureLabel(widthLabel, "Width");
    configureLabel(loudnessLabel, "Loudness");
    configureLabel(glueLabel, "Glue");
    configureLabel(multibandLabel, "MB Tight");
    configureLabel(limiterDriveLabel, "Max Drive");
    configureLabel(ceilingLabel, "Ceiling");
    configureLabel(meterLabel, "Output");

    configureComboBox(genreComboBox, ParameterIDs::genreLabels);
    configureComboBox(intensityComboBox, ParameterIDs::intensityModeLabels);

    configureSlider(inputGainSlider, " dB");
    configureSlider(outputGainSlider, " dB");
    configureSlider(toneSlider);
    configureSlider(punchSlider);
    configureSlider(warmthSlider);
    configureSlider(widthSlider);
    configureSlider(loudnessSlider);
    configureSlider(glueSlider);
    configureSlider(multibandSlider);
    configureSlider(limiterDriveSlider);
    configureSlider(ceilingSlider, " dB");

    for (auto* button : { &previousPresetButton, &nextPresetButton })
    {
        button->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff0e1b2a));
        button->setColour(juce::TextButton::buttonOnColourId, neonGreen());
        button->setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        button->setColour(juce::TextButton::textColourOnId, juce::Colour(0xff101010));
    }

    for (auto* toggle : { &processingToggle, &bypassToggle, &previewToggle, &maximizerToggle })
    {
        toggle->setColour(juce::ToggleButton::textColourId, juce::Colours::white);
        toggle->setColour(juce::ToggleButton::tickColourId, neonGreen());
        toggle->setColour(juce::ToggleButton::tickDisabledColourId, line());
    }

    for (auto* component : {
             static_cast<juce::Component*>(&titleLabel),
             static_cast<juce::Component*>(&presetLabel),
             static_cast<juce::Component*>(&genreLabel),
             static_cast<juce::Component*>(&intensityLabel),
             static_cast<juce::Component*>(&inputGainLabel),
             static_cast<juce::Component*>(&outputGainLabel),
             static_cast<juce::Component*>(&toneLabel),
             static_cast<juce::Component*>(&punchLabel),
             static_cast<juce::Component*>(&warmthLabel),
             static_cast<juce::Component*>(&widthLabel),
             static_cast<juce::Component*>(&loudnessLabel),
             static_cast<juce::Component*>(&glueLabel),
             static_cast<juce::Component*>(&multibandLabel),
             static_cast<juce::Component*>(&limiterDriveLabel),
             static_cast<juce::Component*>(&ceilingLabel),
             static_cast<juce::Component*>(&meterLabel),
             static_cast<juce::Component*>(&genreComboBox),
             static_cast<juce::Component*>(&intensityComboBox),
             static_cast<juce::Component*>(&inputGainSlider),
             static_cast<juce::Component*>(&outputGainSlider),
             static_cast<juce::Component*>(&toneSlider),
             static_cast<juce::Component*>(&punchSlider),
             static_cast<juce::Component*>(&warmthSlider),
             static_cast<juce::Component*>(&widthSlider),
             static_cast<juce::Component*>(&loudnessSlider),
             static_cast<juce::Component*>(&glueSlider),
             static_cast<juce::Component*>(&multibandSlider),
             static_cast<juce::Component*>(&limiterDriveSlider),
             static_cast<juce::Component*>(&ceilingSlider),
             static_cast<juce::Component*>(&previousPresetButton),
             static_cast<juce::Component*>(&nextPresetButton),
             static_cast<juce::Component*>(&bypassToggle),
             static_cast<juce::Component*>(&processingToggle),
             static_cast<juce::Component*>(&previewToggle),
             static_cast<juce::Component*>(&maximizerToggle) })
    {
        addAndMakeVisible(component);
    }

    bypassAttachment = std::make_unique<ButtonAttachment>(audioProcessor.parameters, ParameterIDs::bypass, bypassToggle);
    processingAttachment = std::make_unique<ButtonAttachment>(audioProcessor.parameters, ParameterIDs::processingEnabled, processingToggle);
    previewAttachment = std::make_unique<ButtonAttachment>(audioProcessor.parameters, ParameterIDs::previewEnabled, previewToggle);
    genreAttachment = std::make_unique<ComboBoxAttachment>(audioProcessor.parameters, ParameterIDs::selectedGenre, genreComboBox);
    intensityAttachment = std::make_unique<ComboBoxAttachment>(audioProcessor.parameters, ParameterIDs::intensityMode, intensityComboBox);
    inputGainAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::inputGainDb, inputGainSlider);
    outputGainAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::outputGainDb, outputGainSlider);
    toneAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::toneMacro, toneSlider);
    punchAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::punchMacro, punchSlider);
    warmthAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::warmthMacro, warmthSlider);
    widthAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::widthMacro, widthSlider);
    loudnessAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::loudnessMacro, loudnessSlider);
    maximizerAttachment = std::make_unique<ButtonAttachment>(audioProcessor.parameters, ParameterIDs::maximizerEnabled, maximizerToggle);
    glueAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::glueAmount, glueSlider);
    multibandAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::multibandTightness, multibandSlider);
    limiterDriveAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::limiterDrive, limiterDriveSlider);
    ceilingAttachment = std::make_unique<SliderAttachment>(audioProcessor.parameters, ParameterIDs::limiterCeilingDb, ceilingSlider);

    previousPresetButton.onClick = [this]
    {
        audioProcessor.previousPreset();
        updatePresetLabel();
    };

    nextPresetButton.onClick = [this]
    {
        audioProcessor.nextPreset();
        updatePresetLabel();
    };

    genreComboBox.onChange = [this] { loadSelectedFactoryPreset(); };
    intensityComboBox.onChange = [this] { loadSelectedFactoryPreset(); };

    updatePresetLabel();
    startTimerHz(30);
    setSize(1200, 760);
    setResizable(true, true);
    setResizeLimits(900, 540, 3840, 2160);
}

void SoraSleepMasterAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(bg());

    auto bounds = getLocalBounds().reduced(panelInset);
    auto header = bounds.removeFromTop(70);
    g.setColour(neonBlue().withAlpha(0.22f));
    g.drawHorizontalLine(header.getBottom() - 5, static_cast<float>(header.getX()), static_cast<float>(header.getRight()));

    auto left = bounds.removeFromLeft(286);
    auto right = bounds;

    g.setColour(panel());
    g.fillRoundedRectangle(left.toFloat(), 8.0f);
    g.setColour(panelAlt());
    g.fillRoundedRectangle(right.reduced(panelInset, 0).toFloat(), 8.0f);

    g.setColour(line());
    g.drawRoundedRectangle(left.toFloat(), 8.0f, 1.0f);
    g.setColour(neonBlue().withAlpha(0.48f));
    g.drawRoundedRectangle(right.reduced(panelInset, 0).toFloat(), 8.0f, 1.0f);

    drawWaveformDisplay(g, visualBounds);
    drawOutputMeter(g, meterBounds);
}

void SoraSleepMasterAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced(panelInset);
    titleLabel.setBounds(bounds.removeFromTop(46));
    bounds.removeFromTop(24);

    auto left = bounds.removeFromLeft(286).reduced(18);
    bounds.removeFromLeft(panelInset);
    auto right = bounds.reduced(18, 18);

    presetLabel.setBounds(left.removeFromTop(32));
    auto presetButtons = left.removeFromTop(rowHeight);
    previousPresetButton.setBounds(presetButtons.removeFromLeft(52));
    presetButtons.removeFromLeft(8);
    nextPresetButton.setBounds(presetButtons.removeFromLeft(52));
    left.removeFromTop(18);

    genreLabel.setBounds(left.removeFromTop(labelHeight));
    genreComboBox.setBounds(left.removeFromTop(rowHeight));
    left.removeFromTop(14);

    intensityLabel.setBounds(left.removeFromTop(labelHeight));
    intensityComboBox.setBounds(left.removeFromTop(rowHeight));
    left.removeFromTop(24);

    processingToggle.setBounds(left.removeFromTop(rowHeight));
    bypassToggle.setBounds(left.removeFromTop(rowHeight));
    previewToggle.setBounds(left.removeFromTop(rowHeight));
    maximizerToggle.setBounds(left.removeFromTop(rowHeight));
    left.removeFromTop(28);
    meterLabel.setBounds(left.removeFromTop(labelHeight));
    meterBounds = left.removeFromTop(130);

    visualBounds = right.removeFromTop(210);
    right.removeFromTop(18);

    auto gainRow = right.removeFromTop(120);
    auto inputArea = gainRow.removeFromLeft(gainRow.getWidth() / 2).reduced(8);
    auto outputArea = gainRow.reduced(8);
    inputGainLabel.setBounds(inputArea.removeFromTop(labelHeight));
    inputGainSlider.setBounds(inputArea);
    outputGainLabel.setBounds(outputArea.removeFromTop(labelHeight));
    outputGainSlider.setBounds(outputArea);

    right.removeFromTop(18);
    auto macroRow = right.removeFromTop(210);
    const auto macroWidth = macroRow.getWidth() / 5;

    auto placeMacro = [&macroRow, macroWidth](juce::Label& label, juce::Slider& slider)
    {
        auto area = macroRow.removeFromLeft(macroWidth).reduced(8);
        label.setBounds(area.removeFromTop(labelHeight));
        slider.setBounds(area);
    };

    placeMacro(toneLabel, toneSlider);
    placeMacro(punchLabel, punchSlider);
    placeMacro(warmthLabel, warmthSlider);
    placeMacro(widthLabel, widthSlider);
    placeMacro(loudnessLabel, loudnessSlider);

    right.removeFromTop(12);
    auto dynamicsRow = right.removeFromTop(170);
    const auto dynamicsWidth = dynamicsRow.getWidth() / 4;

    auto placeDynamics = [&dynamicsRow, dynamicsWidth](juce::Label& label, juce::Slider& slider)
    {
        auto area = dynamicsRow.removeFromLeft(dynamicsWidth).reduced(8);
        label.setBounds(area.removeFromTop(labelHeight));
        slider.setBounds(area);
    };

    placeDynamics(glueLabel, glueSlider);
    placeDynamics(multibandLabel, multibandSlider);
    placeDynamics(limiterDriveLabel, limiterDriveSlider);
    placeDynamics(ceilingLabel, ceilingSlider);
}

void SoraSleepMasterAudioProcessorEditor::configureComboBox(juce::ComboBox& comboBox, const juce::StringArray& labels)
{
    comboBox.addItemList(labels, 1);
    comboBox.setJustificationType(juce::Justification::centredLeft);
    comboBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff0b1726));
    comboBox.setColour(juce::ComboBox::outlineColourId, neonBlue().withAlpha(0.65f));
    comboBox.setColour(juce::ComboBox::textColourId, juce::Colours::white);
    comboBox.setColour(juce::ComboBox::arrowColourId, neonCyan());
}

void SoraSleepMasterAudioProcessorEditor::configureSlider(juce::Slider& slider, const juce::String& suffix)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 86, 24);
    slider.setTextValueSuffix(suffix);
    slider.setColour(juce::Slider::rotarySliderFillColourId, neonBlue());
    slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff162234));
    slider.setColour(juce::Slider::thumbColourId, neonCyan());
    slider.setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
    slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff07101c));
    slider.setColour(juce::Slider::textBoxOutlineColourId, line());
}

void SoraSleepMasterAudioProcessorEditor::configureLabel(juce::Label& label, const juce::String& text)
{
    label.setText(text, juce::dontSendNotification);
    label.setColour(juce::Label::textColourId, juce::Colours::white);
    label.setJustificationType(juce::Justification::centredLeft);
}

void SoraSleepMasterAudioProcessorEditor::loadSelectedFactoryPreset()
{
    if (isLoadingPreset)
        return;

    const auto genreIndex = genreComboBox.getSelectedItemIndex();
    const auto intensityIndex = intensityComboBox.getSelectedItemIndex();

    if (genreIndex < 0 || intensityIndex < 0)
        return;

    const auto presetId = "factory." + ParameterIDs::genreIds[genreIndex] + "." + ParameterIDs::intensityModeIds[intensityIndex];
    const juce::ScopedValueSetter<bool> scopedPresetLoad(isLoadingPreset, true);
    audioProcessor.loadPreset(presetId);
    updatePresetLabel();
}

void SoraSleepMasterAudioProcessorEditor::updatePresetLabel()
{
    auto presetName = audioProcessor.getCurrentPresetName();
    if (presetName.isEmpty())
        presetName = "Factory Preset";

    presetLabel.setText(presetName, juce::dontSendNotification);
}

void SoraSleepMasterAudioProcessorEditor::timerCallback()
{
    constexpr size_t maxHistory = 260;
    const auto peak = juce::jlimit(0.0f, 1.0f, audioProcessor.getOutputPeakLevel());
    const auto rms = juce::jlimit(0.0f, 1.0f, audioProcessor.getOutputRmsLevel());
    wavePhase += 0.28 + peak * 0.18;
    auto nextValue = std::sin(wavePhase) * (0.12f + peak * 0.72f);
    nextValue += std::sin(wavePhase * 2.41) * rms * 0.18f;
    liveWaveHistory.push_back(juce::jlimit(-1.0f, 1.0f, static_cast<float>(nextValue)));
    if (liveWaveHistory.size() > maxHistory)
        liveWaveHistory.erase(liveWaveHistory.begin(), liveWaveHistory.begin() + static_cast<std::ptrdiff_t>(liveWaveHistory.size() - maxHistory));

    repaint(meterBounds.expanded(4));
    repaint(visualBounds.expanded(4));
}

void SoraSleepMasterAudioProcessorEditor::drawOutputMeter(juce::Graphics& g, juce::Rectangle<int> area)
{
    if (area.isEmpty())
        return;

    const auto peak = juce::jlimit(0.0f, 1.25f, audioProcessor.getOutputPeakLevel());
    const auto rms = juce::jlimit(0.0f, 1.0f, audioProcessor.getOutputRmsLevel());
    const auto peakNorm = juce::jlimit(0.0f, 1.0f, peak);
    const auto rmsNorm = juce::jlimit(0.0f, 1.0f, rms);

    g.setColour(juce::Colour(0xff06101b));
    g.fillRoundedRectangle(area.toFloat(), 6.0f);
    g.setColour(neonBlue().withAlpha(0.6f));
    g.drawRoundedRectangle(area.toFloat(), 6.0f, 1.0f);

    auto fillArea = area.reduced(10, 12);
    auto rmsArea = fillArea.withWidth(static_cast<int>(fillArea.getWidth() * rmsNorm));
    g.setColour(neonSoft().withAlpha(0.86f));
    g.fillRoundedRectangle(rmsArea.toFloat(), 4.0f);

    const auto peakX = area.getX() + 10 + static_cast<int>((area.getWidth() - 20) * peakNorm);
    g.setColour(peak > 0.98f ? warningPink() : neonCyan());
    g.fillRect(peakX - 2, area.getY() + 10, 4, area.getHeight() - 20);
}

void SoraSleepMasterAudioProcessorEditor::drawWaveformDisplay(juce::Graphics& g, juce::Rectangle<int> area)
{
    if (area.isEmpty())
        return;

    g.setColour(juce::Colour(0xff06101b));
    g.fillRoundedRectangle(area.toFloat(), 7.0f);
    g.setColour(neonBlue().withAlpha(0.50f));
    g.drawRoundedRectangle(area.toFloat(), 7.0f, 1.0f);

    auto inner = area.reduced(18, 18);
    g.setColour(line().withAlpha(0.36f));
    g.drawHorizontalLine(inner.getCentreY(), static_cast<float>(inner.getX()), static_cast<float>(inner.getRight()));
    for (int i = 1; i < 5; ++i)
    {
        const auto x = inner.getX() + i * inner.getWidth() / 5;
        g.drawVerticalLine(x, static_cast<float>(inner.getY()), static_cast<float>(inner.getBottom()));
    }

    g.setFont(juce::Font(11.0f, juce::Font::bold));
    g.setColour(neonSoft().withAlpha(0.82f));
    g.drawText("LIVE WAVEFORM", inner.removeFromTop(18), juce::Justification::centredLeft);

    if (liveWaveHistory.size() < 3)
        return;

    auto waveArea = inner.reduced(0, 8);
    const auto centreY = static_cast<float>(waveArea.getCentreY());
    juce::Path waveform;
    for (size_t i = 0; i < liveWaveHistory.size(); ++i)
    {
        const auto x = waveArea.getX() + static_cast<float>(i) * waveArea.getWidth() / static_cast<float>(liveWaveHistory.size() - 1);
        const auto y = centreY - liveWaveHistory[i] * waveArea.getHeight() * 0.42f;
        if (i == 0)
            waveform.startNewSubPath(x, y);
        else
            waveform.lineTo(x, y);
    }

    g.setColour(neonBlue().withAlpha(0.20f));
    g.strokePath(waveform, juce::PathStrokeType(8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(neonCyan().withAlpha(0.95f));
    g.strokePath(waveform, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
