#include <JuceHeader.h>
#include "PluginProcessor.h"

namespace
{
    constexpr int sidebarWidth = 236;
    constexpr int inspectorWidth = 252;
    constexpr int topBarHeight = 64;
    constexpr int waveformHeight = 330;
    constexpr int analyserHeight = 140;
    constexpr int controlRackHeight = 320;
    constexpr int maxBatchFiles = 20;

    constexpr auto paypalDonateUrl = "";

    juce::Colour bg() { return juce::Colour(0xff050811); }
    juce::Colour panel() { return juce::Colour(0xff0a1321); }
    juce::Colour panelAlt() { return juce::Colour(0xff0e1a2c); }
    juce::Colour line() { return juce::Colour(0xff21354f); }
    juce::Colour neonOrange() { return juce::Colour(0xff2f8cff); }
    juce::Colour neonAmber() { return juce::Colour(0xff79b7ff); }
    juce::Colour neonGreen() { return juce::Colour(0xff70ffd9); }
    juce::Colour neonCyan() { return juce::Colour(0xff3ff4ff); }
    juce::Colour neonPink() { return juce::Colour(0xffff5aa8); }
    juce::Colour neonViolet() { return juce::Colour(0xff5f78ff); }

    void setParameter(juce::AudioProcessorValueTreeState& parameters, const juce::String& id, float value)
    {
        if (auto* parameter = parameters.getParameter(id))
        {
            const auto normalised = parameter->convertTo0to1(value);
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(normalised);
            parameter->endChangeGesture();
        }
    }

    float getParameter(const juce::AudioProcessorValueTreeState& parameters, const juce::String& id)
    {
        if (auto* value = parameters.getRawParameterValue(id))
            return value->load();

        return 0.0f;
    }

    float clampParameterValue(const juce::String& id, float value)
    {
        if (const auto* metadata = ParameterIDs::getParameterMetadata(id))
            return juce::jlimit(metadata->minValue, metadata->maxValue, value);

        return value;
    }

    struct MidiSection
    {
        float energy = 0.0f;
        int notes = 0;
    };

    struct MidiAnalysis
    {
        bool valid = false;
        juce::File file;
        int fileType = -1;
        int tracks = 0;
        int noteEvents = 0;
        int tempoEvents = 0;
        int keyEvents = 0;
        int timeSigEvents = 0;
        int minNote = 127;
        int maxNote = 0;
        int rootNote = 0;
        bool minor = false;
        double durationSeconds = 0.0;
        double bpmEstimate = 120.0;
        float averageVelocity = 0.0f;
        float averageNote = 60.0f;
        float noteDensity = 0.0f;
        float peakSectionEnergy = 0.0f;
        std::array<int, 12> pitchClassHistogram {};
        std::vector<MidiSection> sections;
        juce::String summary;
        juce::String suggestion;
    };

    struct SectionMasteringState
    {
        bool enabled = false;
        bool repairApplied = false;
        float strength = 0.0f;
        float averageIntensity = 0.0f;
        float maxNotes = 1.0f;
        juce::String summary;
        juce::String repairSummary;
    };

    bool isSupportedMidiFile(const juce::File& file)
    {
        return file.existsAsFile() && (file.hasFileExtension("mid") || file.hasFileExtension("midi"));
    }

    juce::String keyName(int rootNote, bool minor)
    {
        static constexpr std::array<const char*, 12> names {
            "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"
        };
        return juce::String(names[static_cast<size_t>(juce::jlimit(0, 11, rootNote))]) + (minor ? " minor" : " major");
    }

    void estimateKey(MidiAnalysis& analysis)
    {
        static constexpr std::array<double, 12> majorProfile {
            6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88
        };
        static constexpr std::array<double, 12> minorProfile {
            6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17
        };

        auto bestScore = -1.0;
        int bestRoot = 0;
        bool bestMinor = false;
        for (int root = 0; root < 12; ++root)
        {
            auto majorScore = 0.0;
            auto minorScore = 0.0;
            for (int pc = 0; pc < 12; ++pc)
            {
                const auto shifted = (pc - root + 12) % 12;
                majorScore += static_cast<double>(analysis.pitchClassHistogram[static_cast<size_t>(pc)]) * majorProfile[static_cast<size_t>(shifted)];
                minorScore += static_cast<double>(analysis.pitchClassHistogram[static_cast<size_t>(pc)]) * minorProfile[static_cast<size_t>(shifted)];
            }

            if (majorScore > bestScore)
            {
                bestScore = majorScore;
                bestRoot = root;
                bestMinor = false;
            }
            if (minorScore > bestScore)
            {
                bestScore = minorScore;
                bestRoot = root;
                bestMinor = true;
            }
        }

        analysis.rootNote = bestRoot;
        analysis.minor = bestMinor;
    }

    MidiAnalysis analyzeMidiFile(const juce::File& file)
    {
        MidiAnalysis analysis;
        if (!isSupportedMidiFile(file))
            return analysis;

        juce::FileInputStream stream(file);
        if (!stream.openedOk())
            return analysis;

        juce::MidiFile midi;
        int midiFileType = -1;
        if (!midi.readFrom(stream, true, &midiFileType))
            return analysis;

        juce::MidiMessageSequence tempoEvents;
        juce::MidiMessageSequence keyEvents;
        juce::MidiMessageSequence timeSigEvents;
        midi.findAllTempoEvents(tempoEvents);
        midi.findAllKeySigEvents(keyEvents);
        midi.findAllTimeSigEvents(timeSigEvents);

        analysis.file = file;
        analysis.fileType = midiFileType;
        analysis.tracks = midi.getNumTracks();
        analysis.tempoEvents = tempoEvents.getNumEvents();
        analysis.keyEvents = keyEvents.getNumEvents();
        analysis.timeSigEvents = timeSigEvents.getNumEvents();

        if (tempoEvents.getNumEvents() > 0)
        {
            auto bpmTotal = 0.0;
            int bpmCount = 0;
            for (int i = 0; i < tempoEvents.getNumEvents(); ++i)
            {
                if (const auto* event = tempoEvents.getEventPointer(i))
                {
                    if (event->message.isTempoMetaEvent())
                    {
                        const auto secondsPerQuarter = event->message.getTempoSecondsPerQuarterNote();
                        if (secondsPerQuarter > 0.0)
                        {
                            bpmTotal += 60.0 / secondsPerQuarter;
                            ++bpmCount;
                        }
                    }
                }
            }
            if (bpmCount > 0)
                analysis.bpmEstimate = bpmTotal / static_cast<double>(bpmCount);
        }

        midi.convertTimestampTicksToSeconds();
        analysis.durationSeconds = juce::jmax(0.0, midi.getLastTimestamp());
        analysis.sections.resize(16);

        auto velocityTotal = 0.0;
        auto noteTotal = 0.0;
        for (int trackIndex = 0; trackIndex < midi.getNumTracks(); ++trackIndex)
        {
            const auto* track = midi.getTrack(trackIndex);
            if (track == nullptr)
                continue;

            for (int eventIndex = 0; eventIndex < track->getNumEvents(); ++eventIndex)
            {
                const auto* event = track->getEventPointer(eventIndex);
                if (event == nullptr || !event->message.isNoteOn())
                    continue;

                const auto note = event->message.getNoteNumber();
                const auto velocity = event->message.getVelocity();
                const auto time = event->message.getTimeStamp();
                ++analysis.noteEvents;
                velocityTotal += static_cast<double>(velocity);
                noteTotal += static_cast<double>(note);
                analysis.minNote = juce::jmin(analysis.minNote, note);
                analysis.maxNote = juce::jmax(analysis.maxNote, note);
                ++analysis.pitchClassHistogram[static_cast<size_t>((note % 12 + 12) % 12)];

                if (analysis.durationSeconds > 0.0 && !analysis.sections.empty())
                {
                    const auto sectionIndex = juce::jlimit(0,
                                                           static_cast<int>(analysis.sections.size()) - 1,
                                                           static_cast<int>((time / analysis.durationSeconds) * static_cast<double>(analysis.sections.size())));
                    auto& section = analysis.sections[static_cast<size_t>(sectionIndex)];
                    section.energy += static_cast<float>(velocity) / 127.0f;
                    ++section.notes;
                }
            }
        }

        if (analysis.noteEvents <= 0)
            return analysis;

        analysis.valid = true;
        analysis.averageVelocity = static_cast<float>(velocityTotal / static_cast<double>(analysis.noteEvents));
        analysis.averageNote = static_cast<float>(noteTotal / static_cast<double>(analysis.noteEvents));
        analysis.noteDensity = analysis.durationSeconds > 0.0 ? static_cast<float>(analysis.noteEvents / analysis.durationSeconds) : 0.0f;
        estimateKey(analysis);

        for (auto& section : analysis.sections)
        {
            if (section.notes > 0)
                section.energy /= static_cast<float>(section.notes);
            analysis.peakSectionEnergy = juce::jmax(analysis.peakSectionEnergy, section.energy);
        }

        juce::StringArray notes;
        if (analysis.noteDensity > 8.0f)
            notes.add("Dense MIDI: tame mud and limiter drive");
        else if (analysis.noteDensity < 2.0f)
            notes.add("Sparse MIDI: preserve transients and width");
        if (analysis.averageVelocity > 92.0f)
            notes.add("High velocity map: use gentler loudness");
        if (analysis.tempoEvents > 1)
            notes.add("Tempo changes detected: avoid rigid section boosts");

        if (notes.isEmpty())
            notes.add("Balanced MIDI map: section-aware mastering ready");

        analysis.summary = keyName(analysis.rootNote, analysis.minor)
            + " | " + juce::String(analysis.bpmEstimate, 1) + " BPM | "
            + juce::String(analysis.noteEvents) + " notes";
        analysis.suggestion = notes.joinIntoString(" | ");
        return analysis;
    }
}

class NeonLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NeonLookAndFeel()
    {
        setColour(juce::TextButton::buttonColourId, juce::Colour(0xff11151c));
        setColour(juce::TextButton::buttonOnColourId, neonGreen());
        setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        setColour(juce::TextButton::textColourOnId, juce::Colour(0xff07080b));
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff11151c));
        setColour(juce::ComboBox::outlineColourId, line());
        setColour(juce::ComboBox::textColourId, juce::Colours::white);
        setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff070b12));
        setColour(juce::Slider::textBoxOutlineColourId, line());
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&, bool hover, bool down) override
    {
        const auto area = button.getLocalBounds().toFloat().reduced(1.0f);
        const auto on = button.getToggleState();
        const auto isDonate = button.getButtonText().containsIgnoreCase("PAYPAL");
        const auto active = isDonate ? neonCyan() : neonOrange();
        const auto hoverColour = isDonate ? neonPink() : neonCyan();
        const auto fill = on ? active.withAlpha(0.82f) : juce::Colour(0xff10141b);
        const auto stroke = on ? active : (hover ? hoverColour : line());

        g.setColour(fill.brighter(down ? 0.1f : 0.0f));
        g.fillRoundedRectangle(area, 4.0f);
        g.setColour(stroke.withAlpha(hover || on ? 0.22f : 0.08f));
        g.drawRoundedRectangle(area.expanded(1.0f), 5.0f, 1.0f);
        g.setColour(stroke);
        g.drawRoundedRectangle(area, 4.0f, on ? 1.4f : 0.8f);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(8.0f);
        const auto radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.42f;
        const auto centre = bounds.getCentre();
        const auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        g.setColour(juce::Colour(0xff06101b));
        g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

        g.setColour(line().withAlpha(0.85f));
        g.drawEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f, 3.0f);

        juce::Path arc;
        arc.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, rotaryStartAngle, angle, true);
        const auto arcColour = slider.getName().containsIgnoreCase("Master") ? neonCyan() : neonOrange();
        g.setColour(arcColour);
        g.strokePath(arc, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path pointer;
        pointer.addRectangle(-2.0f, -radius, 4.0f, radius * 0.44f);
        g.setColour(neonPink());
        g.fillPath(pointer, juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
    }
};

class StandaloneMasteringComponent : public juce::AudioAppComponent,
                                     public juce::FileDragAndDropTarget,
                                     private juce::Timer
{
public:
    StandaloneMasteringComponent()
    {
        formatManager.registerBasicFormats();
        readAheadThread.startThread();
        processor.prepareToPlay(44100.0, 512);

        setLookAndFeel(&lookAndFeel);

        title.setText("SoraSleep Master", juce::dontSendNotification);
        title.setFont(juce::Font(18.5f, juce::Font::bold));
        title.setColour(juce::Label::textColourId, juce::Colours::white);
        title.setJustificationType(juce::Justification::centredLeft);

        fileInfo.setText("Drop WAV here or copy WAV path, then LOAD", juce::dontSendNotification);
        fileInfo.setColour(juce::Label::textColourId, juce::Colour(0xffb7d7ff));
        fileInfo.setFont(juce::Font(13.0f, juce::Font::plain));

        configureButton(loadButton, "LOAD");
        configureButton(playButton, "PLAY");
        configureButton(loopButton, "LOOP");
        configureButton(exportButton, "EXPORT");
        configureButton(batchButton, "BATCH");
        configureButton(presetButton, "PRESETS");
        configureButton(autoSongButton, "AUTO SONG");
        configureButton(autoBatchButton, "AUTO BATCH");
        configureButton(batchReviewButton, "BATCH REVIEW");
        configureButton(autoMasterButton, "AUTO MASTER");
        configureButton(referenceButton, "REF");
        configureButton(donateButton, "PAYPAL");
        configureButton(rawButton, "RAW");
        configureButton(masteredButton, "MASTERED");
        configureButton(deltaButton, "DELTA");
        configureButton(autoAbButton, "AUTO A/B");
        configureButton(levelMatchButton, "LEVEL MATCH");
        configureButton(undoButton, "UNDO");
        configureButton(snapshotButton, "SNAP");
        configureButton(lowCutButton, "LOW CUT");
        configureButton(hiCutButton, "HI CUT");
        configureButton(maximizerButton, "MAX");
        configureButton(stereoButton, "STEREO");
        configureButton(bassButton, "BASS");
        configureButton(midButton, "MID");
        configureButton(highButton, "HIGH");

        loopButton.setClickingTogglesState(true);
        rawButton.setClickingTogglesState(true);
        masteredButton.setClickingTogglesState(true);
        deltaButton.setClickingTogglesState(true);
        autoAbButton.setClickingTogglesState(true);
        levelMatchButton.setClickingTogglesState(true);
        lowCutButton.setClickingTogglesState(true);
        hiCutButton.setClickingTogglesState(true);
        maximizerButton.setClickingTogglesState(true);
        masteredButton.setToggleState(true, juce::dontSendNotification);
        levelMatchButton.setToggleState(true, juce::dontSendNotification);

        configureCombo(genreBox, ParameterIDs::genreLabels);
        configureCombo(intensityBox, ParameterIDs::intensityModeLabels);
        configureCombo(exportDepthBox, juce::StringArray {
            "Hi-Res 24 Native / -1 TP",
            "Strict 24 Streaming / -2 TP",
            "Apple TIDAL Qobuz 24",
            "CD 16 Dither / -2 TP",
            "Archive 32 Float"
        });
        configureCombo(stemRoleBox, stemRoleLabels());
        genreBox.setSelectedItemIndex(0, juce::dontSendNotification);
        intensityBox.setSelectedItemIndex(1, juce::dontSendNotification);
        exportDepthBox.setSelectedItemIndex(0, juce::dontSendNotification);
        stemRoleBox.setSelectedItemIndex(stemRoleToIndex(loadedStemRole), juce::dontSendNotification);

        configureSlider(inputSlider, " dB");
        configureSlider(outputSlider, " dB");
        configureSlider(toneSlider);
        configureSlider(punchSlider);
        configureSlider(warmthSlider);
        configureSlider(widthSlider);
        configureSlider(loudnessSlider);
        configureSlider(glueSlider);
        configureSlider(multibandSlider);
        configureSlider(limiterDriveSlider);
        configureSlider(ceilingSlider, " dB");
        configureAuxSlider(fadeInSlider, 0.0);
        configureAuxSlider(fadeOutSlider, 0.0);
        configureAuxSlider(tapeHissSlider, 0.0);
        configureBipolarAuxSlider(bassDetailSlider, 0.0);
        configureBipolarAuxSlider(mudSlider, 0.0);
        configureBipolarAuxSlider(midDetailSlider, 0.0);
        configureBipolarAuxSlider(trebleSlider, 0.0);
        configureAuxSlider(monoLowSlider, 0.0);
        configureAuxSlider(monoHighSlider, 0.0);
        configureAuxSlider(analogLifeSlider, 0.0);
        configureAuxSlider(deChirpSlider, 0.0);
        configureAuxSlider(deEsserSlider, 0.0);
        configureAuxSlider(oddExciterSlider, 0.0);
        configureAuxSlider(evenExciterSlider, 0.0);

        inputAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::inputGainDb, inputSlider);
        outputAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::outputGainDb, outputSlider);
        toneAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::toneMacro, toneSlider);
        punchAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::punchMacro, punchSlider);
        warmthAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::warmthMacro, warmthSlider);
        widthAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::widthMacro, widthSlider);
        loudnessAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::loudnessMacro, loudnessSlider);
        genreAttachment = std::make_unique<ComboBoxAttachment>(processor.parameters, ParameterIDs::selectedGenre, genreBox);
        intensityAttachment = std::make_unique<ComboBoxAttachment>(processor.parameters, ParameterIDs::intensityMode, intensityBox);
        lowCutAttachment = std::make_unique<ButtonAttachment>(processor.parameters, ParameterIDs::lowCutEnabled, lowCutButton);
        highCutAttachment = std::make_unique<ButtonAttachment>(processor.parameters, ParameterIDs::highCutEnabled, hiCutButton);
        tapeHissAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::tapeHiss, tapeHissSlider);
        bassDetailAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::bassTrim, bassDetailSlider);
        mudAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::mudTrim, mudSlider);
        midDetailAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::midTrim, midDetailSlider);
        trebleAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::trebleTrim, trebleSlider);
        monoLowAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::monoLow, monoLowSlider);
        monoHighAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::monoHigh, monoHighSlider);
        analogLifeAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::analogLife, analogLifeSlider);
        deChirpAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::deChirp, deChirpSlider);
        deEsserAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::deEsser, deEsserSlider);
        oddExciterAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::oddExciter, oddExciterSlider);
        evenExciterAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::evenExciter, evenExciterSlider);
        glueAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::glueAmount, glueSlider);
        multibandAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::multibandTightness, multibandSlider);
        maximizerAttachment = std::make_unique<ButtonAttachment>(processor.parameters, ParameterIDs::maximizerEnabled, maximizerButton);
        limiterDriveAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::limiterDrive, limiterDriveSlider);
        ceilingAttachment = std::make_unique<SliderAttachment>(processor.parameters, ParameterIDs::limiterCeilingDb, ceilingSlider);

        loadButton.onClick = [this] { showLoadMenu(); };
        playButton.onClick = [this] { togglePlayback(); };
        exportButton.onClick = [this] { exportNextToSource(); };
        batchButton.onClick = [this] { showBatchMenu(); };
        presetButton.onClick = [this] { showPresetMenu(); };
        autoSongButton.onClick = [this] { runAutoSongWorkflow(); };
        autoBatchButton.onClick = [this] { showAutoBatchMenu(); };
        batchReviewButton.onClick = [this] { showBatchReviewMenu(); };
        autoMasterButton.onClick = [this] { showAutoMasterMenu(); };
        referenceButton.onClick = [this] { toggleReferenceMonitoring(); };
        donateButton.onClick = [this] { openDonateLink(); };
        rawButton.onClick = [this]
        {
            setMonitoringMode(false);
        };
        masteredButton.onClick = [this]
        {
            setMonitoringMode(true);
        };
        deltaButton.onClick = [this] { setMonitoringMode(true); };
        undoButton.onClick = [this] { restoreUndoSnapshot(); };
        snapshotButton.onClick = [this] { showSnapshotMenu(); };
        stereoButton.onClick = [this] { applyQuickFix(QuickFix::Stereo); };
        bassButton.onClick = [this] { applyQuickFix(QuickFix::Bass); };
        midButton.onClick = [this] { applyQuickFix(QuickFix::Mid); };
        highButton.onClick = [this] { applyQuickFix(QuickFix::High); };
        genreBox.onChange = [this] { loadSelectedFactoryPreset(); };
        intensityBox.onChange = [this] { loadSelectedFactoryPreset(); };
        stemRoleBox.onChange = [this] { setStemRoleFromUi(); };

        for (auto* component : getComponents())
            addAndMakeVisible(component);

        genreBox.setVisible(false);
        intensityBox.setVisible(false);
        updatePresetButtonText();
        setSize(1280, 960);
        setAudioChannels(0, 2);
        startTimerHz(30);
    }

    ~StandaloneMasteringComponent() override
    {
        {
            const juce::ScopedLock lock(bufferLock);
            transportSource.stop();
            transportSource.setSource(nullptr);
            referenceTransportSource.stop();
            referenceTransportSource.setSource(nullptr);
            readerSource = nullptr;
            referenceReaderSource = nullptr;
        }

        readAheadThread.stopThread(3000);
        shutdownAudio();
        setLookAndFeel(nullptr);
    }

    bool isInterestedInFileDrag(const juce::StringArray& files) override
    {
        for (const auto& file : files)
            if (isSupportedAudioFile(juce::File(file)) || isSupportedMidiFile(juce::File(file)))
                return true;

        return false;
    }

    void filesDropped(const juce::StringArray& files, int, int) override
    {
        for (const auto& path : files)
        {
            const juce::File file(path);
            if (isSupportedAudioFile(file))
            {
                loadFile(file);
                return;
            }

            if (isSupportedMidiFile(file))
            {
                loadMidiFile(file);
                return;
            }
        }
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (seekWaveformArea.contains(event.getPosition()))
        {
            seekToWaveformPosition(event.x);
            isSeekingWithMouse = true;
        }
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (isSeekingWithMouse)
            seekToWaveformPosition(event.x);
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        isSeekingWithMouse = false;
    }

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override
    {
        deviceSampleRate = sampleRate;
        processor.prepareToPlay(sampleRate, samplesPerBlockExpected);
        transportSource.prepareToPlay(samplesPerBlockExpected, sampleRate);
        referenceTransportSource.prepareToPlay(samplesPerBlockExpected, sampleRate);
        outputScratch.setSize(2, samplesPerBlockExpected, false, false, true);
    }

    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        bufferToFill.clearActiveBufferRegion();

        const juce::ScopedLock lock(bufferLock);
        if (listeningReference)
        {
            if (referenceReaderSource == nullptr)
                return;

            referenceTransportSource.getNextAudioBlock(bufferToFill);
            if (referenceTransportSource.hasStreamFinished())
            {
                if (loopButton.getToggleState())
                {
                    referenceTransportSource.setPosition(0.0);
                    referenceTransportSource.start();
                }
                else
                {
                    referenceTransportSource.stop();
                    isPlaying = false;
                }
            }
            return;
        }

        if (readerSource == nullptr)
            return;

        transportSource.getNextAudioBlock(bufferToFill);
        const auto sourceStartSample = transportSource.getCurrentPosition() * sourceSampleRate;

        if (transportSource.hasStreamFinished())
        {
            if (loopButton.getToggleState())
            {
                transportSource.setPosition(0.0);
                transportSource.start();
            }
            else
            {
                transportSource.stop();
                isPlaying = false;
            }
        }

        if (playingMastered)
        {
            auto* output = bufferToFill.buffer;
            const auto startSample = bufferToFill.startSample;
            const auto numSamples = bufferToFill.numSamples;
            const auto outputChannels = juce::jmin(2, output->getNumChannels());

            outputScratch.setSize(outputChannels, numSamples, false, false, true);
            rawScratch.setSize(outputChannels, numSamples, false, false, true);
            for (int channel = 0; channel < outputChannels; ++channel)
            {
                outputScratch.copyFrom(channel, 0, *output, channel, startSample, numSamples);
                rawScratch.copyFrom(channel, 0, *output, channel, startSample, numSamples);
            }

            juce::MidiBuffer midi;
            processor.processBlock(outputScratch, midi);
            applyStandaloneMasteringControls(outputScratch, sourceStartSample, sourceSampleRate);
            applyLevelMatchIfNeeded(outputScratch, rawScratch);
            applySafetyCeiling(outputScratch, numSamples);

            if (deltaButton.getToggleState())
            {
                for (int channel = 0; channel < outputChannels; ++channel)
                    outputScratch.addFrom(channel, 0, rawScratch, channel, 0, numSamples, -1.0f);
            }

            for (int channel = 0; channel < outputChannels; ++channel)
                output->copyFrom(channel, startSample, outputScratch, channel, 0, numSamples);
        }
    }

    void releaseResources() override
    {
        transportSource.releaseResources();
        referenceTransportSource.releaseResources();
        processor.releaseResources();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(bg());
        const auto full = getLocalBounds().toFloat();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff071425), full.getX(), full.getY(),
                                               bg(), full.getRight(), full.getBottom(), false));
        g.fillRect(getLocalBounds());
        g.setColour(neonOrange().withAlpha(0.035f));
        for (int x = 0; x < getWidth(); x += 48)
            g.drawVerticalLine(x, 0.0f, static_cast<float>(getHeight()));
        for (int y = 0; y < getHeight(); y += 48)
            g.drawHorizontalLine(y, 0.0f, static_cast<float>(getWidth()));

        auto bounds = getLocalBounds().reduced(18);
        auto rack = bounds.removeFromBottom(controlRackHeight);
        bounds.removeFromBottom(14);
        auto sidebar = bounds.removeFromLeft(sidebarWidth);
        bounds.removeFromLeft(14);
        auto inspector = bounds.removeFromRight(inspectorWidth);
        bounds.removeFromRight(14);

        auto top = bounds.removeFromTop(topBarHeight);
        bounds.removeFromTop(14);
        drawHeader(g, sidebar);
        drawTopBar(g, top);
        drawInspector(g, inspector);

        auto wave = bounds.removeFromTop(waveformHeight);
        drawWaveform(g, wave);

        bounds.removeFromTop(14);
        auto analyser = bounds.removeFromTop(analyserHeight);
        drawAnalyser(g, analyser);

        drawControlPanel(g, rack);

        drawDropHint(g);
    }

    void resized() override
    {
        sliderLabels.clear();

        auto bounds = getLocalBounds().reduced(24);
        auto rack = bounds.removeFromBottom(controlRackHeight - 10);
        bounds.removeFromBottom(14);
        auto sidebar = bounds.removeFromLeft(sidebarWidth);
        bounds.removeFromLeft(14);
        auto inspector = bounds.removeFromRight(inspectorWidth);
        bounds.removeFromRight(14);

        auto top = bounds.removeFromTop(topBarHeight);
        bounds.removeFromTop(14);

        auto sideInner = sidebar.reduced(12);
        title.setBounds(sideInner.removeFromTop(52).withTrimmedRight(58));
        sideInner.removeFromTop(14);
        loadButton.setBounds(sideInner.removeFromTop(34));
        sideInner.removeFromTop(8);
        auto playRow = sideInner.removeFromTop(34);
        playButton.setBounds(playRow.removeFromLeft((playRow.getWidth() - 8) / 2));
        playRow.removeFromLeft(8);
        loopButton.setBounds(playRow);
        sideInner.removeFromTop(8);
        auto exportRow = sideInner.removeFromTop(34);
        exportButton.setBounds(exportRow.removeFromLeft((exportRow.getWidth() - 8) / 2));
        exportRow.removeFromLeft(8);
        batchButton.setBounds(exportRow);
        sideInner.removeFromTop(8);
        presetButton.setBounds(sideInner.removeFromTop(34));
        sideInner.removeFromTop(8);
        auto workflowRow = sideInner.removeFromTop(34);
        autoSongButton.setBounds(workflowRow.removeFromLeft((workflowRow.getWidth() - 8) / 2));
        workflowRow.removeFromLeft(8);
        autoBatchButton.setBounds(workflowRow);
        sideInner.removeFromTop(8);
        batchReviewButton.setBounds(sideInner.removeFromTop(34));
        sideInner.removeFromTop(14);
        auto aiRow = sideInner.removeFromTop(34);
        autoMasterButton.setBounds(aiRow.removeFromLeft(aiRow.getWidth() - 58));
        aiRow.removeFromLeft(8);
        referenceButton.setBounds(aiRow);
        sideInner.removeFromTop(18);
        stemRoleBox.setBounds(sideInner.removeFromTop(34));
        sideInner.removeFromTop(8);
        exportDepthBox.setBounds(sideInner.removeFromTop(34));
        sideInner.removeFromTop(12);
        donateButton.setBounds(sideInner.removeFromTop(34));
        auto fileArea = sidebar.reduced(12);
        fileInfo.setBounds(fileArea.removeFromBottom(74));

        auto monitor = top.reduced(12, 14);
        rawButton.setBounds(monitor.removeFromLeft(84));
        monitor.removeFromLeft(8);
        masteredButton.setBounds(monitor.removeFromLeft(108));
        monitor.removeFromLeft(8);
        deltaButton.setBounds(monitor.removeFromLeft(76));
        monitor.removeFromLeft(14);
        autoAbButton.setBounds(monitor.removeFromLeft(98));
        monitor.removeFromLeft(8);
        levelMatchButton.setBounds(monitor.removeFromLeft(126));
        monitor.removeFromLeft(14);
        undoButton.setBounds(monitor.removeFromLeft(66));
        monitor.removeFromLeft(8);
        snapshotButton.setBounds(monitor.removeFromLeft(74));

        auto inspectInner = inspector.reduced(12);
        inspectInner.removeFromTop(30);
        auto safetyRow = inspectInner.removeFromTop(32);
        maximizerButton.setBounds(safetyRow.removeFromLeft(68));
        safetyRow.removeFromLeft(8);
        lowCutButton.setBounds(safetyRow.removeFromLeft(82));
        safetyRow.removeFromLeft(8);
        hiCutButton.setBounds(safetyRow);
        inspectInner.removeFromTop(34);
        auto quickRow = inspectInner.removeFromTop(32);
        stereoButton.setBounds(quickRow.removeFromLeft((quickRow.getWidth() - 8) / 2));
        quickRow.removeFromLeft(8);
        bassButton.setBounds(quickRow);
        inspectInner.removeFromTop(8);
        quickRow = inspectInner.removeFromTop(32);
        midButton.setBounds(quickRow.removeFromLeft((quickRow.getWidth() - 8) / 2));
        quickRow.removeFromLeft(8);
        highButton.setBounds(quickRow);

        auto sliderArea = rack.reduced(12, 34);
        constexpr int moduleCount = 6;
        constexpr int moduleGap = 10;
        const auto moduleWidth = (sliderArea.getWidth() - moduleGap * (moduleCount - 1)) / moduleCount;

        auto placeModule = [this, moduleWidth](juce::Rectangle<int>& area,
                                               std::initializer_list<std::pair<juce::Slider*, const char*>> controls)
        {
            auto module = area.removeFromLeft(moduleWidth);
            area.removeFromLeft(10);
            auto cells = module.reduced(4, 0);
            const auto cellW = cells.getWidth() / 2;
            const auto cellH = cells.getHeight() / 3;
            int index = 0;
            for (auto item : controls)
            {
                const auto col = index % 2;
                const auto row = index / 2;
                auto cell = juce::Rectangle<int>(cells.getX() + col * cellW,
                                                 cells.getY() + row * cellH,
                                                 col == 1 ? cells.getRight() - (cells.getX() + col * cellW) : cellW,
                                                 cellH);
                placeSlider(*item.first, cell, item.second);
                ++index;
            }
        };

        placeModule(sliderArea, { { &inputSlider, "Input" }, { &outputSlider, "Output" },
                                  { &toneSlider, "Tone" }, { &loudnessSlider, "Loud" } });
        placeModule(sliderArea, { { &bassDetailSlider, "Bass" }, { &mudSlider, "Mud" },
                                  { &midDetailSlider, "Mid" }, { &trebleSlider, "Treble" } });
        placeModule(sliderArea, { { &widthSlider, "Width" }, { &monoLowSlider, "Mono Low" },
                                  { &monoHighSlider, "Mono High" } });
        placeModule(sliderArea, { { &punchSlider, "Punch" }, { &glueSlider, "Glue" },
                                  { &multibandSlider, "MB Tight" }, { &limiterDriveSlider, "Drive" },
                                  { &ceilingSlider, "Ceiling" } });
        placeModule(sliderArea, { { &warmthSlider, "Warmth" }, { &tapeHissSlider, "Hiss" },
                                  { &analogLifeSlider, "Analog" }, { &oddExciterSlider, "Odd" },
                                  { &evenExciterSlider, "Even" } });
        placeModule(sliderArea, { { &deChirpSlider, "De-Chirp" }, { &deEsserSlider, "De-Esser" },
                                  { &fadeInSlider, "Fade In" }, { &fadeOutSlider, "Fade Out" } });

    }

    void openFileFromCommandLine(const juce::File& file)
    {
        logMessage("command line open request: " + file.getFullPathName());
        if (file.existsAsFile())
            loadFile(file);
        else
            logMessage("command line file missing");
    }

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct AnalysisStats
    {
        bool valid = false;
        double durationSeconds = 0.0;
        double sampleRate = 0.0;
        int channels = 0;
        float peakDb = -120.0f;
        float truePeakDb = -120.0f;
        float rmsDb = -120.0f;
        float estimatedLufs = -120.0f;
        float momentaryLufs = -120.0f;
        float shortTermLufs = -120.0f;
        float loudnessRangeDb = 0.0f;
        float crestDb = 0.0f;
        float stereoWidth = 0.0f;
        float correlation = 1.0f;
        bool tonalBalanceValid = false;
        float lowBalance = 0.25f;
        float mudBalance = 0.25f;
        float midBalance = 0.25f;
        float highBalance = 0.25f;
        int64_t clippingSamples = 0;
        juce::String summary;
        juce::String suggestion;
    };

    struct TonalTarget
    {
        float low = 0.25f;
        float mud = 0.25f;
        float mid = 0.25f;
        float high = 0.25f;
    };

    struct ReferenceMatchState
    {
        bool valid = false;
        bool usedReference = false;
        float targetLufs = -14.0f;
        float matchPercent = 0.0f;
        TonalTarget target;
        TonalTarget delta;
        juce::String summary;
        juce::String suggestion;
    };

    struct RenderQualityStats
    {
        float peak = 0.0f;
        double squareTotal = 0.0;
        int64_t samplesMeasured = 0;
        int64_t clippedSamples = 0;

        void addBuffer(const juce::AudioBuffer<float>& buffer, int numSamples)
        {
            const auto samplesToRead = juce::jmin(numSamples, buffer.getNumSamples());
            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            {
                const auto* samples = buffer.getReadPointer(channel);
                for (int sample = 0; sample < samplesToRead; ++sample)
                {
                    const auto value = samples[sample];
                    const auto absValue = std::abs(value);
                    peak = juce::jmax(peak, absValue);
                    squareTotal += static_cast<double>(value) * static_cast<double>(value);
                    ++samplesMeasured;
                    if (absValue >= 0.999f)
                        ++clippedSamples;
                }
            }
        }

        float getPeakDb() const
        {
            return juce::Decibels::gainToDecibels(juce::jmax(peak, 0.000001f));
        }

        float getRmsDb() const
        {
            if (samplesMeasured <= 0)
                return -120.0f;

            const auto rms = std::sqrt(squareTotal / static_cast<double>(samplesMeasured));
            return juce::Decibels::gainToDecibels(static_cast<float>(juce::jmax(rms, 0.000001)));
        }

        juce::String makeSummary() const
        {
            return "Export QA: peak " + juce::String(getPeakDb(), 1)
                + " dB, RMS " + juce::String(getRmsDb(), 1)
                + " dB" + (clippedSamples > 0 ? ", clips " + juce::String(clippedSamples) : ", clean");
        }

        juce::String makeWarning() const
        {
            juce::StringArray warnings;
            if (clippedSamples > 0 || getPeakDb() > -0.3f)
                warnings.add("peak risk");
            if (getRmsDb() > -8.0f)
                warnings.add("very compressed");
            if (getRmsDb() < -24.0f)
                warnings.add("quiet render");
            if (warnings.isEmpty())
                warnings.add("ready");
            return warnings.joinIntoString(", ");
        }
    };

    struct ExportResult
    {
        bool success = false;
        juce::File renderedFile;
        juce::File reportFile;
        AnalysisStats renderedAnalysis;
        RenderQualityStats renderStats;
        juce::String summary;
        juce::String error;
    };

    struct BatchItemResult
    {
        int index = 0;
        juce::File sourceFile;
        ExportResult exportResult;
        juce::String status;
        juce::String error;
        juce::String stemRole;
        juce::String presetName;
        juce::String chainNote;
        juce::String midiSummary;
        juce::String matchSummary;
        juce::String cohesionSummary;
        juce::String releaseStatus;
        float cohesionScore = 0.0f;
    };

    struct MasterSnapshot
    {
        bool valid = false;
        juce::MemoryBlock state;
        juce::String name;
        juce::String summary;
        ReferenceMatchState referenceMatch;
        SectionMasteringState sectionMastering;
        juce::String stemProfileSummary;
        juce::String chainNote;
        juce::Time capturedAt;
    };

    struct ReleaseCheck
    {
        enum class Status
        {
            Pass,
            Warn,
            Fail
        };

        juce::String label;
        juce::String value;
        juce::String fix;
        Status status = Status::Pass;
    };

    struct BatchCohesionTarget
    {
        bool valid = false;
        float lufs = -14.0f;
        float low = 0.30f;
        float mud = 0.18f;
        float mid = 0.28f;
        float high = 0.24f;
        float stereoWidth = 0.46f;
        float crest = 9.0f;
        juce::String summary;
    };

    static juce::String formatLufs(float value)
    {
        return juce::String(value, 1) + " LUFS";
    }

    static juce::String makeMasterQualityVerdict(const AnalysisStats& stats, int64_t clippedSamples)
    {
        if (!stats.valid)
            return "analysis pending";

        juce::StringArray warnings;
        if (clippedSamples > 0 || stats.clippingSamples > 0)
            warnings.add("clips");
        if (stats.truePeakDb > -1.0f)
            warnings.add("TP risk");
        if (stats.estimatedLufs > -8.0f)
            warnings.add("too hot");
        else if (stats.estimatedLufs > -10.0f)
            warnings.add("very loud");
        else if (stats.estimatedLufs < -18.0f)
            warnings.add("quiet");
        if (stats.crestDb < 6.5f)
            warnings.add("low punch");
        if (stats.loudnessRangeDb < 3.0f && stats.estimatedLufs > -13.0f)
            warnings.add("flat dynamics");
        if (stats.correlation < 0.10f)
            warnings.add("phase risk");

        if (warnings.isEmpty())
            warnings.add("streaming ready");
        return warnings.joinIntoString(", ");
    }

    static juce::String makeMasterQualitySummary(const AnalysisStats& stats, int64_t clippedSamples)
    {
        if (!stats.valid)
            return "Pro QA: analysis pending";

        return "Pro QA: " + formatLufs(stats.estimatedLufs)
            + ", " + juce::String(stats.truePeakDb, 1) + " dBTP"
            + ", crest " + juce::String(stats.crestDb, 1) + " dB | "
            + makeMasterQualityVerdict(stats, clippedSamples);
    }

    static juce::StringArray makeMasterQualityChecks(const AnalysisStats& stats, int64_t clippedSamples)
    {
        juce::StringArray checks;
        if (!stats.valid)
        {
            checks.add("Render analysis was not available.");
            return checks;
        }

        checks.add(stats.truePeakDb <= -1.0f
                       ? "True peak headroom: OK for conservative streaming delivery."
                       : "True peak headroom: reduce ceiling/output to reach about -1.0 dBTP.");
        checks.add(stats.estimatedLufs >= -18.0f && stats.estimatedLufs <= -9.0f
                       ? "Integrated loudness: in a practical streaming/mastering range."
                       : stats.estimatedLufs < -18.0f
                             ? "Integrated loudness: quiet compared with typical mastered releases."
                             : "Integrated loudness: very loud; check distortion and fatigue.");
        checks.add(stats.crestDb >= 7.0f
                       ? "Crest factor: punch/dynamics are still present."
                       : "Crest factor: low; avoid extra loudness drive.");
        checks.add(stats.correlation >= 0.15f
                       ? "Stereo phase: mono compatibility looks acceptable."
                       : "Stereo phase: risky; narrow sides or increase mono-low.");
        checks.add((clippedSamples + stats.clippingSamples) == 0
                       ? "Sample clipping: none detected."
                       : "Sample clipping: detected; lower input/output or limiter ceiling.");
        return checks;
    }

    static std::vector<ReleaseCheck> makeReleaseChecks(const AnalysisStats& stats, int64_t clippedSamples)
    {
        using Status = ReleaseCheck::Status;
        std::vector<ReleaseCheck> checks;
        if (!stats.valid)
            return checks;

        const auto totalClips = clippedSamples + stats.clippingSamples;
        checks.push_back({
            "Clips",
            totalClips == 0 ? "none" : juce::String(totalClips),
            totalClips == 0 ? "OK" : "Lower input/output or enable MAX.",
            totalClips == 0 ? Status::Pass : Status::Fail
        });

        checks.push_back({
            "True Peak",
            juce::String(stats.truePeakDb, 1) + " dBTP",
            stats.truePeakDb <= -1.0f ? "OK" : "Set ceiling near -1.8 dBTP.",
            stats.truePeakDb <= -1.0f ? Status::Pass : Status::Fail
        });

        const auto loudnessStatus = stats.estimatedLufs > -8.0f || stats.estimatedLufs < -20.0f
            ? Status::Fail
            : ((stats.estimatedLufs > -10.0f || stats.estimatedLufs < -18.0f) ? Status::Warn : Status::Pass);
        checks.push_back({
            "Loudness",
            juce::String(stats.estimatedLufs, 1) + " LUFS",
            loudnessStatus == Status::Pass ? "OK" : (stats.estimatedLufs > -10.0f ? "Reduce loudness/drive." : "Use Auto Master lift."),
            loudnessStatus
        });

        const auto dynamicsStatus = stats.crestDb < 6.0f ? Status::Fail : (stats.crestDb < 8.0f ? Status::Warn : Status::Pass);
        checks.push_back({
            "Dynamics",
            juce::String(stats.crestDb, 1) + " dB crest",
            dynamicsStatus == Status::Pass ? "OK" : "Reduce glue/drive, keep punch.",
            dynamicsStatus
        });

        const auto stereoStatus = stats.correlation < 0.05f ? Status::Fail : (stats.correlation < 0.15f ? Status::Warn : Status::Pass);
        checks.push_back({
            "Mono Safe",
            juce::String(stats.correlation, 2),
            stereoStatus == Status::Pass ? "OK" : "Narrow width or raise Mono Low.",
            stereoStatus
        });

        const auto lraStatus = stats.loudnessRangeDb < 2.5f && stats.estimatedLufs > -13.0f ? Status::Warn : Status::Pass;
        checks.push_back({
            "LRA",
            juce::String(stats.loudnessRangeDb, 1) + " LU",
            lraStatus == Status::Pass ? "OK" : "Avoid extra compression.",
            lraStatus
        });

        return checks;
    }

    static juce::String makeReleaseReadinessLabel(const AnalysisStats& stats, int64_t clippedSamples)
    {
        const auto checks = makeReleaseChecks(stats, clippedSamples);
        auto fails = 0;
        auto warnings = 0;
        for (const auto& check : checks)
        {
            if (check.status == ReleaseCheck::Status::Fail)
                ++fails;
            else if (check.status == ReleaseCheck::Status::Warn)
                ++warnings;
        }

        if (fails > 0)
            return "FIX " + juce::String(fails) + " / WARN " + juce::String(warnings);
        if (warnings > 0)
            return "WARN " + juce::String(warnings);
        return "RELEASE READY";
    }

    static juce::String makeReleaseStatusCode(const AnalysisStats& stats, int64_t clippedSamples)
    {
        const auto label = makeReleaseReadinessLabel(stats, clippedSamples);
        if (label.contains("FIX"))
            return "FIX";
        if (label.contains("WARN"))
            return "WARN";
        return stats.valid ? "OK" : "SKIP";
    }

    static juce::String makeLowEndCheckSummary(const AnalysisStats& stats)
    {
        if (!stats.valid || !stats.tonalBalanceValid)
            return "Low-end: analysis pending";

        juce::StringArray flags;
        if (stats.lowBalance > 0.38f)
            flags.add("sub heavy");
        if (stats.mudBalance > 0.23f)
            flags.add("mud build-up");
        if (stats.correlation < 0.18f && stats.stereoWidth > 0.70f)
            flags.add("wide low risk");
        if (stats.lowBalance < 0.22f)
            flags.add("thin low-end");

        if (flags.isEmpty())
            return "Low-end: controlled";
        return "Low-end: " + flags.joinIntoString(", ");
    }

    static juce::String makeAiSuggestionSummary(const AnalysisStats& stats,
                                                const juce::String& genreId,
                                                const juce::String& intensityId,
                                                bool hasMidiMap)
    {
        if (!stats.valid)
            return "AI Suggestions: load a WAV first";

        juce::StringArray suggestions;
        const auto targetLufs = getTargetLufs(genreId, intensityId);
        if (stats.truePeakDb > -1.0f)
            suggestions.add("ceiling -> -1.8 dBTP");
        if (stats.estimatedLufs < targetLufs - 2.0f)
            suggestions.add("lift toward " + juce::String(targetLufs, 1) + " LUFS");
        else if (stats.estimatedLufs > targetLufs + 2.0f)
            suggestions.add("reduce drive/loudness");
        if (stats.tonalBalanceValid && stats.mudBalance > 0.22f)
            suggestions.add("cut mud");
        if (stats.tonalBalanceValid && stats.highBalance > 0.30f)
            suggestions.add("de-ess/de-chirp");
        if (stats.correlation < 0.15f)
            suggestions.add("mono-safe width");
        if (hasMidiMap)
            suggestions.add("section-aware polish");

        if (suggestions.isEmpty())
            suggestions.add("subtle polish only");

        return "AI Suggestions: " + suggestions.joinIntoString(" | ");
    }

    static float calculateCohesionScore(const AnalysisStats& stats, const BatchCohesionTarget& target)
    {
        if (!stats.valid || !target.valid)
            return 0.0f;

        auto error = std::abs(stats.estimatedLufs - target.lufs) / 8.0f
                   + std::abs(stats.crestDb - target.crest) / 12.0f
                   + std::abs(stats.stereoWidth - target.stereoWidth) / 1.2f;
        if (stats.tonalBalanceValid)
        {
            error += std::abs(stats.lowBalance - target.low) * 1.2f
                   + std::abs(stats.mudBalance - target.mud) * 1.4f
                   + std::abs(stats.midBalance - target.mid)
                   + std::abs(stats.highBalance - target.high);
        }
        return juce::jlimit(0.0f, 100.0f, 100.0f - error * 58.0f);
    }

    enum class StemRole
    {
        FullMix,
        Vocal,
        Drums,
        Bass,
        Instrumental,
        Other
    };

    enum class QuickFix
    {
        Stereo,
        Bass,
        Mid,
        High
    };

    struct BiquadState
    {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
        double z1 = 0.0;
        double z2 = 0.0;

        float process(float input)
        {
            const auto x = static_cast<double>(input);
            const auto y = b0 * x + z1;
            z1 = b1 * x + z2 - a1 * y;
            z2 = b2 * x - a2 * y;
            return static_cast<float>(y);
        }
    };

    struct TruePeakState
    {
        double p0 = 0.0;
        double p1 = 0.0;
        double p2 = 0.0;
        int samplesSeen = 0;

        float scan(float input)
        {
            const auto x = static_cast<double>(input);
            auto peak = std::abs(x);

            if (samplesSeen == 0)
            {
                p0 = x;
                ++samplesSeen;
                return static_cast<float>(peak);
            }

            if (samplesSeen == 1)
            {
                p1 = x;
                ++samplesSeen;
                return static_cast<float>(peak);
            }

            if (samplesSeen == 2)
            {
                p2 = x;
                ++samplesSeen;
                return static_cast<float>(peak);
            }

            for (auto t : { 0.25, 0.5, 0.75 })
            {
                const auto t2 = t * t;
                const auto t3 = t2 * t;
                const auto interpolated = 0.5 * ((2.0 * p1)
                                                  + (-p0 + p2) * t
                                                  + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - x) * t2
                                                  + (-p0 + 3.0 * p1 - 3.0 * p2 + x) * t3);
                peak = juce::jmax(peak, std::abs(interpolated));
            }

            p0 = p1;
            p1 = p2;
            p2 = x;
            return static_cast<float>(peak);
        }
    };

    struct LoudnessStats
    {
        float integrated = -120.0f;
        float momentary = -120.0f;
        float shortTerm = -120.0f;
        float range = 0.0f;
    };

    std::vector<juce::Component*> getComponents()
    {
        return {
            &title, &fileInfo, &loadButton, &playButton, &loopButton, &exportButton, &batchButton, &autoMasterButton,
            &referenceButton, &presetButton, &autoSongButton, &autoBatchButton, &batchReviewButton, &donateButton, &exportDepthBox, &stemRoleBox,
            &rawButton, &masteredButton, &deltaButton, &autoAbButton, &levelMatchButton, &undoButton, &snapshotButton,
            &lowCutButton, &hiCutButton, &maximizerButton, &stereoButton, &bassButton, &midButton, &highButton,
            &genreBox, &intensityBox, &inputSlider, &outputSlider, &toneSlider, &punchSlider,
            &warmthSlider, &widthSlider, &loudnessSlider, &fadeInSlider, &fadeOutSlider,
            &tapeHissSlider, &bassDetailSlider, &mudSlider, &midDetailSlider, &trebleSlider,
            &monoLowSlider, &monoHighSlider, &analogLifeSlider, &deChirpSlider, &deEsserSlider,
            &oddExciterSlider, &evenExciterSlider, &glueSlider, &multibandSlider, &limiterDriveSlider, &ceilingSlider
        };
    }

    std::vector<juce::Slider*> getAuxSliders()
    {
        return {
            &fadeInSlider, &fadeOutSlider, &tapeHissSlider, &bassDetailSlider, &mudSlider,
            &midDetailSlider, &trebleSlider, &monoLowSlider, &monoHighSlider, &analogLifeSlider,
            &deChirpSlider, &deEsserSlider, &oddExciterSlider, &evenExciterSlider
        };
    }

    void configureButton(juce::TextButton& button, const juce::String& text)
    {
        button.setButtonText(text);
        button.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        button.setColour(juce::TextButton::textColourOnId, juce::Colour(0xff101010));
    }

    void configureCombo(juce::ComboBox& combo, const juce::StringArray& labels)
    {
        combo.addItemList(labels, 1);
        combo.setJustificationType(juce::Justification::centredLeft);
    }

    void configureSlider(juce::Slider& slider, const juce::String& suffix = {})
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 74, 18);
        slider.setTextValueSuffix(suffix);
    }

    void configureAuxSlider(juce::Slider& slider, double defaultValue)
    {
        configureSlider(slider);
        slider.setRange(0.0, 1.0, 0.01);
        slider.setValue(defaultValue, juce::dontSendNotification);
    }

    void configureBipolarAuxSlider(juce::Slider& slider, double defaultValue)
    {
        configureSlider(slider);
        slider.setRange(-1.0, 1.0, 0.01);
        slider.setValue(defaultValue, juce::dontSendNotification);
    }

    void placeSlider(juce::Slider& slider, juce::Rectangle<int> area, const juce::String& labelText)
    {
        slider.setName(labelText);
        slider.setBounds(area.reduced(5).withTrimmedTop(16));
        sliderLabels.push_back({ labelText, area.removeFromTop(16) });
    }

    static bool isSupportedAudioFile(const juce::File& file)
    {
        return file.existsAsFile()
            && (file.hasFileExtension("wav")
                || file.hasFileExtension("aif")
                || file.hasFileExtension("aiff"));
    }

    static bool isRenderedMasterFile(const juce::File& file)
    {
        const auto name = file.getFileNameWithoutExtension().toLowerCase();
        return name.contains("sorasleep master") || name.contains("sorasleep_master");
    }

    static StemRole detectStemRoleFromFileName(const juce::File& file)
    {
        const auto name = file.getFileNameWithoutExtension().toLowerCase();
        if (name.contains("vocal") || name.contains("vox") || name.contains("voice") || name.contains("sing"))
            return StemRole::Vocal;
        if (name.contains("drum") || name.contains("beat") || name.contains("percussion") || name.contains("perc"))
            return StemRole::Drums;
        if (name.contains("bass") || name.contains("sub") || name.contains("808"))
            return StemRole::Bass;
        if (name.contains("instrument") || name.contains("accompaniment") || name.contains("music") || name.contains("backing"))
            return StemRole::Instrumental;
        if (name.contains("stem"))
            return StemRole::Other;
        return StemRole::FullMix;
    }

    static juce::String stemRoleLabel(StemRole role)
    {
        switch (role)
        {
            case StemRole::Vocal: return "Vocal stem";
            case StemRole::Drums: return "Drums stem";
            case StemRole::Bass: return "Bass stem";
            case StemRole::Instrumental: return "Instrumental stem";
            case StemRole::Other: return "Stem";
            case StemRole::FullMix:
            default: return "Full mix";
        }
    }

    static juce::StringArray stemRoleLabels()
    {
        return { "Full mix", "Vocal stem", "Drums stem", "Bass stem", "Instrumental stem", "Other stem" };
    }

    static int stemRoleToIndex(StemRole role)
    {
        switch (role)
        {
            case StemRole::Vocal: return 1;
            case StemRole::Drums: return 2;
            case StemRole::Bass: return 3;
            case StemRole::Instrumental: return 4;
            case StemRole::Other: return 5;
            case StemRole::FullMix:
            default: return 0;
        }
    }

    static StemRole stemRoleFromIndex(int index)
    {
        switch (index)
        {
            case 1: return StemRole::Vocal;
            case 2: return StemRole::Drums;
            case 3: return StemRole::Bass;
            case 4: return StemRole::Instrumental;
            case 5: return StemRole::Other;
            case 0:
            default: return StemRole::FullMix;
        }
    }

    static juce::String normalizeCompanionName(juce::String text)
    {
        text = text.toLowerCase();
        for (auto ch : { '-', '_', '.', '(', ')', '[', ']', '{', '}' })
            text = text.replaceCharacter(ch, ' ');

        text = text.replace("  ", " ");
        return text.trim();
    }

    static bool isWeakCompanionToken(const juce::String& token)
    {
        return token.length() < 3
            || token == "wav"
            || token == "mid"
            || token == "midi"
            || token == "stem"
            || token == "stems"
            || token == "suno"
            || token == "master"
            || token == "mix"
            || token == "final"
            || token == "audio";
    }

    static int scoreCompanionMidiName(const juce::File& audioFile, const juce::File& midiFile, StemRole role)
    {
        const auto audioName = normalizeCompanionName(audioFile.getFileNameWithoutExtension());
        const auto midiName = normalizeCompanionName(midiFile.getFileNameWithoutExtension());

        if (audioName == midiName)
            return 240;

        auto score = 0;
        if (midiName.contains(audioName) || audioName.contains(midiName))
            score += 150;

        juce::StringArray tokens;
        tokens.addTokens(audioName, " ", {});
        tokens.removeEmptyStrings();
        for (const auto& token : tokens)
            if (!isWeakCompanionToken(token) && midiName.contains(token))
                score += 16;

        const auto midiRole = detectStemRoleFromFileName(midiFile);
        if (midiRole == role && role != StemRole::FullMix)
            score += 24;
        else if (midiRole == StemRole::FullMix && role == StemRole::FullMix)
            score += 8;

        return score;
    }

    std::vector<juce::File> findRecentAudioFiles() const
    {
        std::vector<juce::File> files;
        juce::StringArray seen;

        const std::array<juce::File, 5> roots {
            juce::File::getSpecialLocation(juce::File::userDesktopDirectory),
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads"),
            juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("OneDrive").getChildFile("Documents")
        };

        for (const auto& root : roots)
            collectAudioFilesShallow(root, files, seen);

        std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
        {
            return a.getLastModificationTime() > b.getLastModificationTime();
        });

        if (files.size() > 32)
            files.resize(32);

        return files;
    }

    std::vector<juce::File> findBatchAudioFilesInFolder(const juce::File& folder) const
    {
        std::vector<juce::File> files;
        juce::StringArray seen;
        collectAudioFilesShallow(folder, files, seen);
        files.erase(std::remove_if(files.begin(), files.end(), [](const juce::File& file)
        {
            return isRenderedMasterFile(file);
        }), files.end());

        std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareIgnoreCase(b.getFileName()) < 0;
        });

        if (files.size() > static_cast<size_t>(maxBatchFiles))
            files.resize(static_cast<size_t>(maxBatchFiles));

        return files;
    }

    std::vector<juce::File> normaliseBatchFiles(std::vector<juce::File> files) const
    {
        std::vector<juce::File> result;
        juce::StringArray seen;
        for (const auto& file : files)
        {
            if (!isSupportedAudioFile(file) || isRenderedMasterFile(file))
                continue;

            const auto path = file.getFullPathName();
            if (seen.contains(path))
                continue;

            seen.add(path);
            result.push_back(file);
            if (result.size() >= static_cast<size_t>(maxBatchFiles))
                break;
        }

        return result;
    }

    std::vector<juce::File> findRecentMidiFiles() const
    {
        std::vector<juce::File> files;
        juce::StringArray seen;

        const std::array<juce::File, 5> roots {
            juce::File::getSpecialLocation(juce::File::userDesktopDirectory),
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads"),
            juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("OneDrive").getChildFile("Documents")
        };

        for (const auto& root : roots)
            collectMidiFilesShallow(root, files, seen);

        std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
        {
            return a.getLastModificationTime() > b.getLastModificationTime();
        });

        if (files.size() > 24)
            files.resize(24);

        return files;
    }

    juce::File findCompanionMidiFile(const juce::File& audioFile, StemRole role) const
    {
        const auto parent = audioFile.getParentDirectory();
        if (!parent.isDirectory())
            return {};

        const auto exactMid = audioFile.withFileExtension(".mid");
        if (isSupportedMidiFile(exactMid))
            return exactMid;

        const auto exactMidi = audioFile.withFileExtension(".midi");
        if (isSupportedMidiFile(exactMidi))
            return exactMidi;

        juce::File bestFile;
        auto bestScore = 0;
        juce::DirectoryIterator iterator(parent, false, "*.mid;*.midi", juce::File::findFiles);
        while (iterator.next())
        {
            const auto midiFile = iterator.getFile();
            const auto score = scoreCompanionMidiName(audioFile, midiFile, role);
            if (score > bestScore)
            {
                bestScore = score;
                bestFile = midiFile;
            }
        }

        return bestScore >= 32 ? bestFile : juce::File {};
    }

    static void collectAudioFilesShallow(const juce::File& root, std::vector<juce::File>& files, juce::StringArray& seen)
    {
        if (!root.isDirectory())
            return;

        juce::DirectoryIterator iterator(root, false, "*.wav;*.aif;*.aiff", juce::File::findFiles);
        while (iterator.next())
        {
            const auto file = iterator.getFile();
            const auto path = file.getFullPathName();
            if (!seen.contains(path))
            {
                seen.add(path);
                files.push_back(file);
            }
        }
    }

    static void collectMidiFilesShallow(const juce::File& root, std::vector<juce::File>& files, juce::StringArray& seen)
    {
        if (!root.isDirectory())
            return;

        juce::DirectoryIterator iterator(root, false, "*.mid;*.midi", juce::File::findFiles);
        while (iterator.next())
        {
            const auto file = iterator.getFile();
            const auto path = file.getFullPathName();
            if (!seen.contains(path))
            {
                seen.add(path);
                files.push_back(file);
            }
        }
    }

    void showLoadMenu()
    {
        logMessage("LOAD menu clicked");
        auto clipboardText = juce::SystemClipboard::getTextFromClipboard().trim().unquoted();
        auto clipboardFile = juce::File(clipboardText);

        if (isSupportedAudioFile(clipboardFile))
        {
            logMessage("LOAD clipboard path: " + clipboardFile.getFullPathName());
            loadFile(clipboardFile);
            return;
        }

        if (isSupportedMidiFile(clipboardFile))
        {
            logMessage("LOAD clipboard MIDI path: " + clipboardFile.getFullPathName());
            loadMidiFile(clipboardFile);
            return;
        }

        auto files = findRecentAudioFiles();
        auto midiFiles = findRecentMidiFiles();
        juce::PopupMenu menu;
        int itemId = 1;

        menu.addItem(itemId++, "Copy WAV/AIFF/MIDI path in Explorer, then press LOAD", false, false);
        menu.addSeparator();

        if (files.empty())
        {
            menu.addItem(itemId++, "No WAV/AIFF files found in common folders", false, false);
        }
        else
        {
            for (const auto& file : files)
            {
                const auto mb = juce::String(file.getSize() / (1024.0 * 1024.0), 1) + " MB";
                menu.addItem(itemId++, file.getFileName() + "  (" + mb + ")");
            }
        }

        menu.addSeparator();
        const auto extractMidiId = itemId++;
        menu.addItem(extractMidiId, "Extract MIDI Map from loaded WAV (Basic Pitch)", loadedFile.existsAsFile());
        menu.addSeparator();
        menu.addItem(itemId++, "Suno MIDI maps", false, false);
        const auto midiHeaderId = itemId - 1;
        const auto midiStartId = itemId;

        if (midiFiles.empty())
        {
            menu.addItem(itemId++, "No MIDI files found in common folders", false, false);
        }
        else
        {
            for (const auto& file : midiFiles)
                menu.addItem(itemId++, file.getFileName());
        }

        const juce::Component::SafePointer<StandaloneMasteringComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(loadButton),
            [safeThis, files, midiFiles, extractMidiId, midiHeaderId, midiStartId](int result)
            {
                if (safeThis == nullptr)
                    return;

                if (result == 1 || result == midiHeaderId)
                    return;

                const auto index = result - 2;
                if (index >= 0 && index < static_cast<int>(files.size()))
                {
                    safeThis->logMessage("LOAD menu selected: " + files[static_cast<size_t>(index)].getFullPathName());
                    safeThis->loadFile(files[static_cast<size_t>(index)]);
                    return;
                }

                if (result == extractMidiId)
                {
                    safeThis->extractMidiMapFromLoadedAudio();
                    return;
                }

                const auto midiIndex = result - midiStartId;
                if (midiIndex >= 0 && midiIndex < static_cast<int>(midiFiles.size()))
                {
                    safeThis->logMessage("LOAD MIDI menu selected: " + midiFiles[static_cast<size_t>(midiIndex)].getFullPathName());
                    safeThis->loadMidiFile(midiFiles[static_cast<size_t>(midiIndex)]);
                }
            });
    }

    ExportResult exportNextToSource()
    {
        if (readerSource == nullptr || !loadedFile.existsAsFile())
        {
            ExportResult result;
            result.error = "No source loaded";
            return result;
        }

        auto file = loadedFile.getSiblingFile(loadedFile.getFileNameWithoutExtension() + " - SoraSleep Master.wav");
        int suffix = 2;
        while (file.existsAsFile())
            file = loadedFile.getSiblingFile(loadedFile.getFileNameWithoutExtension() + " - SoraSleep Master " + juce::String(suffix++) + ".wav");

        return exportFile(file);
    }

    void runAutoSongWorkflow()
    {
        if (readerSource == nullptr || !loadedFile.existsAsFile() || !analysisStats.valid)
        {
            fileInfo.setText("AUTO SONG: load a WAV first", juce::dontSendNotification);
            return;
        }

        stopAllTransports();
        fileInfo.setText("AUTO SONG: mastering + export...", juce::dontSendNotification);
        logMessage("auto song begin " + loadedFile.getFullPathName());
        applyAdaptiveMaster(1.0f);
        const auto result = exportNextToSource();
        if (result.success)
        {
            fileInfo.setText("AUTO SONG done: " + result.renderedFile.getFileName() + " | " + result.summary,
                             juce::dontSendNotification);
            logMessage("auto song complete " + result.renderedFile.getFullPathName() + " | " + result.summary);
        }
        else
        {
            fileInfo.setText("AUTO SONG failed: " + result.error, juce::dontSendNotification);
            logMessage("auto song failed " + result.error);
        }
        repaint();
    }

    void showAutoBatchMenu()
    {
        if (batchInProgress)
            return;

        juce::PopupMenu menu;
        int itemId = 1;
        std::vector<std::vector<juce::File>> choices;

        auto addBatchChoice = [&menu, &choices, &itemId](const juce::String& label, std::vector<juce::File> files)
        {
            if (files.empty())
                return;

            choices.push_back(std::move(files));
            menu.addItem(itemId++, label);
        };

        const auto clipboardPath = juce::SystemClipboard::getTextFromClipboard().trim().unquoted();
        const auto clipboardFile = juce::File(clipboardPath);
        if (clipboardFile.isDirectory())
        {
            auto files = findBatchAudioFilesInFolder(clipboardFile);
            addBatchChoice("Auto Batch clipboard folder (" + juce::String(files.size()) + "/" + juce::String(maxBatchFiles) + ")", std::move(files));
        }

        if (loadedFile.existsAsFile())
        {
            auto files = findBatchAudioFilesInFolder(loadedFile.getParentDirectory());
            addBatchChoice("Auto Batch current folder (" + juce::String(files.size()) + "/" + juce::String(maxBatchFiles) + ")", std::move(files));
        }

        auto recent = normaliseBatchFiles(findRecentAudioFiles());
        addBatchChoice("Auto Batch recent audio (" + juce::String(recent.size()) + "/" + juce::String(maxBatchFiles) + ")", std::move(recent));

        if (choices.empty())
            menu.addItem(itemId++, "No batchable WAV/AIFF files found", false, false);

        const juce::Component::SafePointer<StandaloneMasteringComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(autoBatchButton),
            [safeThis, choices](int result)
            {
                if (safeThis == nullptr || result <= 0)
                    return;

                const auto index = result - 1;
                if (index >= 0 && index < static_cast<int>(choices.size()))
                    safeThis->runBatchExport(choices[static_cast<size_t>(index)]);
            });
    }

    void showBatchReviewMenu()
    {
        juce::PopupMenu menu;
        constexpr int loadFixId = 1;
        constexpr int loadWarnId = 2;
        constexpr int openCsvId = 3;
        constexpr int openFirstReportId = 4;
        constexpr int loadBase = 1000;
        constexpr int reportBase = 2000;

        const auto hasResults = !lastBatchResults.empty();
        menu.addItem(loadFixId, "Load first FIX", hasResults && hasBatchStatus("FIX"));
        menu.addItem(loadWarnId, "Load first WARN", hasResults && hasBatchStatus("WARN"));
        menu.addItem(openCsvId, "Open last CSV", lastBatchCsv.existsAsFile());
        menu.addItem(openFirstReportId, "Open first FIX/WARN report", hasFirstActionableReport());
        menu.addSeparator();

        if (!hasResults)
        {
            menu.addItem(10, "No batch review yet. Run AUTO BATCH first.", false, false);
        }
        else
        {
            const auto maxItems = juce::jmin(20, static_cast<int>(lastBatchResults.size()));
            for (int i = 0; i < maxItems; ++i)
            {
                const auto& item = lastBatchResults[static_cast<size_t>(i)];
                const auto label = juce::String(item.index) + ". [" + item.releaseStatus + "] "
                                 + item.sourceFile.getFileName()
                                 + (item.cohesionSummary.isNotEmpty() ? " | " + item.cohesionSummary : "");
                menu.addItem(loadBase + i, "Load " + label, item.sourceFile.existsAsFile());
                menu.addItem(reportBase + i, "Open report " + label, item.exportResult.reportFile.existsAsFile());
            }
        }

        const juce::Component::SafePointer<StandaloneMasteringComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(batchReviewButton),
            [safeThis, loadBase, reportBase](int result)
            {
                if (safeThis == nullptr || result <= 0)
                    return;

                if (result == loadFixId)
                {
                    safeThis->loadFirstBatchStatus("FIX");
                    return;
                }
                if (result == loadWarnId)
                {
                    safeThis->loadFirstBatchStatus("WARN");
                    return;
                }
                if (result == openCsvId)
                {
                    safeThis->openLastBatchCsv();
                    return;
                }
                if (result == openFirstReportId)
                {
                    safeThis->openFirstActionableReport();
                    return;
                }

                if (result >= loadBase && result < reportBase)
                {
                    safeThis->loadBatchReviewItem(result - loadBase);
                    return;
                }
                if (result >= reportBase)
                    safeThis->openBatchReviewReport(result - reportBase);
            });
    }

    bool hasBatchStatus(const juce::String& status) const
    {
        for (const auto& item : lastBatchResults)
            if (item.releaseStatus == status && item.sourceFile.existsAsFile())
                return true;
        return false;
    }

    bool hasFirstActionableReport() const
    {
        for (const auto& item : lastBatchResults)
            if ((item.releaseStatus == "FIX" || item.releaseStatus == "WARN") && item.exportResult.reportFile.existsAsFile())
                return true;
        return false;
    }

    void loadFirstBatchStatus(const juce::String& status)
    {
        for (int i = 0; i < static_cast<int>(lastBatchResults.size()); ++i)
        {
            const auto& item = lastBatchResults[static_cast<size_t>(i)];
            if (item.releaseStatus == status && item.sourceFile.existsAsFile())
            {
                loadBatchReviewItem(i);
                return;
            }
        }
        fileInfo.setText("Batch review: no " + status + " item", juce::dontSendNotification);
    }

    void loadBatchReviewItem(int index)
    {
        if (index < 0 || index >= static_cast<int>(lastBatchResults.size()))
            return;

        const auto& item = lastBatchResults[static_cast<size_t>(index)];
        if (!item.sourceFile.existsAsFile())
        {
            fileInfo.setText("Batch review: source missing", juce::dontSendNotification);
            return;
        }

        loadFile(item.sourceFile);
        fileInfo.setText("Batch review loaded [" + item.releaseStatus + "]: " + item.sourceFile.getFileName()
                             + (item.exportResult.summary.isNotEmpty() ? " | " + item.exportResult.summary : ""),
                         juce::dontSendNotification);
    }

    void openLastBatchCsv()
    {
        if (lastBatchCsv.existsAsFile())
            lastBatchCsv.startAsProcess();
        else
            fileInfo.setText("Batch review: no CSV yet", juce::dontSendNotification);
    }

    void openFirstActionableReport()
    {
        for (const auto& item : lastBatchResults)
        {
            if ((item.releaseStatus == "FIX" || item.releaseStatus == "WARN") && item.exportResult.reportFile.existsAsFile())
            {
                item.exportResult.reportFile.startAsProcess();
                return;
            }
        }
        fileInfo.setText("Batch review: no FIX/WARN report", juce::dontSendNotification);
    }

    void openBatchReviewReport(int index)
    {
        if (index < 0 || index >= static_cast<int>(lastBatchResults.size()))
            return;

        const auto& report = lastBatchResults[static_cast<size_t>(index)].exportResult.reportFile;
        if (report.existsAsFile())
            report.startAsProcess();
        else
            fileInfo.setText("Batch review: report missing", juce::dontSendNotification);
    }

    void showBatchMenu()
    {
        if (batchInProgress)
            return;

        juce::PopupMenu menu;
        int itemId = 1;
        std::vector<std::vector<juce::File>> choices;

        auto addBatchChoice = [&menu, &choices, &itemId](const juce::String& label, std::vector<juce::File> files)
        {
            if (files.empty())
                return;

            choices.push_back(std::move(files));
            menu.addItem(itemId++, label);
        };

        const auto clipboardPath = juce::SystemClipboard::getTextFromClipboard().trim().unquoted();
        const auto clipboardFile = juce::File(clipboardPath);
        if (clipboardFile.isDirectory())
        {
            auto files = findBatchAudioFilesInFolder(clipboardFile);
            addBatchChoice("Batch clipboard folder (" + juce::String(files.size()) + "/" + juce::String(maxBatchFiles) + ")", std::move(files));
        }

        if (loadedFile.existsAsFile())
        {
            auto files = findBatchAudioFilesInFolder(loadedFile.getParentDirectory());
            addBatchChoice("Batch current folder (" + juce::String(files.size()) + "/" + juce::String(maxBatchFiles) + ")", std::move(files));
        }

        auto recent = normaliseBatchFiles(findRecentAudioFiles());
        addBatchChoice("Batch recent audio (" + juce::String(recent.size()) + "/" + juce::String(maxBatchFiles) + ")", std::move(recent));

        if (choices.empty())
        {
            menu.addItem(itemId++, "No batchable WAV/AIFF files found", false, false);
        }

        const juce::Component::SafePointer<StandaloneMasteringComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(batchButton),
            [safeThis, choices](int result)
            {
                if (safeThis == nullptr || result <= 0)
                    return;

                const auto index = result - 1;
                if (index >= 0 && index < static_cast<int>(choices.size()))
                    safeThis->runBatchExport(choices[static_cast<size_t>(index)]);
            });
    }

    void runBatchExport(std::vector<juce::File> files)
    {
        files = normaliseBatchFiles(std::move(files));
        if (files.empty())
        {
            fileInfo.setText("Batch: no valid WAV/AIFF files", juce::dontSendNotification);
            return;
        }

        const auto cohesionTarget = computeBatchCohesionTarget(files);
        batchInProgress = true;
        stopAllTransports();
        auto exported = 0;
        auto okCount = 0;
        auto warnCount = 0;
        auto fixCount = 0;
        auto skipCount = 0;
        auto failCount = 0;
        std::vector<BatchItemResult> batchResults;
        batchResults.reserve(files.size());
        logMessage("batch begin count=" + juce::String(files.size())
                   + (cohesionTarget.valid ? " | " + cohesionTarget.summary : ""));

        for (size_t i = 0; i < files.size(); ++i)
        {
            const auto& file = files[i];
            BatchItemResult item;
            item.index = static_cast<int>(i + 1);
            item.sourceFile = file;
            const auto progress = juce::String(static_cast<int>(i + 1)) + "/" + juce::String(static_cast<int>(files.size()));
            fileInfo.setText("AUTO BATCH " + progress + " scan: " + file.getFileName()
                                 + " | OK " + juce::String(okCount)
                                 + " WARN " + juce::String(warnCount)
                                 + " FIX " + juce::String(fixCount),
                             juce::dontSendNotification);
            refreshBatchProgressUi();
            logMessage("batch item " + juce::String(static_cast<int>(i + 1)) + "/" + juce::String(static_cast<int>(files.size()))
                       + " " + file.getFullPathName());

            loadFile(file);
            if (loadedFile.getFullPathName() != file.getFullPathName() || !analysisStats.valid)
            {
                item.status = "skipped";
                item.error = "analysis failed";
                item.releaseStatus = "SKIP";
                ++skipCount;
                batchResults.push_back(item);
                logMessage("batch skip analysis failed: " + file.getFullPathName());
                continue;
            }

            fileInfo.setText("AUTO BATCH " + progress + " master: " + file.getFileName(), juce::dontSendNotification);
            refreshBatchProgressUi();
            applyAdaptiveMaster();
            item.stemRole = stemRoleLabel(loadedStemRole);
            item.presetName = processor.getCurrentPresetName();
            item.chainNote = chainNote;
            item.midiSummary = midiAnalysis.valid ? midiAnalysis.summary : "none";
            item.matchSummary = referenceMatch.valid ? referenceMatch.summary + " | " + referenceMatch.suggestion : "none";
            fileInfo.setText("AUTO BATCH " + progress + " export: " + file.getFileName(), juce::dontSendNotification);
            refreshBatchProgressUi();
            item.exportResult = exportNextToSource();
            if (item.exportResult.success)
            {
                item.status = "exported";
                ++exported;
                item.releaseStatus = makeReleaseStatusCode(item.exportResult.renderedAnalysis,
                                                           item.exportResult.renderStats.clippedSamples);
                if (item.releaseStatus == "OK")
                    ++okCount;
                else if (item.releaseStatus == "WARN")
                    ++warnCount;
                else if (item.releaseStatus == "FIX")
                    ++fixCount;
                if (cohesionTarget.valid)
                {
                    item.cohesionScore = calculateCohesionScore(item.exportResult.renderedAnalysis, cohesionTarget);
                    item.cohesionSummary = juce::String(item.cohesionScore, 0) + "% vs project target";
                }
                fileInfo.setText("AUTO BATCH " + progress + " QA " + item.releaseStatus
                                     + " | OK " + juce::String(okCount)
                                     + " WARN " + juce::String(warnCount)
                                     + " FIX " + juce::String(fixCount),
                                 juce::dontSendNotification);
                refreshBatchProgressUi();
            }
            else
            {
                item.status = "failed";
                item.error = item.exportResult.error;
                item.releaseStatus = "FAIL";
                ++failCount;
            }
            batchResults.push_back(item);
        }

        const auto csvFile = writeBatchSummaryCsv(batchResults);
        lastBatchResults = batchResults;
        lastBatchCsv = csvFile;
        batchInProgress = false;
        fileInfo.setText("Batch complete: " + juce::String(exported) + "/" + juce::String(static_cast<int>(files.size())) + " exported"
                             + " | OK " + juce::String(okCount)
                             + " WARN " + juce::String(warnCount)
                             + " FIX " + juce::String(fixCount)
                             + (skipCount > 0 ? " SKIP " + juce::String(skipCount) : "")
                             + (failCount > 0 ? " FAIL " + juce::String(failCount) : "")
                             + (cohesionTarget.valid ? " | " + cohesionTarget.summary : "")
                             + (csvFile.existsAsFile() ? " | CSV: " + csvFile.getFileName() : ""),
                         juce::dontSendNotification);
        logMessage("batch complete exported=" + juce::String(exported) + "/" + juce::String(static_cast<int>(files.size()))
                   + " ok=" + juce::String(okCount)
                   + " warn=" + juce::String(warnCount)
                   + " fix=" + juce::String(fixCount)
                   + " skip=" + juce::String(skipCount)
                   + " fail=" + juce::String(failCount)
                   + (csvFile.existsAsFile() ? " csv=" + csvFile.getFullPathName() : ""));
        repaint();
    }

    void refreshBatchProgressUi()
    {
        fileInfo.repaint();
        repaint();
    }

    juce::File writeBatchSummaryCsv(const std::vector<BatchItemResult>& results) const
    {
        if (results.empty())
            return {};

        auto folder = results.front().sourceFile.getParentDirectory();
        if (!folder.isDirectory())
            folder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);

        const auto stamp = juce::String(juce::Time::getCurrentTime().toMilliseconds());
        const auto csvFile = folder.getChildFile("SoraSleep Batch Summary " + stamp + ".csv");

        juce::StringArray lines;
        lines.add("Index,Status,Release Status,Source,Render,Report,Stem,Preset,Chain Note,MIDI,Match,Cohesion,Export QA,Error,LUFS,True Peak dBTP,Peak dB,Crest dB,Stereo %,Phase,Clipped Samples");

        for (const auto& item : results)
        {
            const auto& analysis = item.exportResult.renderedAnalysis;
            juce::StringArray columns;
            columns.add(juce::String(item.index));
            columns.add(item.status);
            columns.add(item.releaseStatus);
            columns.add(item.sourceFile.getFullPathName());
            columns.add(item.exportResult.renderedFile.existsAsFile() ? item.exportResult.renderedFile.getFullPathName() : "");
            columns.add(item.exportResult.reportFile.existsAsFile() ? item.exportResult.reportFile.getFullPathName() : "");
            columns.add(item.stemRole);
            columns.add(item.presetName);
            columns.add(item.chainNote);
            columns.add(item.midiSummary);
            columns.add(item.matchSummary);
            columns.add(item.cohesionSummary);
            columns.add(item.exportResult.summary);
            columns.add(item.error.isNotEmpty() ? item.error : item.exportResult.error);
            columns.add(analysis.valid ? juce::String(analysis.estimatedLufs, 1) : "");
            columns.add(analysis.valid ? juce::String(analysis.truePeakDb, 1) : "");
            columns.add(analysis.valid ? juce::String(analysis.peakDb, 1) : "");
            columns.add(analysis.valid ? juce::String(analysis.crestDb, 1) : "");
            columns.add(analysis.valid ? juce::String(analysis.stereoWidth * 100.0f, 0) : "");
            columns.add(analysis.valid ? juce::String(analysis.correlation, 2) : "");
            columns.add(juce::String(item.exportResult.renderStats.clippedSamples));

            juce::StringArray escapedColumns;
            for (const auto& column : columns)
                escapedColumns.add(escapeCsvCell(column));
            lines.add(escapedColumns.joinIntoString(","));
        }

        csvFile.replaceWithText(lines.joinIntoString("\n"));
        return csvFile;
    }

    BatchCohesionTarget computeBatchCohesionTarget(const std::vector<juce::File>& files)
    {
        BatchCohesionTarget target;
        if (files.size() < 2)
            return target;

        auto count = 0.0f;
        for (const auto& file : files)
        {
            const auto stats = analyzeFileQuick(file);
            if (!stats.valid)
                continue;

            target.lufs += count == 0.0f ? (stats.estimatedLufs - target.lufs) : stats.estimatedLufs;
            target.crest += count == 0.0f ? (stats.crestDb - target.crest) : stats.crestDb;
            target.stereoWidth += count == 0.0f ? (stats.stereoWidth - target.stereoWidth) : stats.stereoWidth;
            if (stats.tonalBalanceValid)
            {
                target.low += count == 0.0f ? (stats.lowBalance - target.low) : stats.lowBalance;
                target.mud += count == 0.0f ? (stats.mudBalance - target.mud) : stats.mudBalance;
                target.mid += count == 0.0f ? (stats.midBalance - target.mid) : stats.midBalance;
                target.high += count == 0.0f ? (stats.highBalance - target.high) : stats.highBalance;
            }
            count += 1.0f;
        }

        if (count < 2.0f)
            return {};

        target.lufs /= count;
        target.crest /= count;
        target.stereoWidth /= count;
        target.low /= count;
        target.mud /= count;
        target.mid /= count;
        target.high /= count;
        target.valid = true;
        target.summary = "Cohesion target " + juce::String(target.lufs, 1) + " LUFS, crest "
                       + juce::String(target.crest, 1) + " dB";
        return target;
    }

    static juce::String escapeCsvCell(juce::String value)
    {
        const auto needsQuotes = value.containsChar(',')
                              || value.containsChar('"')
                              || value.containsChar('\n')
                              || value.containsChar('\r');
        value = value.replace("\"", "\"\"");
        return needsQuotes ? juce::String("\"") + value + "\"" : value;
    }

    void openDonateLink()
    {
        const juce::String url(paypalDonateUrl);
        if (url.trim().isNotEmpty())
        {
            juce::URL(url).launchInDefaultBrowser();
            return;
        }

        fileInfo.setText("Send your PayPal donate link to connect this button", juce::dontSendNotification);
    }

    void loadFile(const juce::File& file)
    {
        logMessage("loadFile begin: " + file.getFullPathName());
        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr)
        {
            logMessage("loadFile reader failed");
            {
                const juce::ScopedLock lock(bufferLock);
                transportSource.stop();
                transportSource.setSource(nullptr);
                readerSource = nullptr;
                loadedFile = {};
                analysisStats = {};
                midiAnalysis = {};
                sectionMastering = {};
                referenceMatch = {};
                stemProfileSummary.clear();
                exportQualitySummary.clear();
            }
            fileInfo.setText("Could not read file", juce::dontSendNotification);
            return;
        }

        logMessage("reader ok channels=" + juce::String(static_cast<int>(reader->numChannels))
                   + " samples=" + juce::String(static_cast<int64_t>(reader->lengthInSamples))
                   + " rate=" + juce::String(reader->sampleRate));

        {
            const juce::ScopedLock lock(bufferLock);
            transportSource.stop();
            transportSource.setSource(nullptr);
            referenceTransportSource.stop();

            sourceSampleRate = reader->sampleRate;
            sourceLengthSamples = static_cast<int64_t>(reader->lengthInSamples);
            sourceNumChannels = static_cast<int>(reader->numChannels);
            loadedFile = file;
            loadedStemRole = detectStemRoleFromFileName(file);
            stemRoleBox.setSelectedItemIndex(stemRoleToIndex(loadedStemRole), juce::dontSendNotification);
            isPlaying = false;
            listeningReference = false;
            liveWaveHistory.clear();
            sectionMastering = {};
            referenceMatch = {};
            stemProfileSummary.clear();
            exportQualitySummary.clear();
            levelMatchGain = 1.0f;
            currentSeekRatio = 0.0;
            referenceButton.setToggleState(false, juce::dontSendNotification);

            readerSource = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);
            logMessage("transport setSource begin");
            transportSource.setSource(readerSource.get(), 32768, &readAheadThread, sourceSampleRate);
            transportSource.setPosition(0.0);
            resetStandaloneFilterState();
            logMessage("transport setSource complete");
        }

        processor.prepareToPlay(deviceSampleRate, 512);
        buildWaveformCache(file);

        const auto companionMidi = findCompanionMidiFile(file, loadedStemRole);
        const auto midiLinked = companionMidi.existsAsFile() && setMidiAnalysisFromFile(companionMidi, true);
        if (!midiLinked)
        {
            clearMidiAnalysis("no companion MIDI for " + file.getFileName());
        }

        fileInfo.setText(file.getFileName() + " | " + stemRoleLabel(loadedStemRole)
                             + (midiLinked ? " | MIDI: " + midiAnalysis.file.getFileName() : ""),
                         juce::dontSendNotification);
        playButton.setButtonText("PLAY");
        logMessage("loadFile complete");
        repaint();
    }

    void setStemRoleFromUi()
    {
        loadedStemRole = stemRoleFromIndex(stemRoleBox.getSelectedItemIndex());
        sectionMastering = {};
        stemProfileSummary.clear();
        exportQualitySummary.clear();
        fileInfo.setText(loadedFile.existsAsFile()
                             ? loadedFile.getFileName() + " | " + stemRoleLabel(loadedStemRole)
                             : "Stem role: " + stemRoleLabel(loadedStemRole),
                         juce::dontSendNotification);
        logMessage("stem role override: " + stemRoleLabel(loadedStemRole));
        repaint();
    }

    void loadMidiFile(const juce::File& file)
    {
        if (!setMidiAnalysisFromFile(file, false))
            return;

        fileInfo.setText("MIDI map: " + midiAnalysis.file.getFileName(), juce::dontSendNotification);
        repaint();
    }

    void extractMidiMapFromLoadedAudio()
    {
        if (!loadedFile.existsAsFile())
        {
            fileInfo.setText("Load a WAV before extracting MIDI map", juce::dontSendNotification);
            return;
        }

        const auto outputDir = loadedFile.getParentDirectory().getChildFile("SoraSleep MIDI Maps");
        outputDir.createDirectory();
        const auto command = "python -m basic_pitch \"" + outputDir.getFullPathName() + "\" \"" + loadedFile.getFullPathName() + "\"";
        fileInfo.setText("Extracting MIDI map with Basic Pitch...", juce::dontSendNotification);
        logMessage("basic-pitch begin: " + command);

        juce::ChildProcess process;
        if (!process.start(command))
        {
            fileInfo.setText("Basic Pitch not found. Install: python -m pip install basic-pitch", juce::dontSendNotification);
            logMessage("basic-pitch start failed");
            return;
        }

        if (!process.waitForProcessToFinish(180000))
        {
            process.kill();
            fileInfo.setText("Basic Pitch timed out. Try a shorter WAV or external extraction.", juce::dontSendNotification);
            logMessage("basic-pitch timeout");
            return;
        }

        const auto exitCode = process.getExitCode();
        const auto output = process.readAllProcessOutput();
        if (exitCode != 0)
        {
            fileInfo.setText("Basic Pitch failed. Install/check: python -m pip install basic-pitch", juce::dontSendNotification);
            logMessage("basic-pitch failed exit=" + juce::String(exitCode) + " output=" + output);
            return;
        }

        auto midiFile = findNewestMidiInFolder(outputDir);
        if (!midiFile.existsAsFile())
            midiFile = findCompanionMidiFile(loadedFile, loadedStemRole);

        if (midiFile.existsAsFile() && setMidiAnalysisFromFile(midiFile, false))
        {
            fileInfo.setText("Extracted MIDI map: " + midiFile.getFileName(), juce::dontSendNotification);
            logMessage("basic-pitch complete midi=" + midiFile.getFullPathName());
        }
        else
        {
            fileInfo.setText("Basic Pitch finished, but no MIDI map was found", juce::dontSendNotification);
            logMessage("basic-pitch no midi output");
        }
        repaint();
    }

    static juce::File findNewestMidiInFolder(const juce::File& folder)
    {
        juce::File newest;
        juce::DirectoryIterator iterator(folder, false, "*.mid;*.midi", juce::File::findFiles);
        while (iterator.next())
        {
            const auto file = iterator.getFile();
            if (!newest.existsAsFile() || file.getLastModificationTime() > newest.getLastModificationTime())
                newest = file;
        }
        return newest;
    }

    bool setMidiAnalysisFromFile(const juce::File& file, bool autoLinked)
    {
        logMessage(juce::String(autoLinked ? "autoLinkMidi begin: " : "loadMidiFile begin: ") + file.getFullPathName());
        auto analysis = analyzeMidiFile(file);
        if (!analysis.valid)
        {
            if (!autoLinked)
                fileInfo.setText("Could not analyze MIDI", juce::dontSendNotification);
            logMessage(juce::String(autoLinked ? "autoLinkMidi failed: " : "loadMidiFile failed: ") + file.getFullPathName());
            return false;
        }

        sectionMastering = {};
        midiAnalysis = std::move(analysis);
        logMessage(juce::String(autoLinked ? "autoLinkMidi complete " : "loadMidiFile complete ")
                   + midiAnalysis.file.getFileName() + " | " + midiAnalysis.summary + " | " + midiAnalysis.suggestion);
        return true;
    }

    void clearMidiAnalysis(const juce::String& reason)
    {
        if (midiAnalysis.valid)
            logMessage("clearMidiAnalysis: " + reason);

        midiAnalysis = {};
    }

    void togglePlayback()
    {
        const juce::ScopedLock lock(bufferLock);
        if (readerSource == nullptr && referenceReaderSource == nullptr)
            return;

        isPlaying = !isPlaying;
        if (isPlaying)
            startActiveTransport();
        else
            stopAllTransports();

        playButton.setButtonText(isPlaying ? "PAUSE" : "PLAY");
    }

    void seekToWaveformPosition(int mouseX)
    {
        const juce::ScopedLock lock(bufferLock);
        if (sourceLengthSamples <= 0 || sourceSampleRate <= 0.0 || seekWaveformArea.isEmpty())
            return;

        const auto ratio = juce::jlimit(0.0, 1.0,
                                       static_cast<double>(mouseX - seekWaveformArea.getX())
                                           / static_cast<double>(juce::jmax(1, seekWaveformArea.getWidth())));
        const auto seconds = ratio * static_cast<double>(sourceLengthSamples) / sourceSampleRate;
        transportSource.setPosition(seconds);

        if (referenceReaderSource != nullptr)
            referenceTransportSource.setPosition(seconds);

        currentSeekRatio = ratio;
        fileInfo.setText("Seek: " + formatSeconds(seconds) + " / "
                         + formatSeconds(static_cast<double>(sourceLengthSamples) / sourceSampleRate),
                         juce::dontSendNotification);

        if (isPlaying)
            startActiveTransport();

        repaint();
    }

    ExportResult exportFile(const juce::File& file)
    {
        ExportResult result;
        result.renderedFile = file;

        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(loadedFile));
        if (reader == nullptr)
        {
            fileInfo.setText("Export failed: reload source", juce::dontSendNotification);
            result.error = "Could not reload source";
            return result;
        }

        SoraSleepMasterAudioProcessor exportProcessor;
        juce::MemoryBlock state;
        processor.getStateInformation(state);
        exportProcessor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        exportProcessor.prepareToPlay(reader->sampleRate, 1024);

        juce::WavAudioFormat wavFormat;
        std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());
        if (stream == nullptr)
        {
            fileInfo.setText("Export failed", juce::dontSendNotification);
            result.error = "Could not create output stream";
            return result;
        }

        constexpr int exportBlockSize = 1024;
        constexpr int outputChannels = 2;
        std::unique_ptr<juce::AudioFormatWriter> writer(
            wavFormat.createWriterFor(stream.get(), reader->sampleRate, outputChannels, getSelectedExportBitDepth(), {}, 0));

        if (writer == nullptr)
        {
            fileInfo.setText("Export failed", juce::dontSendNotification);
            result.error = "Could not create WAV writer";
            return result;
        }

        stream.release();
        juce::AudioBuffer<float> chunk(outputChannels, exportBlockSize);
        juce::AudioBuffer<float> rawChunk(outputChannels, exportBlockSize);
        juce::Random ditherRandom;
        RenderQualityStats renderStats;
        const auto exportBitDepth = getSelectedExportBitDepth();
        int64_t position = 0;
        levelMatchGain = 1.0f;
        resetStandaloneFilterState();
        while (position < static_cast<int64_t>(reader->lengthInSamples))
        {
            const auto count = static_cast<int>(juce::jmin<int64_t>(exportBlockSize, static_cast<int64_t>(reader->lengthInSamples) - position));
            chunk.clear();
            rawChunk.clear();
            reader->read(&chunk, 0, count, position, true, true);
            rawChunk.copyFrom(0, 0, chunk, 0, 0, count);
            rawChunk.copyFrom(1, 0, chunk, 1, 0, count);

            juce::MidiBuffer midi;
            exportProcessor.processBlock(chunk, midi);
            applyStandaloneMasteringControls(chunk, static_cast<double>(position + count), reader->sampleRate);
            applyLevelMatchIfNeeded(chunk, rawChunk);
            applySafetyCeiling(chunk, count, getSelectedExportTargetCeilingDb());
            applyExportDitherIfNeeded(chunk, count, exportBitDepth, ditherRandom);
            renderStats.addBuffer(chunk, count);
            writer->writeFromAudioSampleBuffer(chunk, 0, count);

            position += count;
        }
        writer.reset();
        resetStandaloneFilterState();
        levelMatchGain = 1.0f;

        const auto renderedAnalysis = analyzeFileQuick(file);
        result.success = file.existsAsFile();
        result.renderStats = renderStats;
        result.renderedAnalysis = renderedAnalysis;
        exportQualitySummary = renderedAnalysis.valid
            ? makeMasterQualitySummary(renderedAnalysis, renderStats.clippedSamples)
            : renderStats.makeSummary() + " | " + renderStats.makeWarning();
        const auto reportFile = writeExportReport(file, renderStats, renderedAnalysis, exportBitDepth);
        result.reportFile = reportFile;
        result.summary = exportQualitySummary;
        if (!result.success)
            result.error = "Rendered file missing after export";
        fileInfo.setText("Exported: " + file.getFileName() + " | "
                             + makeExportResolutionSummary(exportBitDepth, reader->sampleRate) + " | "
                             + exportQualitySummary,
                         juce::dontSendNotification);
        logMessage("export complete " + file.getFullPathName() + " | " + exportQualitySummary
                   + (reportFile.existsAsFile() ? " | report=" + reportFile.getFullPathName() : ""));
        repaint();
        return result;
    }

    juce::File writeExportReport(const juce::File& renderedFile,
                                 const RenderQualityStats& renderStats,
                                 const AnalysisStats& renderedAnalysis,
                                 int bitDepth) const
    {
        const auto reportFile = renderedFile.getSiblingFile(renderedFile.getFileNameWithoutExtension() + " Report.txt");
        juce::StringArray lines;
        lines.add("SoraSleep Master Export Report");
        lines.add("Generated: " + juce::Time::getCurrentTime().toString(true, true, true, true));
        lines.add("");
        lines.add("Source");
        lines.add("  Audio: " + (loadedFile.existsAsFile() ? loadedFile.getFullPathName() : juce::String("none")));
        lines.add("  Render: " + renderedFile.getFullPathName());
        lines.add("  Stem role: " + stemRoleLabel(loadedStemRole));
        lines.add("  Preset: " + getCurrentPresetDisplayName());
        if (chainNote.isNotEmpty())
            lines.add("  Chain note: " + chainNote);
        lines.add("  Bit depth: " + juce::String(bitDepth) + "-bit WAV");
        lines.add("  Sample rate: " + juce::String(sourceSampleRate, 0) + " Hz");
        lines.add("  Export target: " + getSelectedExportTargetName());
        lines.add("  Resolution profile: " + makeExportResolutionSummary(bitDepth, sourceSampleRate));
        lines.add("  Platform profile: " + makePlatformDeliverySummary(bitDepth, sourceSampleRate, renderedAnalysis, renderStats.clippedSamples));
        lines.add("  Duration: " + formatSeconds(sourceSampleRate > 0.0 ? static_cast<double>(sourceLengthSamples) / sourceSampleRate : 0.0));
        lines.add("");
        lines.add("Export QA");
        lines.add("  Peak: " + (renderedAnalysis.valid ? formatDb(renderedAnalysis.peakDb) : juce::String(renderStats.getPeakDb(), 1) + " dB"));
        if (renderedAnalysis.valid)
        {
            lines.add("  True Peak: " + juce::String(renderedAnalysis.truePeakDb, 1) + " dBTP");
            lines.add("  Integrated LUFS estimate: " + formatLufs(renderedAnalysis.estimatedLufs));
            lines.add("  Short-term LUFS estimate: " + formatLufs(renderedAnalysis.shortTermLufs));
            lines.add("  Momentary LUFS estimate: " + formatLufs(renderedAnalysis.momentaryLufs));
            lines.add("  Loudness range: " + juce::String(renderedAnalysis.loudnessRangeDb, 1) + " LU");
            lines.add("  RMS: " + formatDb(renderedAnalysis.rmsDb));
            lines.add("  Crest: " + juce::String(renderedAnalysis.crestDb, 1) + " dB");
            lines.add("  Stereo width: " + juce::String(renderedAnalysis.stereoWidth * 100.0f, 0) + "%");
            lines.add("  Phase correlation: " + juce::String(renderedAnalysis.correlation, 2));
        }
        else
        {
            lines.add("  RMS: " + juce::String(renderStats.getRmsDb(), 1) + " dB");
        }
        lines.add("  Clipped samples: " + juce::String(renderStats.clippedSamples));
        lines.add("  Verdict: " + (renderedAnalysis.valid ? makeMasterQualityVerdict(renderedAnalysis, renderStats.clippedSamples)
                                                            : renderStats.makeWarning()));
        if (renderedAnalysis.valid)
        {
            lines.add("  Release readiness: " + makeReleaseReadinessLabel(renderedAnalysis, renderStats.clippedSamples));
            lines.add("  Release checks:");
            for (const auto& check : makeReleaseChecks(renderedAnalysis, renderStats.clippedSamples))
            {
                const auto status = check.status == ReleaseCheck::Status::Pass ? "OK"
                                  : check.status == ReleaseCheck::Status::Warn ? "WARN"
                                                                               : "FIX";
                lines.add("    - " + juce::String(status) + " " + check.label + ": " + check.value + " | " + check.fix);
            }
            lines.add("  Checks:");
            for (const auto& check : makeMasterQualityChecks(renderedAnalysis, renderStats.clippedSamples))
                lines.add("    - " + check);
        }

        if (analysisStats.valid)
        {
            lines.add("");
            lines.add("Source Analysis");
            lines.add("  Peak: " + formatDb(analysisStats.peakDb));
            lines.add("  True Peak: " + juce::String(analysisStats.truePeakDb, 1) + " dBTP");
            lines.add("  RMS: " + formatDb(analysisStats.rmsDb));
            lines.add("  Integrated LUFS estimate: " + formatLufs(analysisStats.estimatedLufs));
            lines.add("  Short-term LUFS estimate: " + formatLufs(analysisStats.shortTermLufs));
            lines.add("  Loudness range: " + juce::String(analysisStats.loudnessRangeDb, 1) + " LU");
            lines.add("  Crest: " + juce::String(analysisStats.crestDb, 1) + " dB");
            lines.add("  Stereo width: " + juce::String(analysisStats.stereoWidth * 100.0f, 0) + "%");
            lines.add("  Phase correlation: " + juce::String(analysisStats.correlation, 2));
            lines.add("  Summary: " + analysisStats.summary);
            lines.add("  Suggestions: " + analysisStats.suggestion);
        }

        if (referenceMatch.valid)
        {
            lines.add("");
            lines.add("Reference / Genre Match");
            lines.add("  Mode: " + juce::String(referenceMatch.usedReference ? "Reference + genre target" : "Genre target"));
            lines.add("  Match: " + juce::String(referenceMatch.matchPercent, 0) + "%");
            lines.add("  Target loudness: " + formatLufs(referenceMatch.targetLufs));
            lines.add("  Target tonal balance: low " + juce::String(referenceMatch.target.low, 2)
                      + ", mud " + juce::String(referenceMatch.target.mud, 2)
                      + ", mid " + juce::String(referenceMatch.target.mid, 2)
                      + ", high " + juce::String(referenceMatch.target.high, 2));
            lines.add("  Needed movement: low " + juce::String(referenceMatch.delta.low, 2)
                      + ", mud " + juce::String(referenceMatch.delta.mud, 2)
                      + ", mid " + juce::String(referenceMatch.delta.mid, 2)
                      + ", high " + juce::String(referenceMatch.delta.high, 2));
            lines.add("  Suggestions: " + referenceMatch.suggestion);
        }

        if (midiAnalysis.valid)
        {
            lines.add("");
            lines.add("MIDI Map");
            lines.add("  MIDI: " + midiAnalysis.file.getFullPathName());
            lines.add("  Summary: " + midiAnalysis.summary);
            lines.add("  Notes: " + juce::String(midiAnalysis.noteEvents));
            lines.add("  Density: " + juce::String(midiAnalysis.noteDensity, 2) + " notes/sec");
            lines.add("  Average velocity: " + juce::String(midiAnalysis.averageVelocity, 1));
            lines.add("  Suggestion: " + midiAnalysis.suggestion);
        }

        lines.add("");
        lines.add("Processing");
        lines.add("  Preset: " + getCurrentPresetDisplayName());
        if (chainNote.isNotEmpty())
            lines.add("  Chain note: " + chainNote);
        lines.add("  Input gain: " + juce::String(getParameter(processor.parameters, ParameterIDs::inputGainDb), 2) + " dB");
        lines.add("  Output gain: " + juce::String(getParameter(processor.parameters, ParameterIDs::outputGainDb), 2) + " dB");
        lines.add("  Ceiling: " + juce::String(getParameter(processor.parameters, ParameterIDs::limiterCeilingDb), 2) + " dB");
        lines.add("  Loudness: " + juce::String(getParameter(processor.parameters, ParameterIDs::loudnessMacro), 3));
        lines.add("  Width: " + juce::String(getParameter(processor.parameters, ParameterIDs::widthMacro), 3));
        lines.add("  Mud: " + juce::String(getParameter(processor.parameters, ParameterIDs::mudTrim), 3));
        lines.add("  De-Esser: " + juce::String(getParameter(processor.parameters, ParameterIDs::deEsser), 3));
        lines.add("  De-Chirp: " + juce::String(getParameter(processor.parameters, ParameterIDs::deChirp), 3));
        lines.add("  MB Tight: " + juce::String(getParameter(processor.parameters, ParameterIDs::multibandTightness), 3));

        if (stemProfileSummary.isNotEmpty())
            lines.add("  " + stemProfileSummary);
        if (sectionMastering.summary.isNotEmpty())
            lines.add("  " + sectionMastering.summary);
        if (referenceSummary.isNotEmpty())
            lines.add("  " + referenceSummary);

        lines.add("");
        lines.add("Notes");
        lines.add("  This report is generated from the rendered audio buffer after standalone processing, level match, safety ceiling and export dither.");

        reportFile.replaceWithText(lines.joinIntoString("\n"));
        return reportFile;
    }

    void applyExportDitherIfNeeded(juce::AudioBuffer<float>& buffer, int numSamples, int bitDepth, juce::Random& random) const
    {
        if (bitDepth > 16)
            return;

        const auto lsb = 1.0f / static_cast<float>(1 << (bitDepth - 1));
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            auto* samples = buffer.getWritePointer(channel);
            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto tpdf = (random.nextFloat() - random.nextFloat()) * lsb;
                samples[sample] = juce::jlimit(-1.0f, 1.0f, samples[sample] + tpdf);
            }
        }
    }

    int getSelectedExportBitDepth() const
    {
        if (exportDepthBox.getSelectedItemIndex() == 3)
            return 16;
        if (exportDepthBox.getSelectedItemIndex() == 4)
            return 32;
        return 24;
    }

    float getSelectedExportTargetCeilingDb() const
    {
        switch (exportDepthBox.getSelectedItemIndex())
        {
            case 1:  return -2.0f; // Strict streaming
            case 3:  return -2.0f; // CD/distributor
            default: return -1.0f;
        }
    }

    juce::String getSelectedExportTargetName() const
    {
        const auto text = exportDepthBox.getText();
        return text.isNotEmpty() ? text : juce::String("Hi-Res 24 Native / -1 TP");
    }

    static juce::String makeExportResolutionSummary(int bitDepth, double sampleRate)
    {
        const auto rate = juce::String(sampleRate / 1000.0, sampleRate >= 88200.0 ? 1 : 0) + " kHz";

        if (bitDepth >= 24 && sampleRate > 48000.0)
            return "Hi-Res native " + juce::String(bitDepth) + "-bit / " + rate;
        if (bitDepth >= 24 && sampleRate >= 48000.0)
            return "Lossless master " + juce::String(bitDepth) + "-bit / " + rate;
        if (bitDepth >= 24)
            return "24-bit distribution master / " + rate;
        return "16-bit compatibility master / " + rate + " with dither";
    }

    static juce::String makePlatformDeliverySummary(int bitDepth,
                                                    double sampleRate,
                                                    const AnalysisStats& stats,
                                                    int64_t clippedSamples)
    {
        juce::StringArray tags;
        if (bitDepth >= 24 && sampleRate > 48000.0)
            tags.add("Apple/TIDAL/Qobuz hi-res capable");
        else if (bitDepth >= 24)
            tags.add("streaming lossless capable");
        else
            tags.add("CD/distributor compatibility");

        if (stats.valid)
        {
            if (stats.truePeakDb <= -2.0f && clippedSamples == 0)
                tags.add("strict -2 dBTP safe");
            else if (stats.truePeakDb <= -1.0f && clippedSamples == 0)
                tags.add("streaming -1 dBTP safe");
            else
                tags.add("true peak needs review");

            if (stats.estimatedLufs >= -16.0f && stats.estimatedLufs <= -12.0f)
                tags.add("normalization friendly");
            else if (stats.estimatedLufs > -12.0f)
                tags.add("loud master, prefer -2 dBTP");
        }

        return tags.joinIntoString(" | ");
    }

    void showPresetMenu()
    {
        juce::PopupMenu menu;
        constexpr int loadBase = 1000;
        constexpr int previousPresetId = 1;
        constexpr int nextPresetId = 2;
        constexpr int saveAutoId = 3;
        constexpr int saveClipboardId = 4;
        constexpr int renameClipboardId = 5;
        constexpr int deleteCurrentId = 6;
        constexpr int setChainNoteId = 7;
        constexpr int clearChainNoteId = 8;

        const auto ids = processor.getAvailablePresetIds();
        const auto names = processor.getAvailablePresetNames();
        const auto currentId = processor.getCurrentPresetId();
        const auto currentIndex = ids.indexOf(currentId);
        const auto clipboardText = juce::SystemClipboard::getTextFromClipboard().trim().unquoted();
        const auto isCurrentUserPreset = processor.isUserPreset(currentId);

        menu.addItem(previousPresetId, "Previous preset", currentIndex > 0);
        menu.addItem(nextPresetId, "Next preset", currentIndex >= 0 && currentIndex < ids.size() - 1);
        menu.addSeparator();
        menu.addItem(saveAutoId, "Save user preset - auto name");
        menu.addItem(saveClipboardId, "Save user preset - clipboard name", clipboardText.isNotEmpty());
        menu.addItem(renameClipboardId, "Rename current user preset - clipboard name", isCurrentUserPreset && clipboardText.isNotEmpty());
        menu.addItem(deleteCurrentId, "Delete current user preset", isCurrentUserPreset);
        menu.addSeparator();
        menu.addItem(setChainNoteId, "Set chain note from clipboard", clipboardText.isNotEmpty());
        menu.addItem(clearChainNoteId, "Clear chain note", chainNote.isNotEmpty());
        menu.addSeparator();

        juce::PopupMenu factoryMenu;
        juce::PopupMenu userMenu;
        auto hasUserPresets = false;

        for (int i = 0; i < ids.size(); ++i)
        {
            const auto id = ids[i];
            const auto name = i < names.size() ? names[i] : id;
            const auto itemId = loadBase + i;
            const auto isUser = processor.isUserPreset(id);
            const auto label = name + (isUser ? "  [User]" : "");

            if (isUser)
            {
                userMenu.addItem(itemId, label, true, id == currentId);
                hasUserPresets = true;
            }
            else
            {
                factoryMenu.addItem(itemId, label, true, id == currentId);
            }
        }

        menu.addSubMenu("Factory presets", factoryMenu);
        menu.addSubMenu("User presets", userMenu, hasUserPresets);

        const juce::Component::SafePointer<StandaloneMasteringComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(presetButton),
            [safeThis, ids, loadBase](int result)
            {
                if (safeThis == nullptr || result <= 0)
                    return;

                if (result == previousPresetId)
                {
                    safeThis->loadAdjacentPreset(-1);
                    return;
                }

                if (result == nextPresetId)
                {
                    safeThis->loadAdjacentPreset(1);
                    return;
                }

                if (result == saveAutoId)
                {
                    safeThis->saveCurrentUserPreset(false);
                    return;
                }

                if (result == saveClipboardId)
                {
                    safeThis->saveCurrentUserPreset(true);
                    return;
                }

                if (result == renameClipboardId)
                {
                    safeThis->renameCurrentUserPresetFromClipboard();
                    return;
                }

                if (result == deleteCurrentId)
                {
                    safeThis->deleteCurrentUserPreset();
                    return;
                }

                if (result == setChainNoteId)
                {
                    safeThis->setChainNoteFromClipboard();
                    return;
                }

                if (result == clearChainNoteId)
                {
                    safeThis->clearChainNote();
                    return;
                }

                const auto index = result - loadBase;
                if (index >= 0 && index < ids.size())
                    safeThis->loadPresetFromBrowser(ids[index]);
            });
    }

    void loadAdjacentPreset(int direction)
    {
        const auto ids = processor.getAvailablePresetIds();
        const auto currentIndex = ids.indexOf(processor.getCurrentPresetId());
        const auto nextIndex = currentIndex + direction;
        if (nextIndex < 0 || nextIndex >= ids.size())
            return;

        loadPresetFromBrowser(ids[nextIndex]);
    }

    void loadPresetFromBrowser(const juce::String& presetId)
    {
        captureUndoSnapshot("before preset browser");
        {
            const juce::ScopedValueSetter<bool> scoped(suppressFactoryPresetLoad, true);
            if (!processor.loadPreset(presetId))
            {
                fileInfo.setText("Preset not found: " + presetId, juce::dontSendNotification);
                return;
            }
            syncPresetControlsFromParameters();
        }

        updatePresetButtonText();
        processor.prepareToPlay(deviceSampleRate, 512);
        resetStandaloneFilterState();
        sectionMastering = {};
        referenceMatch = {};
        exportQualitySummary.clear();
        activeSnapshotSlot = -1;
        snapshotButton.setButtonText("SNAP");
        fileInfo.setText("Loaded preset: " + getCurrentPresetDisplayName(), juce::dontSendNotification);
        logMessage("preset load " + processor.getCurrentPresetId() + " | " + getCurrentPresetDisplayName());
        repaint();
    }

    void saveCurrentUserPreset(bool preferClipboardName)
    {
        juce::String presetName;
        if (preferClipboardName)
            presetName = sanitizeMenuText(juce::SystemClipboard::getTextFromClipboard());
        if (presetName.isEmpty())
            presetName = makeAutoUserPresetName();

        captureUndoSnapshot("before saving user preset");
        juce::String newPresetId;
        if (!processor.saveUserPreset(presetName, newPresetId))
        {
            fileInfo.setText("Could not save user preset", juce::dontSendNotification);
            return;
        }

        activeSnapshotSlot = -1;
        snapshotButton.setButtonText("SNAP");
        updatePresetButtonText();
        fileInfo.setText("Saved user preset: " + processor.getCurrentPresetName(), juce::dontSendNotification);
        logMessage("preset save " + newPresetId + " | " + processor.getCurrentPresetName());
        repaint();
    }

    void renameCurrentUserPresetFromClipboard()
    {
        const auto currentId = processor.getCurrentPresetId();
        if (!processor.isUserPreset(currentId))
            return;

        const auto newName = sanitizeMenuText(juce::SystemClipboard::getTextFromClipboard());
        if (newName.isEmpty())
        {
            fileInfo.setText("Clipboard has no preset name", juce::dontSendNotification);
            return;
        }

        captureUndoSnapshot("before preset rename");
        if (!processor.renameUserPreset(currentId, newName))
        {
            fileInfo.setText("Could not rename user preset", juce::dontSendNotification);
            return;
        }

        fileInfo.setText("Renamed user preset: " + processor.getCurrentPresetName(), juce::dontSendNotification);
        logMessage("preset rename " + currentId + " | " + processor.getCurrentPresetName());
        updatePresetButtonText();
        repaint();
    }

    void deleteCurrentUserPreset()
    {
        const auto currentId = processor.getCurrentPresetId();
        const auto currentName = processor.getCurrentPresetName();
        if (!processor.isUserPreset(currentId))
            return;

        if (!processor.deleteUserPreset(currentId))
        {
            fileInfo.setText("Could not delete user preset", juce::dontSendNotification);
            return;
        }

        {
            const juce::ScopedValueSetter<bool> scoped(suppressFactoryPresetLoad, true);
            processor.loadPreset(processor.getCurrentPresetId());
            syncPresetControlsFromParameters();
        }

        updatePresetButtonText();
        processor.prepareToPlay(deviceSampleRate, 512);
        resetStandaloneFilterState();
        sectionMastering = {};
        referenceMatch = {};
        exportQualitySummary.clear();
        fileInfo.setText("Deleted user preset: " + currentName + " | loaded " + getCurrentPresetDisplayName(), juce::dontSendNotification);
        logMessage("preset delete " + currentId + " | " + currentName);
        repaint();
    }

    void setChainNoteFromClipboard()
    {
        const auto note = sanitizeChainNote(juce::SystemClipboard::getTextFromClipboard());
        if (note.isEmpty())
        {
            fileInfo.setText("Clipboard has no chain note", juce::dontSendNotification);
            return;
        }

        captureUndoSnapshot("before chain note");
        chainNote = note;
        fileInfo.setText("Chain note: " + chainNote, juce::dontSendNotification);
        logMessage("chain note set " + chainNote);
        repaint();
    }

    void clearChainNote()
    {
        if (chainNote.isEmpty())
            return;

        captureUndoSnapshot("before clearing chain note");
        chainNote.clear();
        fileInfo.setText("Chain note cleared", juce::dontSendNotification);
        repaint();
    }

    void syncPresetControlsFromParameters()
    {
        const auto genreIndex = juce::jlimit(0, ParameterIDs::genreIds.size() - 1,
            static_cast<int>(getParameter(processor.parameters, ParameterIDs::selectedGenre)));
        const auto intensityIndex = juce::jlimit(0, ParameterIDs::intensityModeIds.size() - 1,
            static_cast<int>(getParameter(processor.parameters, ParameterIDs::intensityMode)));
        genreBox.setSelectedItemIndex(genreIndex, juce::dontSendNotification);
        intensityBox.setSelectedItemIndex(intensityIndex, juce::dontSendNotification);
    }

    juce::String getCurrentPresetDisplayName() const
    {
        const auto name = processor.getCurrentPresetName();
        if (name.isEmpty())
            return "Custom";
        return name + (processor.isUserPreset(processor.getCurrentPresetId()) ? " [User]" : " [Factory]");
    }

    void updatePresetButtonText()
    {
        auto name = processor.getCurrentPresetName();
        if (name.isEmpty())
            name = "Custom";

        const auto source = processor.isUserPreset(processor.getCurrentPresetId()) ? "USER: " : "PRESET: ";
        auto label = source + name;
        if (label.length() > 28)
            label = label.substring(0, 25).trim() + "...";
        presetButton.setButtonText(label);
    }

    juce::String makeAutoUserPresetName() const
    {
        juce::StringArray parts;
        if (loadedFile.existsAsFile())
            parts.add(loadedFile.getFileNameWithoutExtension());
        parts.add(processor.getCurrentPresetName().isNotEmpty() ? processor.getCurrentPresetName() : "Custom");
        parts.add(juce::Time::getCurrentTime().toString(false, true, true, true));
        return sanitizeMenuText(parts.joinIntoString(" - "));
    }

    static juce::String sanitizeMenuText(juce::String text)
    {
        text = text.trim().unquoted();
        text = text.replace("\r", " ");
        text = text.replace("\n", " ");
        while (text.contains("  "))
            text = text.replace("  ", " ");
        return text.substring(0, 96).trim();
    }

    static juce::String sanitizeChainNote(juce::String text)
    {
        text = text.trim().unquoted();
        text = text.replace("\r\n", " / ");
        text = text.replace("\n", " / ");
        text = text.replace("\r", " / ");
        while (text.contains("  "))
            text = text.replace("  ", " ");
        return text.substring(0, 280).trim();
    }

    void showSnapshotMenu()
    {
        juce::PopupMenu menu;
        constexpr int storeBase = 100;
        constexpr int recallBase = 200;
        constexpr int clearBase = 300;

        menu.addItem(1, "Store current to next empty slot");
        menu.addSeparator();
        for (int slot = 0; slot < static_cast<int>(snapshots.size()); ++slot)
            menu.addItem(storeBase + slot, "Store " + getSnapshotSlotName(slot));

        menu.addSeparator();
        for (int slot = 0; slot < static_cast<int>(snapshots.size()); ++slot)
            menu.addItem(recallBase + slot, "Recall " + getSnapshotSlotName(slot), snapshots[static_cast<size_t>(slot)].valid);

        menu.addSeparator();
        for (int slot = 0; slot < static_cast<int>(snapshots.size()); ++slot)
            menu.addItem(clearBase + slot, "Clear " + getSnapshotSlotName(slot), snapshots[static_cast<size_t>(slot)].valid);

        const juce::Component::SafePointer<StandaloneMasteringComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(snapshotButton),
            [safeThis, storeBase, recallBase, clearBase](int result)
            {
                if (safeThis == nullptr || result <= 0)
                    return;

                if (result == 1)
                {
                    safeThis->storeNextSnapshot();
                    return;
                }

                if (result >= storeBase && result < storeBase + static_cast<int>(safeThis->snapshots.size()))
                {
                    safeThis->storeSnapshot(result - storeBase);
                    return;
                }

                if (result >= recallBase && result < recallBase + static_cast<int>(safeThis->snapshots.size()))
                {
                    safeThis->recallSnapshot(result - recallBase);
                    return;
                }

                if (result >= clearBase && result < clearBase + static_cast<int>(safeThis->snapshots.size()))
                    safeThis->clearSnapshot(result - clearBase);
            });
    }

    void storeNextSnapshot()
    {
        for (int slot = 0; slot < static_cast<int>(snapshots.size()); ++slot)
        {
            if (!snapshots[static_cast<size_t>(slot)].valid)
            {
                storeSnapshot(slot);
                return;
            }
        }

        storeSnapshot(0);
    }

    void storeSnapshot(int slot)
    {
        if (!isValidSnapshotSlot(slot))
            return;

        auto& snapshot = snapshots[static_cast<size_t>(slot)];
        snapshot.valid = true;
        snapshot.state.reset();
        processor.getStateInformation(snapshot.state);
        snapshot.summary = makeSnapshotSummary();
        snapshot.name = getSnapshotSlotLabel(slot);
        snapshot.referenceMatch = referenceMatch;
        snapshot.sectionMastering = sectionMastering;
        snapshot.stemProfileSummary = stemProfileSummary;
        snapshot.chainNote = chainNote;
        snapshot.capturedAt = juce::Time::getCurrentTime();
        activeSnapshotSlot = slot;
        snapshotButton.setButtonText("SNAP " + juce::String(slot + 1));
        fileInfo.setText("Stored " + snapshot.name + ": " + snapshot.summary, juce::dontSendNotification);
        logMessage("snapshot store " + snapshot.name + " | " + snapshot.summary);
        repaint();
    }

    void recallSnapshot(int slot)
    {
        if (!isValidSnapshotSlot(slot))
            return;

        const auto& snapshot = snapshots[static_cast<size_t>(slot)];
        if (!snapshot.valid)
            return;

        captureUndoSnapshot("before " + snapshot.name);
        processor.setStateInformation(snapshot.state.getData(), static_cast<int>(snapshot.state.getSize()));
        syncPresetControlsFromParameters();
        updatePresetButtonText();
        processor.prepareToPlay(deviceSampleRate, 512);
        resetStandaloneFilterState();
        referenceMatch = snapshot.referenceMatch;
        sectionMastering = snapshot.sectionMastering;
        stemProfileSummary = snapshot.stemProfileSummary;
        chainNote = snapshot.chainNote;
        exportQualitySummary.clear();
        activeSnapshotSlot = slot;
        snapshotButton.setButtonText("SNAP " + juce::String(slot + 1));
        fileInfo.setText("Recalled " + snapshot.name + ": " + snapshot.summary, juce::dontSendNotification);
        logMessage("snapshot recall " + snapshot.name + " | " + snapshot.summary);
        repaint();
    }

    void clearSnapshot(int slot)
    {
        if (!isValidSnapshotSlot(slot))
            return;

        snapshots[static_cast<size_t>(slot)] = {};
        if (activeSnapshotSlot == slot)
        {
            activeSnapshotSlot = -1;
            snapshotButton.setButtonText("SNAP");
        }
        fileInfo.setText("Cleared " + getSnapshotSlotName(slot), juce::dontSendNotification);
        repaint();
    }

    void captureUndoSnapshot(const juce::String& reason)
    {
        if (batchInProgress || restoringSnapshot)
            return;

        undoSnapshot.valid = true;
        undoSnapshot.state.reset();
        processor.getStateInformation(undoSnapshot.state);
        undoSnapshot.name = "Undo";
        undoSnapshot.summary = reason + ": " + makeSnapshotSummary();
        undoSnapshot.referenceMatch = referenceMatch;
        undoSnapshot.sectionMastering = sectionMastering;
        undoSnapshot.stemProfileSummary = stemProfileSummary;
        undoSnapshot.chainNote = chainNote;
        undoSnapshot.capturedAt = juce::Time::getCurrentTime();
    }

    void restoreUndoSnapshot()
    {
        if (!undoSnapshot.valid)
        {
            fileInfo.setText("Undo: no snapshot yet", juce::dontSendNotification);
            return;
        }

        const juce::ScopedValueSetter<bool> scoped(restoringSnapshot, true);
        processor.setStateInformation(undoSnapshot.state.getData(), static_cast<int>(undoSnapshot.state.getSize()));
        syncPresetControlsFromParameters();
        updatePresetButtonText();
        processor.prepareToPlay(deviceSampleRate, 512);
        resetStandaloneFilterState();
        referenceMatch = undoSnapshot.referenceMatch;
        sectionMastering = undoSnapshot.sectionMastering;
        stemProfileSummary = undoSnapshot.stemProfileSummary;
        chainNote = undoSnapshot.chainNote;
        exportQualitySummary.clear();
        fileInfo.setText("Undo restored: " + undoSnapshot.summary, juce::dontSendNotification);
        undoSnapshot.valid = false;
        activeSnapshotSlot = -1;
        snapshotButton.setButtonText("SNAP");
        repaint();
    }

    static bool isValidSnapshotSlot(int slot)
    {
        return slot >= 0 && slot < 4;
    }

    juce::String getSnapshotSlotName(int slot) const
    {
        const auto label = getSnapshotSlotLabel(slot);
        const auto& snapshot = snapshots[static_cast<size_t>(juce::jlimit(0, 3, slot))];
        return snapshot.valid ? label + " - " + snapshot.summary : label + " - empty";
    }

    static juce::String getSnapshotSlotLabel(int slot)
    {
        return juce::String::charToString(static_cast<juce_wchar>('A' + juce::jlimit(0, 3, slot)));
    }

    juce::String makeSnapshotSummary() const
    {
        juce::StringArray parts;
        parts.add(getCurrentPresetDisplayName());
        parts.add("LU " + juce::String(getParameter(processor.parameters, ParameterIDs::loudnessMacro), 2));
        parts.add("W " + juce::String(getParameter(processor.parameters, ParameterIDs::widthMacro), 2));
        parts.add("Ceil " + juce::String(getParameter(processor.parameters, ParameterIDs::limiterCeilingDb), 1) + " dB");
        if (referenceMatch.valid)
            parts.add(referenceMatch.summary);
        return parts.joinIntoString(" | ");
    }

    void loadSelectedFactoryPreset(bool captureUndo = true)
    {
        if (suppressFactoryPresetLoad)
            return;

        const auto genreIndex = genreBox.getSelectedItemIndex();
        const auto intensityIndex = intensityBox.getSelectedItemIndex();
        if (genreIndex < 0 || intensityIndex < 0)
            return;

        if (captureUndo)
            captureUndoSnapshot("before preset");
        const auto presetId = "factory." + ParameterIDs::genreIds[genreIndex] + "." + ParameterIDs::intensityModeIds[intensityIndex];
        processor.loadPreset(presetId);
        updatePresetButtonText();
        sectionMastering = {};
        referenceMatch = {};
        repaint();
    }

    void showAutoMasterMenu()
    {
        if (!analysisStats.valid)
        {
            fileInfo.setText("Load a WAV before Auto Master", juce::dontSendNotification);
            return;
        }

        const auto genreIndex = juce::jlimit(0, ParameterIDs::genreIds.size() - 1, genreBox.getSelectedItemIndex());
        const auto intensityIndex = juce::jlimit(0, ParameterIDs::intensityModeIds.size() - 1, intensityBox.getSelectedItemIndex());
        const auto suggestion = makeAiSuggestionSummary(analysisStats,
                                                        ParameterIDs::genreIds[genreIndex],
                                                        ParameterIDs::intensityModeIds[intensityIndex],
                                                        midiAnalysis.valid);
        fileInfo.setText(suggestion, juce::dontSendNotification);

        juce::PopupMenu menu;
        menu.addItem(1, "Apply AI Master 50%");
        menu.addItem(2, "Apply AI Master 75%");
        menu.addItem(3, "Apply AI Master 100%");
        menu.addSeparator();
        menu.addItem(4, suggestion, false, false);

        const juce::Component::SafePointer<StandaloneMasteringComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(autoMasterButton),
            [safeThis](int result)
            {
                if (safeThis == nullptr || result <= 0 || result == 4)
                    return;
                safeThis->applyAdaptiveMaster(result == 1 ? 0.50f : (result == 2 ? 0.75f : 1.0f));
            });
    }

    void applyAdaptiveMaster(float strength = 1.0f)
    {
        if (!analysisStats.valid)
        {
            fileInfo.setText("Load a WAV before Auto Master", juce::dontSendNotification);
            return;
        }

        captureUndoSnapshot("before Auto Master");
        juce::MemoryBlock preAutoState;
        processor.getStateInformation(preAutoState);
        updatePresetButtonText();
        setMasteredMonitoring();
        sectionMastering = {};
        referenceMatch = {};

        const auto genreIndex = juce::jlimit(0, ParameterIDs::genreIds.size() - 1, genreBox.getSelectedItemIndex());
        const auto intensityIndex = juce::jlimit(0, ParameterIDs::intensityModeIds.size() - 1, intensityBox.getSelectedItemIndex());
        const auto genreId = ParameterIDs::genreIds[genreIndex];
        const auto intensityId = ParameterIDs::intensityModeIds[intensityIndex];
        const auto targetLufs = getAutoMasterTargetLufs(genreId, intensityId);
        const auto loudnessGap = targetLufs - analysisStats.estimatedLufs;

        const auto isAlreadyLoud = analysisStats.estimatedLufs > targetLufs - 1.0f;
        const auto isLowDynamics = analysisStats.crestDb < getAutoMasterMinimumCrestDb(genreId, intensityId);
        const auto peakIsHot = analysisStats.truePeakDb > -3.0f;
        const auto peakIsCritical = analysisStats.truePeakDb > -1.2f || analysisStats.peakDb > -0.8f;
        const auto availablePeakHeadroom = juce::jlimit(0.0f, 7.0f, -1.0f - analysisStats.truePeakDb);
        const auto safeLoudnessGap = juce::jlimit(0.0f, getAutoMasterLiftCapDb(intensityId), loudnessGap);
        const auto inputLiftDb = getAutoMasterInputLiftDb(safeLoudnessGap, availablePeakHeadroom, peakIsHot, isLowDynamics, intensityId);
        const auto limiterCeilingDb = getAutoMasterLimiterCeilingDb(intensityId, targetLufs, analysisStats);

        setParameter(processor.parameters, ParameterIDs::maximizerEnabled, 1.0f);
        setParameter(processor.parameters, ParameterIDs::inputGainDb, inputLiftDb);
        setParameter(processor.parameters, ParameterIDs::limiterCeilingDb, limiterCeilingDb);
        setParameter(processor.parameters, ParameterIDs::limiterDrive,
                     (isAlreadyLoud || isLowDynamics || peakIsCritical) ? 0.0f : juce::jlimit(0.0f, 0.10f, safeLoudnessGap / 34.0f));
        setParameter(processor.parameters, ParameterIDs::loudnessMacro,
                     (isAlreadyLoud || isLowDynamics) ? juce::jlimit(-0.12f, 0.015f, loudnessGap / 36.0f)
                                                      : juce::jlimit(0.0f, 0.10f, safeLoudnessGap / 36.0f));
        setParameter(processor.parameters, ParameterIDs::outputGainDb,
                     peakIsCritical ? -2.2f : (peakIsHot ? -1.8f : juce::jlimit(-2.4f, -0.6f, loudnessGap * 0.035f - 1.25f)));

        const auto glue = analysisStats.crestDb > 16.0f ? 0.11f : (isLowDynamics ? 0.025f : 0.060f);
        setParameter(processor.parameters, ParameterIDs::glueAmount, intensityId == "aggressive" ? juce::jmin(0.12f, glue + 0.025f) : glue);
        setParameter(processor.parameters, ParameterIDs::multibandTightness, analysisStats.crestDb > 14.0f ? 0.085f : (isLowDynamics ? 0.030f : 0.050f));
        setParameter(processor.parameters, ParameterIDs::lowCutEnabled, 1.0f);
        setParameter(processor.parameters, ParameterIDs::highCutEnabled, 0.0f);
        setParameter(processor.parameters, ParameterIDs::monoLow, analysisStats.correlation < 0.25f ? 0.36f : 0.18f);

        if (isLowDynamics)
        {
            blendParameter(ParameterIDs::punchMacro, -0.04f, 0.35f);
            blendParameter(ParameterIDs::loudnessMacro, -0.06f, 0.30f);
            blendParameter(ParameterIDs::deChirp, 0.06f, 0.35f);
        }

        if (genreId == "edmChillout")
        {
            setParameter(processor.parameters, ParameterIDs::bassTrim, 0.06f);
            setParameter(processor.parameters, ParameterIDs::trebleTrim, 0.04f);
            setParameter(processor.parameters, ParameterIDs::widthMacro, 0.18f);
        }
        else if (genreId == "phonk")
        {
            setParameter(processor.parameters, ParameterIDs::bassTrim, 0.08f);
            setParameter(processor.parameters, ParameterIDs::mudTrim, -0.12f);
            setParameter(processor.parameters, ParameterIDs::analogLife, 0.03f);
        }
        else if (genreId == "rnbLatin")
        {
            setParameter(processor.parameters, ParameterIDs::midTrim, 0.07f);
            setParameter(processor.parameters, ParameterIDs::warmthMacro, 0.03f);
            setParameter(processor.parameters, ParameterIDs::deEsser, 0.08f);
        }
        else if (genreId == "noir")
        {
            setParameter(processor.parameters, ParameterIDs::trebleTrim, -0.08f);
            setParameter(processor.parameters, ParameterIDs::analogLife, 0.025f);
            setParameter(processor.parameters, ParameterIDs::widthMacro, 0.06f);
        }
        else
        {
            setParameter(processor.parameters, ParameterIDs::bassTrim, 0.05f);
            setParameter(processor.parameters, ParameterIDs::trebleTrim, 0.03f);
            setParameter(processor.parameters, ParameterIDs::widthMacro, 0.15f);
        }

        applyTonalTargetMastering(genreId, intensityId);
        applyStemAwarePostProfile(intensityId);
        applyMidiInformedRepairProfile(intensityId);
        configureSectionAwareMastering(intensityId);

        fileInfo.setText(juce::String(referenceStats.valid ? "Reference Auto Master: target " : "Clean Auto Master: target ")
                         + juce::String(targetLufs, 1) + " LUFS"
                         + " | strength " + juce::String(strength * 100.0f, 0) + "%"
                         + " | " + stemRoleLabel(loadedStemRole)
                         + (sectionMastering.enabled ? " + MIDI sections" : ""),
                         juce::dontSendNotification);

        if (strength < 0.999f)
            blendCurrentStateFrom(preAutoState, strength);

        repaint();
    }

    void blendCurrentStateFrom(const juce::MemoryBlock& previousState, float strength)
    {
        if (previousState.getSize() == 0)
            return;

        juce::MemoryBlock targetState;
        processor.getStateInformation(targetState);
        processor.setStateInformation(previousState.getData(), static_cast<int>(previousState.getSize()));

        std::map<juce::String, float> targets;
        {
            SoraSleepMasterAudioProcessor targetProcessor;
            targetProcessor.setStateInformation(targetState.getData(), static_cast<int>(targetState.getSize()));
            for (const auto& id : ParameterIDs::allParameterIds)
                if (auto* value = targetProcessor.parameters.getRawParameterValue(id))
                    targets[id] = value->load();
        }

        for (const auto& [id, target] : targets)
        {
            if (ParameterIDs::isChoiceId(id) || ParameterIDs::isBooleanId(id))
            {
                setParameter(processor.parameters, id, target);
                continue;
            }

            const auto current = getParameter(processor.parameters, id);
            setParameter(processor.parameters, id, clampParameterValue(id, current * (1.0f - strength) + target * strength));
        }

        processor.prepareToPlay(deviceSampleRate, 512);
        resetStandaloneFilterState();
    }

    void applyStemAwarePostProfile(const juce::String& intensityId)
    {
        if (loadedStemRole == StemRole::FullMix)
            return;

        const auto strength = intensityId == "safe" ? 0.60f : (intensityId == "aggressive" ? 1.0f : 0.78f);
        juce::String action;

        switch (loadedStemRole)
        {
            case StemRole::Vocal:
                blendParameter(ParameterIDs::bassTrim, -0.12f * strength, 0.58f);
                blendParameter(ParameterIDs::mudTrim, -0.14f * strength, 0.66f);
                blendParameter(ParameterIDs::midTrim, 0.08f * strength, 0.50f);
                blendParameter(ParameterIDs::trebleTrim, -0.04f * strength, 0.38f);
                blendParameter(ParameterIDs::deEsser, 0.18f * strength, 0.68f);
                blendParameter(ParameterIDs::deChirp, 0.10f * strength, 0.58f);
                blendParameter(ParameterIDs::widthMacro, -0.06f * strength, 0.42f);
                blendParameter(ParameterIDs::limiterDrive, 0.0f, 0.60f);
                action = "vocal cleanup";
                break;

            case StemRole::Drums:
                blendParameter(ParameterIDs::punchMacro, 0.14f * strength, 0.58f);
                blendParameter(ParameterIDs::glueAmount, 0.10f * strength, 0.52f);
                blendParameter(ParameterIDs::multibandTightness, 0.08f * strength, 0.48f);
                blendParameter(ParameterIDs::mudTrim, -0.08f * strength, 0.48f);
                blendParameter(ParameterIDs::limiterDrive, 0.04f * strength, 0.40f);
                action = "drum punch";
                break;

            case StemRole::Bass:
                blendParameter(ParameterIDs::monoLow, 0.58f, 0.72f);
                blendParameter(ParameterIDs::monoHigh, 0.18f, 0.42f);
                blendParameter(ParameterIDs::bassTrim, 0.06f * strength, 0.44f);
                blendParameter(ParameterIDs::mudTrim, -0.16f * strength, 0.66f);
                blendParameter(ParameterIDs::widthMacro, -0.18f * strength, 0.62f);
                blendParameter(ParameterIDs::multibandTightness, 0.12f * strength, 0.56f);
                blendParameter(ParameterIDs::limiterDrive, 0.0f, 0.62f);
                action = "bass lock";
                break;

            case StemRole::Instrumental:
                blendParameter(ParameterIDs::widthMacro, 0.12f * strength, 0.52f);
                blendParameter(ParameterIDs::mudTrim, -0.08f * strength, 0.52f);
                blendParameter(ParameterIDs::deChirp, 0.055f * strength, 0.42f);
                blendParameter(ParameterIDs::trebleTrim, 0.035f * strength, 0.34f);
                blendParameter(ParameterIDs::glueAmount, 0.055f * strength, 0.40f);
                action = "instrumental space";
                break;

            case StemRole::Other:
                blendParameter(ParameterIDs::mudTrim, -0.07f * strength, 0.44f);
                blendParameter(ParameterIDs::deChirp, 0.05f * strength, 0.40f);
                blendParameter(ParameterIDs::limiterDrive, 0.0f, 0.38f);
                action = "stem cleanup";
                break;

            case StemRole::FullMix:
            default:
                return;
        }

        stemProfileSummary = "Stem profile: " + action;
        logMessage(stemProfileSummary + " role=" + stemRoleLabel(loadedStemRole));
    }

    void applyMidiInformedRepairProfile(const juce::String& intensityId)
    {
        if (!midiAnalysis.valid)
            return;

        const auto strength = intensityId == "safe" ? 0.52f : (intensityId == "aggressive" ? 0.92f : 0.72f);
        const auto dense = juce::jlimit(0.0f, 1.0f, (midiAnalysis.noteDensity - 3.2f) / 7.0f);
        const auto sparse = juce::jlimit(0.0f, 1.0f, (2.1f - midiAnalysis.noteDensity) / 2.1f);
        const auto highVelocity = juce::jlimit(0.0f, 1.0f, (midiAnalysis.averageVelocity - 86.0f) / 28.0f);
        const auto highRegister = juce::jlimit(0.0f, 1.0f, (midiAnalysis.averageNote - 66.0f) / 16.0f);
        const auto lowRegister = juce::jlimit(0.0f, 1.0f, (55.0f - midiAnalysis.averageNote) / 16.0f);

        juce::StringArray repairs;
        if (dense > 0.05f)
        {
            blendParameter(ParameterIDs::mudTrim, -0.14f * dense * strength, 0.62f);
            blendParameter(ParameterIDs::multibandTightness, 0.10f * dense * strength, 0.52f);
            blendParameter(ParameterIDs::deChirp, 0.045f * dense * strength, 0.48f);
            blendParameter(ParameterIDs::limiterDrive, 0.025f * (1.0f - dense * 0.35f), 0.30f);
            repairs.add("dense cleanup");
        }

        if (sparse > 0.05f)
        {
            blendParameter(ParameterIDs::widthMacro, 0.12f * sparse * strength, 0.45f);
            blendParameter(ParameterIDs::punchMacro, 0.08f * sparse * strength, 0.48f);
            blendParameter(ParameterIDs::glueAmount, 0.035f * strength, 0.34f);
            repairs.add("sparse preserve");
        }

        if (highVelocity > 0.05f)
        {
            blendParameter(ParameterIDs::loudnessMacro, -0.055f * highVelocity * strength, 0.40f);
            blendParameter(ParameterIDs::deEsser, 0.075f * highVelocity * strength, 0.52f);
            adjustParameter(ParameterIDs::outputGainDb, -0.18f * highVelocity * strength);
            repairs.add("velocity safety");
        }

        if (highRegister > 0.05f)
        {
            blendParameter(ParameterIDs::trebleTrim, -0.09f * highRegister * strength, 0.42f);
            blendParameter(ParameterIDs::deEsser, 0.08f * highRegister * strength, 0.50f);
            repairs.add("high range tame");
        }

        if (lowRegister > 0.05f)
        {
            blendParameter(ParameterIDs::monoLow, 0.28f + 0.18f * lowRegister, 0.44f);
            blendParameter(ParameterIDs::bassTrim, -0.05f * lowRegister * strength, 0.36f);
            blendParameter(ParameterIDs::mudTrim, -0.08f * lowRegister * strength, 0.48f);
            repairs.add("low lock");
        }

        if (repairs.isEmpty())
            repairs.add("balanced MIDI guard");

        sectionMastering.repairApplied = true;
        sectionMastering.repairSummary = "MIDI repair: " + repairs.joinIntoString(", ");
        logMessage(sectionMastering.repairSummary
                   + " density=" + juce::String(midiAnalysis.noteDensity, 2)
                   + " avgNote=" + juce::String(midiAnalysis.averageNote, 1)
                   + " avgVel=" + juce::String(midiAnalysis.averageVelocity, 1));
    }

    void configureSectionAwareMastering(const juce::String& intensityId)
    {
        if (!midiAnalysis.valid || midiAnalysis.sections.empty())
            return;

        auto total = 0.0f;
        auto maxNotes = 1.0f;
        auto activeSections = 0;
        for (const auto& section : midiAnalysis.sections)
        {
            if (section.notes <= 0)
                continue;

            const auto intensity = section.energy * 0.62f + juce::jmin(1.0f, static_cast<float>(section.notes) / 24.0f) * 0.38f;
            total += intensity;
            maxNotes = juce::jmax(maxNotes, static_cast<float>(section.notes));
            ++activeSections;
        }

        if (activeSections <= 0)
            return;

        sectionMastering.enabled = true;
        sectionMastering.averageIntensity = total / static_cast<float>(activeSections);
        sectionMastering.maxNotes = maxNotes;
        sectionMastering.strength = intensityId == "safe" ? 0.35f : (intensityId == "aggressive" ? 0.70f : 0.52f);
        sectionMastering.summary = "Section-aware: " + keyName(midiAnalysis.rootNote, midiAnalysis.minor)
            + ", " + juce::String(midiAnalysis.noteEvents) + " MIDI notes";
        if (sectionMastering.repairSummary.isNotEmpty())
            sectionMastering.summary += " | " + sectionMastering.repairSummary;
        logMessage(sectionMastering.summary + " strength=" + juce::String(sectionMastering.strength, 2));
    }

    void applyTonalTargetMastering(const juce::String& genreId, const juce::String& intensityId)
    {
        if (!analysisStats.tonalBalanceValid)
            return;

        const auto target = getAutoMasterTonalTarget(genreId, intensityId);
        updateReferenceMatchState(target, genreId, intensityId);
        const auto strength = intensityId == "safe" ? 0.55f : (intensityId == "aggressive" ? 0.90f : 0.72f);
        const auto bassAdjust = getTargetTrim(analysisStats.lowBalance, target.low, 0.95f * strength);
        const auto mudAdjust = getTargetTrim(analysisStats.mudBalance, target.mud, 1.20f * strength);
        const auto midAdjust = getTargetTrim(analysisStats.midBalance, target.mid, 0.80f * strength);
        const auto highAdjust = getTargetTrim(analysisStats.highBalance, target.high, 0.72f * strength);

        blendParameter(ParameterIDs::bassTrim, bassAdjust, 0.62f);
        blendParameter(ParameterIDs::mudTrim, mudAdjust, 0.72f);
        blendParameter(ParameterIDs::midTrim, midAdjust, 0.58f);
        blendParameter(ParameterIDs::trebleTrim, highAdjust, 0.52f);

        const auto stereoTarget = getTargetStereoWidth(genreId, intensityId, referenceStats);
        const auto widthAdjust = juce::jlimit(-0.18f, 0.20f, (stereoTarget - analysisStats.stereoWidth) * 0.35f);
        if (std::abs(widthAdjust) > 0.025f)
            blendParameter(ParameterIDs::widthMacro, widthAdjust, 0.45f);
        if (analysisStats.correlation < 0.15f)
            blendParameter(ParameterIDs::monoLow, 0.40f, 0.46f);

        const auto lowMudRisk = analysisStats.lowBalance + analysisStats.mudBalance;
        if (lowMudRisk > target.low + target.mud + 0.08f)
            blendParameter(ParameterIDs::multibandTightness, 0.08f * strength, 0.40f);

        if (analysisStats.highBalance > target.high + 0.07f)
        {
            blendParameter(ParameterIDs::deEsser, 0.08f * strength, 0.55f);
            blendParameter(ParameterIDs::deChirp, 0.04f * strength, 0.38f);
        }
    }

    void updateReferenceMatchState(const TonalTarget& target, const juce::String& genreId, const juce::String& intensityId)
    {
        referenceMatch.valid = analysisStats.valid && analysisStats.tonalBalanceValid;
        if (!referenceMatch.valid)
            return;

        referenceMatch.usedReference = referenceStats.valid && referenceStats.tonalBalanceValid;
        referenceMatch.target = target;
        referenceMatch.targetLufs = getAutoMasterTargetLufs(genreId, intensityId);
        referenceMatch.delta = {
            target.low - analysisStats.lowBalance,
            target.mud - analysisStats.mudBalance,
            target.mid - analysisStats.midBalance,
            target.high - analysisStats.highBalance
        };

        const auto tonalError = std::abs(referenceMatch.delta.low)
                              + std::abs(referenceMatch.delta.mud)
                              + std::abs(referenceMatch.delta.mid)
                              + std::abs(referenceMatch.delta.high);
        const auto loudnessError = std::abs(referenceMatch.targetLufs - analysisStats.estimatedLufs) / 18.0f;
        const auto stereoTarget = getTargetStereoWidth(genreId, intensityId, referenceStats);
        const auto stereoError = std::abs(stereoTarget - analysisStats.stereoWidth) / 1.6f;
        const auto dynamicsTarget = intensityId == "aggressive" ? 8.0f : (intensityId == "safe" ? 11.5f : 9.8f);
        const auto dynamicsError = std::abs(dynamicsTarget - analysisStats.crestDb) / 18.0f;
        const auto weightedError = tonalError * 0.62f + loudnessError * 0.17f + stereoError * 0.11f + dynamicsError * 0.10f;
        referenceMatch.matchPercent = juce::jlimit(0.0f, 100.0f, 100.0f - weightedError * 185.0f);

        juce::StringArray moves;
        addTargetMove(moves, "Low", referenceMatch.delta.low);
        addTargetMove(moves, "Mud", referenceMatch.delta.mud);
        addTargetMove(moves, "Mid", referenceMatch.delta.mid);
        addTargetMove(moves, "High", referenceMatch.delta.high);

        if (analysisStats.stereoWidth < stereoTarget - 0.16f)
            moves.add("widen stereo");
        else if (analysisStats.stereoWidth > stereoTarget + 0.20f || analysisStats.correlation < 0.15f)
            moves.add("narrow/mono-safe stereo");

        if (moves.isEmpty())
            moves.add("subtle polish only");

        referenceMatch.summary = juce::String(referenceMatch.usedReference ? "Reference match " : "Genre match ")
            + juce::String(referenceMatch.matchPercent, 0) + "%";
        referenceMatch.suggestion = moves.joinIntoString(", ");
        logMessage(referenceMatch.summary + " target="
                   + juce::String(target.low, 2) + "/" + juce::String(target.mud, 2) + "/"
                   + juce::String(target.mid, 2) + "/" + juce::String(target.high, 2)
                   + " moves=" + referenceMatch.suggestion);
    }

    static void addTargetMove(juce::StringArray& moves, const juce::String& band, float delta)
    {
        if (std::abs(delta) < 0.025f)
            return;

        moves.add(juce::String(delta > 0.0f ? "add " : "cut ") + band);
    }

    static float getTargetStereoWidth(const juce::String& genreId, const juce::String& intensityId, const AnalysisStats& reference)
    {
        auto target = 0.46f;
        if (genreId == "edmChillout")
            target = 0.62f;
        else if (genreId == "phonk")
            target = 0.40f;
        else if (genreId == "rnbLatin")
            target = 0.48f;
        else if (genreId == "noir")
            target = 0.34f;

        if (intensityId == "safe")
            target -= 0.06f;
        else if (intensityId == "aggressive")
            target += 0.06f;

        if (reference.valid)
            target = target * 0.68f + juce::jlimit(0.10f, 1.25f, reference.stereoWidth) * 0.32f;

        return juce::jlimit(0.12f, 1.25f, target);
    }

    void blendParameter(const juce::String& id, float targetValue, float blend)
    {
        const auto current = getParameter(processor.parameters, id);
        setParameter(processor.parameters, id, clampParameterValue(id, current * (1.0f - blend) + targetValue * blend));
    }

    static float getTargetTrim(float measured, float target, float scale)
    {
        const auto difference = target - measured;
        return juce::jlimit(-0.18f, 0.18f, difference * scale);
    }

    static TonalTarget getTonalTarget(const juce::String& genreId)
    {
        if (genreId == "edmChillout")
            return { 0.34f, 0.16f, 0.25f, 0.25f };
        if (genreId == "phonk")
            return { 0.37f, 0.15f, 0.27f, 0.21f };
        if (genreId == "rnbLatin")
            return { 0.27f, 0.18f, 0.33f, 0.22f };
        if (genreId == "noir")
            return { 0.30f, 0.25f, 0.28f, 0.17f };
        return { 0.30f, 0.18f, 0.28f, 0.24f };
    }

    TonalTarget getAutoMasterTonalTarget(const juce::String& genreId, const juce::String& intensityId) const
    {
        auto target = getTonalTarget(genreId);
        if (!referenceStats.valid || !referenceStats.tonalBalanceValid)
            return target;

        const TonalTarget referenceTarget {
            referenceStats.lowBalance,
            referenceStats.mudBalance,
            referenceStats.midBalance,
            referenceStats.highBalance
        };

        const auto blend = intensityId == "safe" ? 0.20f : (intensityId == "aggressive" ? 0.42f : 0.32f);
        return {
            target.low * (1.0f - blend) + referenceTarget.low * blend,
            target.mud * (1.0f - blend) + referenceTarget.mud * blend,
            target.mid * (1.0f - blend) + referenceTarget.mid * blend,
            target.high * (1.0f - blend) + referenceTarget.high * blend
        };
    }

    static float getTargetLufs(const juce::String& genreId, const juce::String& intensityId)
    {
        float target = -14.0f;
        if (genreId == "edmChillout" || genreId == "phonk")
            target = -13.4f;
        else if (genreId == "rnbLatin")
            target = -13.8f;
        else if (genreId == "noir")
            target = -15.5f;

        if (intensityId == "safe")
            target -= 1.0f;
        else if (intensityId == "aggressive")
            target += genreId == "edmChillout" || genreId == "phonk" ? 1.2f : 0.9f;

        return target;
    }

    float getAutoMasterTargetLufs(const juce::String& genreId, const juce::String& intensityId) const
    {
        auto target = getTargetLufs(genreId, intensityId);
        if (!referenceStats.valid)
            return target;

        const auto referenceTarget = juce::jlimit(-16.5f, -10.8f, referenceStats.estimatedLufs);
        const auto blend = intensityId == "safe" ? 0.22f : (intensityId == "aggressive" ? 0.45f : 0.34f);
        return target * (1.0f - blend) + referenceTarget * blend;
    }

    static float getAutoMasterMinimumCrestDb(const juce::String& genreId, const juce::String& intensityId)
    {
        auto target = 9.0f;
        if (genreId == "noir")
            target = 10.5f;
        else if (genreId == "edmChillout" || genreId == "phonk")
            target = 7.8f;
        else if (genreId == "rnbLatin")
            target = 8.8f;

        if (intensityId == "safe")
            target += 1.0f;
        else if (intensityId == "aggressive")
            target -= 0.8f;

        return target;
    }

    static float getAutoMasterLiftCapDb(const juce::String& intensityId)
    {
        if (intensityId == "safe")
            return 2.0f;
        if (intensityId == "aggressive")
            return 4.2f;
        return 3.2f;
    }

    static float getAutoMasterLimiterCeilingDb(const juce::String& intensityId, float targetLufs, const AnalysisStats& stats)
    {
        if (stats.truePeakDb > -1.2f || targetLufs > -13.2f)
            return -2.0f;
        if (intensityId == "safe")
            return -1.6f;
        if (intensityId == "aggressive")
            return targetLufs > -14.0f ? -1.8f : -1.2f;
        return -1.2f;
    }

    static float getAutoMasterInputLiftDb(float safeLoudnessGap,
                                          float availablePeakHeadroom,
                                          bool peakIsHot,
                                          bool isLowDynamics,
                                          const juce::String& intensityId)
    {
        if (peakIsHot || isLowDynamics || safeLoudnessGap <= 0.0f)
            return 0.0f;

        const auto cap = intensityId == "safe" ? 1.2f : (intensityId == "aggressive" ? 2.8f : 2.1f);
        return juce::jlimit(0.0f, juce::jmin(cap, availablePeakHeadroom * 0.62f), safeLoudnessGap * 0.58f);
    }

    void startActiveTransport()
    {
        if (listeningReference && referenceReaderSource != nullptr)
        {
            referenceTransportSource.setPosition(transportSource.getCurrentPosition());
            transportSource.stop();
            referenceTransportSource.start();
            return;
        }

        if (readerSource != nullptr)
        {
            referenceTransportSource.stop();
            transportSource.start();
        }
    }

    void stopAllTransports()
    {
        transportSource.stop();
        referenceTransportSource.stop();
    }

    void toggleReferenceMonitoring()
    {
        if (referenceReaderSource == nullptr)
        {
            loadReferenceFromClipboard();
            return;
        }

        setReferenceMonitoring(!listeningReference);
    }

    void setReferenceMonitoring(bool enabled)
    {
        if (enabled && referenceReaderSource == nullptr)
            return;

        listeningReference = enabled;
        referenceButton.setToggleState(enabled, juce::dontSendNotification);

        if (enabled)
        {
            rawButton.setToggleState(false, juce::dontSendNotification);
            masteredButton.setToggleState(false, juce::dontSendNotification);
            deltaButton.setToggleState(false, juce::dontSendNotification);
            fileInfo.setText(referenceSummary.isNotEmpty() ? referenceSummary : "Monitoring: REF", juce::dontSendNotification);
        }
        else
        {
            setMonitoringMode(playingMastered);
        }

        if (isPlaying)
            startActiveTransport();
    }

    void loadReferenceFromClipboard()
    {
        const auto path = juce::SystemClipboard::getTextFromClipboard().trim().unquoted();
        const juce::File file(path);
        if (!isSupportedAudioFile(file))
        {
            fileInfo.setText("Copy a reference WAV path, then press REF", juce::dontSendNotification);
            return;
        }

        auto stats = analyzeFileQuick(file);
        if (!stats.valid)
        {
            fileInfo.setText("Reference analyze failed", juce::dontSendNotification);
            return;
        }

        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr)
        {
            fileInfo.setText("Reference load failed", juce::dontSendNotification);
            return;
        }

        const auto referenceSampleRate = reader->sampleRate;
        {
            const juce::ScopedLock lock(bufferLock);
            referenceTransportSource.stop();
            referenceTransportSource.setSource(nullptr);
            referenceReaderSource = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);
            referenceTransportSource.setSource(referenceReaderSource.get(), 32768, &readAheadThread, referenceSampleRate);
            referenceTransportSource.setPosition(transportSource.getCurrentPosition());
        }

        referenceFile = file;
        referenceStats = stats;
        referenceMatch = {};
        referenceSummary = "REF " + file.getFileNameWithoutExtension()
            + ": " + juce::String(stats.estimatedLufs, 1) + " LUFS, "
            + formatDb(stats.truePeakDb) + " TP";
        fileInfo.setText(referenceSummary, juce::dontSendNotification);
        setReferenceMonitoring(true);
        repaint();
    }

    AnalysisStats analyzeFileQuick(const juce::File& file)
    {
        AnalysisStats stats;
        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0)
            return stats;

        stats.sampleRate = reader->sampleRate;
        stats.channels = static_cast<int>(reader->numChannels);
        stats.durationSeconds = reader->sampleRate > 0.0 ? static_cast<double>(reader->lengthInSamples) / reader->sampleRate : 0.0;

        const auto channelsToScan = juce::jmin<int>(2, static_cast<int>(reader->numChannels));
        juce::AudioBuffer<float> scanBuffer(channelsToScan, 8192);
        std::vector<BiquadState> highShelfFilters(static_cast<size_t>(channelsToScan));
        std::vector<BiquadState> highPassFilters(static_cast<size_t>(channelsToScan));
        std::vector<TruePeakState> truePeakStates(static_cast<size_t>(channelsToScan));
        for (int channel = 0; channel < channelsToScan; ++channel)
        {
            highShelfFilters[static_cast<size_t>(channel)] = makeKWeightingHighShelf();
            highPassFilters[static_cast<size_t>(channel)] = makeKWeightingHighPass();
        }

        std::vector<double> loudnessBlocks;
        const auto loudnessBlockSize = juce::jmax<int>(1, static_cast<int>(std::round(reader->sampleRate * 0.400)));
        double currentLoudnessPower = 0.0;
        int currentLoudnessFrames = 0;
        double squareTotal = 0.0;
        double leftSquareTotal = 0.0;
        double rightSquareTotal = 0.0;
        double crossTotal = 0.0;
        double midSquareTotal = 0.0;
        double sideSquareTotal = 0.0;
        double spectralLowSquare = 0.0;
        double spectralMudSquare = 0.0;
        double spectralMidSquare = 0.0;
        double spectralHighSquare = 0.0;
        int64_t measured = 0;
        int64_t channelMeasured = 0;
        int64_t clipped = 0;
        float peak = 0.0f;
        float truePeak = 0.0f;
        std::vector<double> spectralLowState(static_cast<size_t>(channelsToScan), 0.0);
        std::vector<double> spectralLowMidState(static_cast<size_t>(channelsToScan), 0.0);
        std::vector<double> spectralHighMidState(static_cast<size_t>(channelsToScan), 0.0);
        const auto lowCoeff = 1.0 - std::exp(-2.0 * juce::MathConstants<double>::pi * 150.0 / reader->sampleRate);
        const auto lowMidCoeff = 1.0 - std::exp(-2.0 * juce::MathConstants<double>::pi * 520.0 / reader->sampleRate);
        const auto highMidCoeff = 1.0 - std::exp(-2.0 * juce::MathConstants<double>::pi * 4200.0 / reader->sampleRate);

        for (int64_t start = 0; start < reader->lengthInSamples; start += scanBuffer.getNumSamples())
        {
            const auto count = static_cast<int>(juce::jmin<int64_t>(scanBuffer.getNumSamples(), reader->lengthInSamples - start));
            if (count <= 0)
                continue;

            scanBuffer.clear();
            reader->read(&scanBuffer, 0, count, start, true, true);
            for (int sample = 0; sample < count; ++sample)
            {
                double weightedFramePower = 0.0;
                for (int channel = 0; channel < scanBuffer.getNumChannels(); ++channel)
                {
                    const auto value = scanBuffer.getSample(channel, sample);
                    const auto absValue = std::abs(value);
                    peak = juce::jmax(peak, absValue);
                    truePeak = juce::jmax(truePeak, truePeakStates[static_cast<size_t>(channel)].scan(value));
                    squareTotal += static_cast<double>(value) * static_cast<double>(value);
                    ++channelMeasured;
                    if (absValue >= 0.999f)
                        ++clipped;

                    const auto weighted = highPassFilters[static_cast<size_t>(channel)].process(
                        highShelfFilters[static_cast<size_t>(channel)].process(value));
                    weightedFramePower += static_cast<double>(weighted) * static_cast<double>(weighted);

                    auto& lowState = spectralLowState[static_cast<size_t>(channel)];
                    auto& lowMidState = spectralLowMidState[static_cast<size_t>(channel)];
                    auto& highMidState = spectralHighMidState[static_cast<size_t>(channel)];
                    lowState += lowCoeff * (static_cast<double>(value) - lowState);
                    lowMidState += lowMidCoeff * (static_cast<double>(value) - lowMidState);
                    highMidState += highMidCoeff * (static_cast<double>(value) - highMidState);

                    const auto lowBand = lowState;
                    const auto mudBand = lowMidState - lowState;
                    const auto midBand = highMidState - lowMidState;
                    const auto highBand = static_cast<double>(value) - highMidState;
                    spectralLowSquare += lowBand * lowBand;
                    spectralMudSquare += mudBand * mudBand;
                    spectralMidSquare += midBand * midBand;
                    spectralHighSquare += highBand * highBand;
                }

                currentLoudnessPower += weightedFramePower;
                if (++currentLoudnessFrames >= loudnessBlockSize)
                {
                    loudnessBlocks.push_back(currentLoudnessPower / static_cast<double>(currentLoudnessFrames));
                    currentLoudnessPower = 0.0;
                    currentLoudnessFrames = 0;
                }

                if (scanBuffer.getNumChannels() >= 2)
                {
                    const auto left = static_cast<double>(scanBuffer.getSample(0, sample));
                    const auto right = static_cast<double>(scanBuffer.getSample(1, sample));
                    const auto mid = (left + right) * 0.5;
                    const auto side = (left - right) * 0.5;
                    leftSquareTotal += left * left;
                    rightSquareTotal += right * right;
                    crossTotal += left * right;
                    midSquareTotal += mid * mid;
                    sideSquareTotal += side * side;
                }
                ++measured;
            }
        }

        if (currentLoudnessFrames > loudnessBlockSize / 4)
            loudnessBlocks.push_back(currentLoudnessPower / static_cast<double>(currentLoudnessFrames));

        const auto loudnessStats = calculateLoudnessStats(loudnessBlocks);
        finalizeStatsObject(stats, peak, truePeak, squareTotal, channelMeasured, clipped,
                            leftSquareTotal, rightSquareTotal, crossTotal, midSquareTotal, sideSquareTotal, measured,
                            loudnessStats.integrated, loudnessStats.momentary, loudnessStats.shortTerm, loudnessStats.range);

        const auto spectralTotal = spectralLowSquare + spectralMudSquare + spectralMidSquare + spectralHighSquare;
        if (spectralTotal > 0.000000001)
        {
            stats.tonalBalanceValid = true;
            stats.lowBalance = static_cast<float>(spectralLowSquare / spectralTotal);
            stats.mudBalance = static_cast<float>(spectralMudSquare / spectralTotal);
            stats.midBalance = static_cast<float>(spectralMidSquare / spectralTotal);
            stats.highBalance = static_cast<float>(spectralHighSquare / spectralTotal);
        }
        return stats;
    }

    void setMasteredMonitoring()
    {
        setMonitoringMode(true);
    }

    void setMonitoringMode(bool mastered)
    {
        listeningReference = false;
        playingMastered = mastered;
        levelMatchGain = 1.0f;
        referenceButton.setToggleState(false, juce::dontSendNotification);
        masteredButton.setToggleState(mastered, juce::dontSendNotification);
        rawButton.setToggleState(!mastered, juce::dontSendNotification);
        if (!mastered)
            deltaButton.setToggleState(false, juce::dontSendNotification);
        fileInfo.setText(mastered ? "Monitoring: MASTERED" : "Monitoring: RAW", juce::dontSendNotification);
        if (isPlaying)
            startActiveTransport();
    }

    void updateMacroBlendFromDetailedControls()
    {
        const auto bass = static_cast<float>(bassDetailSlider.getValue());
        const auto mud = static_cast<float>(mudSlider.getValue());
        const auto mid = static_cast<float>(midDetailSlider.getValue());
        const auto treble = static_cast<float>(trebleSlider.getValue());
        const auto analog = static_cast<float>(analogLifeSlider.getValue());
        const auto deEsser = static_cast<float>(deEsserSlider.getValue());
        const auto odd = static_cast<float>(oddExciterSlider.getValue());
        const auto even = static_cast<float>(evenExciterSlider.getValue());

        setParameter(processor.parameters, ParameterIDs::toneMacro,
                     clampParameterValue(ParameterIDs::toneMacro, treble * 0.72f + mid * 0.18f - bass * 0.30f - mud * 0.62f - deEsser * 0.18f));
        setParameter(processor.parameters, ParameterIDs::punchMacro,
                     clampParameterValue(ParameterIDs::punchMacro, (bass - 0.5f) * 0.65f + odd * 0.22f));
        setParameter(processor.parameters, ParameterIDs::warmthMacro,
                     clampParameterValue(ParameterIDs::warmthMacro, analog * 0.36f + even * 0.10f - deEsser * 0.12f));
        setParameter(processor.parameters, ParameterIDs::loudnessMacro,
                     clampParameterValue(ParameterIDs::loudnessMacro, even * 0.08f + odd * 0.05f));
    }

    void adjustParameter(const juce::String& id, float delta)
    {
        const auto currentValue = getParameter(processor.parameters, id);
        setParameter(processor.parameters, id, clampParameterValue(id, currentValue + delta));
    }

    void selectQuickFixButton(QuickFix quickFix)
    {
        stereoButton.setToggleState(quickFix == QuickFix::Stereo, juce::dontSendNotification);
        bassButton.setToggleState(quickFix == QuickFix::Bass, juce::dontSendNotification);
        midButton.setToggleState(quickFix == QuickFix::Mid, juce::dontSendNotification);
        highButton.setToggleState(quickFix == QuickFix::High, juce::dontSendNotification);
    }

    void applyQuickFix(QuickFix quickFix)
    {
        setMasteredMonitoring();
        captureUndoSnapshot("before quick fix");
        selectQuickFixButton(quickFix);

        switch (quickFix)
        {
            case QuickFix::Stereo:
                adjustParameter(ParameterIDs::widthMacro, 0.24f);
                adjustParameter(ParameterIDs::outputGainDb, -0.15f);
                fileInfo.setText("Quick Fix: wider stereo image", juce::dontSendNotification);
                break;

            case QuickFix::Bass:
                adjustParameter(ParameterIDs::toneMacro, -0.14f);
                adjustParameter(ParameterIDs::punchMacro, 0.18f);
                adjustParameter(ParameterIDs::warmthMacro, 0.04f);
                adjustParameter(ParameterIDs::outputGainDb, -0.20f);
                fileInfo.setText("Quick Fix: warmer bass and punch", juce::dontSendNotification);
                break;

            case QuickFix::Mid:
                adjustParameter(ParameterIDs::toneMacro, 0.05f);
                adjustParameter(ParameterIDs::punchMacro, 0.10f);
                adjustParameter(ParameterIDs::loudnessMacro, 0.03f);
                adjustParameter(ParameterIDs::outputGainDb, -0.15f);
                fileInfo.setText("Quick Fix: clearer mid presence", juce::dontSendNotification);
                break;

            case QuickFix::High:
                adjustParameter(ParameterIDs::toneMacro, 0.18f);
                adjustParameter(ParameterIDs::warmthMacro, -0.05f);
                adjustParameter(ParameterIDs::outputGainDb, -0.25f);
                fileInfo.setText("Quick Fix: brighter top end", juce::dontSendNotification);
                break;
        }

        repaint();
    }

    void applyLevelMatchIfNeeded(juce::AudioBuffer<float>& mastered, const juce::AudioBuffer<float>& raw)
    {
        if (!levelMatchButton.getToggleState())
            return;

        const auto rawRms = raw.getRMSLevel(0, 0, raw.getNumSamples());
        const auto masteredRms = mastered.getRMSLevel(0, 0, mastered.getNumSamples());
        auto targetGain = 1.0f;

        if (raw.getNumChannels() > 1)
        {
            const auto rawRight = raw.getRMSLevel(1, 0, raw.getNumSamples());
            const auto masteredRight = mastered.getRMSLevel(1, 0, mastered.getNumSamples());
            const auto rawAverage = (rawRms + rawRight) * 0.5f;
            const auto masteredAverage = (masteredRms + masteredRight) * 0.5f;

            if (masteredAverage > 0.00001f)
                targetGain = rawAverage > 0.00001f ? juce::jlimit(0.45f, 1.20f, rawAverage / masteredAverage) : 0.0f;
        }
        else if (masteredRms > 0.00001f)
        {
            targetGain = rawRms > 0.00001f ? juce::jlimit(0.45f, 1.20f, rawRms / masteredRms) : 0.0f;
        }

        const auto previousGain = levelMatchGain;
        levelMatchGain += (targetGain - levelMatchGain) * 0.18f;
        mastered.applyGainRamp(0, mastered.getNumSamples(), previousGain, levelMatchGain);
    }

    void applyStandaloneMasteringControls(juce::AudioBuffer<float>& buffer, double blockEndSample, double sampleRate)
    {
        const auto numSamples = buffer.getNumSamples();
        const auto fadeInSamples = fadeInSlider.getValue() * 8.0 * sampleRate;
        const auto fadeOutSamples = fadeOutSlider.getValue() * 8.0 * sampleRate;
        const auto blockStartSample = juce::jmax(0.0, blockEndSample - static_cast<double>(numSamples));

        for (int sample = 0; sample < numSamples; ++sample)
        {
            float envelope = 1.0f;
            const auto absoluteSample = blockStartSample + sample;
            if (fadeInSamples > 1.0)
                envelope *= static_cast<float>(juce::jlimit(0.0, 1.0, absoluteSample / fadeInSamples));
            if (fadeOutSamples > 1.0 && sourceLengthSamples > 0)
                envelope *= static_cast<float>(juce::jlimit(0.0, 1.0, (static_cast<double>(sourceLengthSamples) - absoluteSample) / fadeOutSamples));

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            {
                auto value = buffer.getSample(channel, sample) * envelope;
                buffer.setSample(channel, sample, value);
            }

            applySectionAwareSample(buffer, sample, absoluteSample, sampleRate);
        }
    }

    float getSectionIntensityAtSample(double absoluteSample, double sampleRate) const
    {
        if (!sectionMastering.enabled || !midiAnalysis.valid || midiAnalysis.sections.empty() || sampleRate <= 0.0)
            return sectionMastering.averageIntensity;

        const auto sourceDuration = sourceLengthSamples > 0 && sourceSampleRate > 0.0
                                        ? static_cast<double>(sourceLengthSamples) / sourceSampleRate
                                        : midiAnalysis.durationSeconds;
        const auto duration = juce::jmax(0.001, sourceDuration);
        const auto seconds = absoluteSample / sampleRate;
        const auto position = juce::jlimit(0.0,
                                           static_cast<double>(midiAnalysis.sections.size() - 1),
                                           seconds / duration * static_cast<double>(midiAnalysis.sections.size() - 1));
        const auto index = static_cast<int>(std::floor(position));
        const auto nextIndex = juce::jmin(index + 1, static_cast<int>(midiAnalysis.sections.size()) - 1);
        const auto alpha = static_cast<float>(position - static_cast<double>(index));

        auto sectionIntensity = [this](int sectionIndex)
        {
            const auto& section = midiAnalysis.sections[static_cast<size_t>(sectionIndex)];
            const auto noteDensity = juce::jlimit(0.0f, 1.0f, static_cast<float>(section.notes) / juce::jmax(1.0f, sectionMastering.maxNotes));
            const auto energy = midiAnalysis.peakSectionEnergy > 0.0f
                                    ? juce::jlimit(0.0f, 1.0f, section.energy / midiAnalysis.peakSectionEnergy)
                                    : 0.0f;
            return energy * 0.58f + noteDensity * 0.42f;
        };

        return sectionIntensity(index) * (1.0f - alpha) + sectionIntensity(nextIndex) * alpha;
    }

    void applySectionAwareSample(juce::AudioBuffer<float>& buffer, int sample, double absoluteSample, double sampleRate) const
    {
        if (!sectionMastering.enabled || buffer.getNumChannels() <= 0)
            return;

        const auto intensity = getSectionIntensityAtSample(absoluteSample, sampleRate);
        const auto contrast = juce::jlimit(-1.0f, 1.0f, intensity - sectionMastering.averageIntensity);
        const auto liftDb = juce::jlimit(-0.45f, 0.45f, contrast * sectionMastering.strength * 1.15f);
        const auto gain = juce::Decibels::decibelsToGain(liftDb);

        if (buffer.getNumChannels() < 2)
        {
            buffer.setSample(0, sample, buffer.getSample(0, sample) * gain);
            return;
        }

        const auto left = buffer.getSample(0, sample);
        const auto right = buffer.getSample(1, sample);
        auto mid = (left + right) * 0.5f;
        auto side = (left - right) * 0.5f;

        const auto widthTrim = juce::jlimit(-0.08f, 0.08f, -contrast * sectionMastering.strength * 0.13f);
        mid *= gain;
        side *= gain * (1.0f + widthTrim);

        buffer.setSample(0, sample, mid + side);
        buffer.setSample(1, sample, mid - side);
    }

    void applySafetyCeiling(juce::AudioBuffer<float>& buffer, int numSamples) const
    {
        const auto ceilingDb = getParameter(processor.parameters, ParameterIDs::limiterCeilingDb);
        applySafetyCeiling(buffer, numSamples, ceilingDb);
    }

    void applySafetyCeiling(juce::AudioBuffer<float>& buffer, int numSamples, float ceilingDb) const
    {
        const auto ceiling = juce::Decibels::decibelsToGain(juce::jmin(-1.0f, ceilingDb));
        float peak = 0.0f;

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            const auto* samples = buffer.getReadPointer(channel);
            for (int sample = 0; sample < numSamples; ++sample)
                peak = juce::jmax(peak, std::abs(samples[sample]));
        }

        if (peak > ceiling)
            buffer.applyGain(0, numSamples, ceiling / juce::jmax(peak, 0.000001f));
    }

    void resetStandaloneFilterState()
    {
    }

    void buildWaveformCache(const juce::File& file)
    {
        logMessage("waveform cache begin");
        waveformMin.clear();
        waveformMax.clear();
        spectrumCache.clear();
        analysisStats = {};

        const int width = 1024;
        waveformMin.resize(width, 0.0f);
        waveformMax.resize(width, 0.0f);
        spectrumCache.resize(96, 0.0f);

        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0)
        {
            logMessage("waveform cache skipped");
            return;
        }

        analysisStats.sampleRate = reader->sampleRate;
        analysisStats.channels = static_cast<int>(reader->numChannels);
        analysisStats.durationSeconds = reader->sampleRate > 0.0 ? static_cast<double>(reader->lengthInSamples) / reader->sampleRate : 0.0;

        juce::AudioBuffer<float> scanBuffer(juce::jmin<int>(2, static_cast<int>(reader->numChannels)), 2048);
        double squareTotal = 0.0;
        double leftSquareTotal = 0.0;
        double rightSquareTotal = 0.0;
        double crossTotal = 0.0;
        double midSquareTotal = 0.0;
        double sideSquareTotal = 0.0;
        int64_t samplesMeasured = 0;
        int64_t channelSamplesMeasured = 0;
        int64_t clippingSamples = 0;
        float peak = 0.0f;
        float truePeakEstimate = 0.0f;

        for (int x = 0; x < width; ++x)
        {
            const auto start = static_cast<int64_t>(x * reader->lengthInSamples / width);
            const auto end = juce::jmax<int64_t>(start + 1, (x + 1) * static_cast<int64_t>(reader->lengthInSamples) / width);
            const auto span = end - start;
            const auto count = static_cast<int>(juce::jmin<int64_t>(scanBuffer.getNumSamples(), span));
            const auto readStart = juce::jlimit<int64_t>(0,
                                                         juce::jmax<int64_t>(0, reader->lengthInSamples - count),
                                                         start + span / 2 - count / 2);
            float minValue = 1.0f;
            float maxValue = -1.0f;

            scanBuffer.clear();
            reader->read(&scanBuffer, 0, count, readStart, true, true);

            for (int sample = 0; sample < count; ++sample)
            {
                float value = 0.0f;
                for (int channel = 0; channel < scanBuffer.getNumChannels(); ++channel)
                {
                    const auto channelValue = scanBuffer.getSample(channel, sample);
                    const auto absValue = std::abs(channelValue);
                    peak = juce::jmax(peak, absValue);
                    squareTotal += static_cast<double>(channelValue) * static_cast<double>(channelValue);
                    ++channelSamplesMeasured;
                    if (absValue >= 0.999f)
                        ++clippingSamples;

                    if (sample > 0)
                    {
                        const auto previousValue = scanBuffer.getSample(channel, sample - 1);
                        truePeakEstimate = juce::jmax(truePeakEstimate, std::abs((previousValue + channelValue) * 0.5f));
                    }

                    value += scanBuffer.getSample(channel, sample);
                }

                value /= static_cast<float>(scanBuffer.getNumChannels());
                minValue = juce::jmin(minValue, value);
                maxValue = juce::jmax(maxValue, value);

                if (scanBuffer.getNumChannels() >= 2)
                {
                    const auto left = static_cast<double>(scanBuffer.getSample(0, sample));
                    const auto right = static_cast<double>(scanBuffer.getSample(1, sample));
                    const auto mid = (left + right) * 0.5;
                    const auto side = (left - right) * 0.5;
                    leftSquareTotal += left * left;
                    rightSquareTotal += right * right;
                    crossTotal += left * right;
                    midSquareTotal += mid * mid;
                    sideSquareTotal += side * side;
                }
                ++samplesMeasured;
            }

            waveformMin[static_cast<size_t>(x)] = minValue;
            waveformMax[static_cast<size_t>(x)] = maxValue;
        }

        for (int band = 0; band < static_cast<int>(spectrumCache.size()); ++band)
        {
            const auto sourceIndex = static_cast<size_t>(juce::jlimit(0,
                                                                      width - 1,
                                                                      band * width / static_cast<int>(spectrumCache.size())));
            const auto rms = juce::jmax(std::abs(waveformMin[sourceIndex]), std::abs(waveformMax[sourceIndex]));
            const auto contour = std::exp(-static_cast<double>(band) / 52.0);
            spectrumCache[static_cast<size_t>(band)] = static_cast<float>(juce::jlimit(0.0, 1.0, rms * 5.0 * contour));
        }

        finalizeAnalysisStats(peak, truePeakEstimate, squareTotal, channelSamplesMeasured, clippingSamples,
                              leftSquareTotal, rightSquareTotal, crossTotal, midSquareTotal, sideSquareTotal,
                              samplesMeasured);

        if (auto detailedStats = analyzeFileQuick(file); detailedStats.valid)
        {
            analysisStats = detailedStats;
            updateAnalysisSummary();
        }

        logMessage("waveform cache complete");
    }

    void finalizeAnalysisStats(float peak,
                               float truePeakEstimate,
                               double squareTotal,
                               int64_t channelSamplesMeasured,
                               int64_t clippingSamples,
                               double leftSquareTotal,
                               double rightSquareTotal,
                               double crossTotal,
                               double midSquareTotal,
                               double sideSquareTotal,
                               int64_t samplesMeasured)
    {
        finalizeStatsObject(analysisStats, peak, truePeakEstimate, squareTotal, channelSamplesMeasured, clippingSamples,
                            leftSquareTotal, rightSquareTotal, crossTotal, midSquareTotal, sideSquareTotal, samplesMeasured);
        updateAnalysisSummary();
    }

    void finalizeStatsObject(AnalysisStats& stats,
                             float peak,
                             float truePeakEstimate,
                             double squareTotal,
                             int64_t channelSamplesMeasured,
                             int64_t clippingSamples,
                             double leftSquareTotal,
                             double rightSquareTotal,
                             double crossTotal,
                             double midSquareTotal,
                             double sideSquareTotal,
                             int64_t samplesMeasured,
                             float integratedLufs = -1000.0f,
                             float momentaryLufs = -1000.0f,
                             float shortTermLufs = -1000.0f,
                             float loudnessRangeDb = 0.0f)
    {
        if (channelSamplesMeasured <= 0)
            return;

        stats.valid = true;
        const auto rms = static_cast<float>(std::sqrt(squareTotal / static_cast<double>(channelSamplesMeasured)));
        stats.peakDb = gainToDb(peak);
        stats.truePeakDb = gainToDb(juce::jmax(peak, truePeakEstimate));
        stats.rmsDb = gainToDb(rms);
        stats.estimatedLufs = integratedLufs > -999.0f ? integratedLufs : stats.rmsDb - 0.7f;
        stats.momentaryLufs = momentaryLufs > -999.0f ? momentaryLufs : stats.estimatedLufs;
        stats.shortTermLufs = shortTermLufs > -999.0f ? shortTermLufs : stats.estimatedLufs;
        stats.loudnessRangeDb = juce::jmax(0.0f, loudnessRangeDb);
        stats.crestDb = stats.peakDb - stats.rmsDb;
        stats.clippingSamples = clippingSamples;

        if (samplesMeasured > 0 && leftSquareTotal > 0.0 && rightSquareTotal > 0.0)
        {
            stats.correlation = static_cast<float>(juce::jlimit(-1.0, 1.0, crossTotal / std::sqrt(leftSquareTotal * rightSquareTotal)));
            stats.stereoWidth = static_cast<float>(juce::jlimit(0.0, 2.0, std::sqrt(sideSquareTotal / juce::jmax(1.0e-12, midSquareTotal))));
        }
        else
        {
            stats.correlation = 1.0f;
            stats.stereoWidth = 0.0f;
        }
    }

    static BiquadState makeKWeightingHighShelf()
    {
        // BS.1770 K-weighting pre-filter coefficients for 48 kHz material.
        return { 1.53512485958697, -2.69169618940638, 1.19839281085285,
                 -1.69065929318241, 0.73248077421585 };
    }

    static BiquadState makeKWeightingHighPass()
    {
        // BS.1770 RLB high-pass coefficients for 48 kHz material.
        return { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
    }

    static float powerToLufs(double power)
    {
        if (power <= 1.0e-20)
            return -120.0f;

        return static_cast<float>(-0.691 + 10.0 * std::log10(power));
    }

    static double lufsToPower(float lufs)
    {
        return std::pow(10.0, (static_cast<double>(lufs) + 0.691) / 10.0);
    }

    static LoudnessStats calculateLoudnessStats(const std::vector<double>& blockPowers)
    {
        LoudnessStats result;
        if (blockPowers.empty())
            return result;

        std::vector<double> absoluteGated;
        absoluteGated.reserve(blockPowers.size());
        auto peakBlockPower = 0.0;
        for (auto power : blockPowers)
        {
            peakBlockPower = juce::jmax(peakBlockPower, power);
            if (powerToLufs(power) > -70.0f)
                absoluteGated.push_back(power);
        }

        if (absoluteGated.empty())
            return result;

        const auto absoluteAverage = std::accumulate(absoluteGated.begin(), absoluteGated.end(), 0.0)
                                     / static_cast<double>(absoluteGated.size());
        const auto relativeGatePower = lufsToPower(powerToLufs(absoluteAverage) - 10.0f);
        std::vector<float> relativeGatedLufs;
        relativeGatedLufs.reserve(absoluteGated.size());

        double integratedPower = 0.0;
        int integratedBlocks = 0;
        for (auto power : absoluteGated)
        {
            if (power >= relativeGatePower)
            {
                integratedPower += power;
                ++integratedBlocks;
                relativeGatedLufs.push_back(powerToLufs(power));
            }
        }

        if (integratedBlocks <= 0)
            return result;

        result.integrated = powerToLufs(integratedPower / static_cast<double>(integratedBlocks));
        result.momentary = powerToLufs(peakBlockPower);

        constexpr int shortTermBlocks = 8; // 8 x 400 ms ~= 3.2 seconds.
        auto bestShortTermPower = 0.0;
        for (size_t start = 0; start < blockPowers.size(); ++start)
        {
            const auto end = juce::jmin(blockPowers.size(), start + static_cast<size_t>(shortTermBlocks));
            const auto windowSize = end - start;
            if (windowSize == 0)
                continue;

            const auto sum = std::accumulate(blockPowers.begin() + static_cast<std::ptrdiff_t>(start),
                                             blockPowers.begin() + static_cast<std::ptrdiff_t>(end),
                                             0.0);
            bestShortTermPower = juce::jmax(bestShortTermPower, sum / static_cast<double>(windowSize));
        }
        result.shortTerm = powerToLufs(bestShortTermPower);

        if (relativeGatedLufs.size() >= 2)
        {
            std::sort(relativeGatedLufs.begin(), relativeGatedLufs.end());
            const auto lowIndex = static_cast<size_t>(std::floor((relativeGatedLufs.size() - 1) * 0.10));
            const auto highIndex = static_cast<size_t>(std::ceil((relativeGatedLufs.size() - 1) * 0.95));
            result.range = juce::jmax(0.0f, relativeGatedLufs[highIndex] - relativeGatedLufs[lowIndex]);
        }

        return result;
    }

    static float gainToDb(float gain)
    {
        return juce::Decibels::gainToDecibels(juce::jmax(gain, 0.000001f));
    }

    static juce::String formatDb(float value)
    {
        return juce::String(value, 1) + " dB";
    }

    static juce::String formatSeconds(double seconds)
    {
        const auto totalSeconds = static_cast<int>(std::round(seconds));
        return juce::String(totalSeconds / 60) + ":" + juce::String(totalSeconds % 60).paddedLeft('0', 2);
    }

    void updateAnalysisSummary()
    {
        if (!analysisStats.valid)
            return;

        juce::StringArray notes;
        if (analysisStats.clippingSamples > 0 || analysisStats.truePeakDb > -0.5f)
            notes.add("Peak risk: lower input/output or limiter ceiling");
        if (analysisStats.estimatedLufs < -18.0f)
            notes.add("Quiet source: needs gain/loudness before limiting");
        else if (analysisStats.estimatedLufs > -9.0f)
            notes.add("Already loud: use gentle compression/limiting");
        if (analysisStats.crestDb < 7.0f)
            notes.add("Low dynamics: avoid heavy loudness");
        else if (analysisStats.crestDb > 16.0f)
            notes.add("Wide dynamics: glue compressor will help");
        if (analysisStats.correlation < 0.15f)
            notes.add("Stereo phase risk: reduce width/mono low");
        if (analysisStats.stereoWidth < 0.18f)
            notes.add("Narrow image: try Stereo quick fix");
        if (analysisStats.tonalBalanceValid)
        {
            if (analysisStats.mudBalance > 0.24f)
                notes.add("Muddy low-mid: reduce Mud");
            if (analysisStats.highBalance > 0.30f)
                notes.add("Bright/harsh top: use De-Esser/High trim");
            if (analysisStats.midBalance < 0.20f)
                notes.add("Scooped mids: add Mid clarity");
        }

        if (notes.isEmpty())
            notes.add("Balanced source: use subtle EQ and limiter");

        analysisStats.summary = notes[0];
        analysisStats.suggestion = notes.joinIntoString(" | ");
        logMessage("analysis complete peak=" + formatDb(analysisStats.peakDb)
                   + " rms=" + formatDb(analysisStats.rmsDb)
                   + " lufs=" + juce::String(analysisStats.estimatedLufs, 1)
                   + " short=" + juce::String(analysisStats.shortTermLufs, 1)
                   + " lra=" + juce::String(analysisStats.loudnessRangeDb, 1)
                   + " crest=" + juce::String(analysisStats.crestDb, 1)
                   + " corr=" + juce::String(analysisStats.correlation, 2)
                   + " tonal=" + juce::String(analysisStats.lowBalance, 2)
                   + "/" + juce::String(analysisStats.mudBalance, 2)
                   + "/" + juce::String(analysisStats.midBalance, 2)
                   + "/" + juce::String(analysisStats.highBalance, 2));
    }

    void drawHeader(juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour(panelAlt().withAlpha(0.90f));
        g.fillRoundedRectangle(area.toFloat(), 7.0f);
        g.setColour(neonOrange().withAlpha(0.40f));
        g.drawRoundedRectangle(area.toFloat(), 7.0f, 1.0f);

        auto badge = juce::Rectangle<int>(area.getRight() - 58, area.getY() + 15, 42, 42).toFloat();
        g.setColour(juce::Colour(0xff06101b));
        g.fillEllipse(badge);
        g.setColour(neonCyan().withAlpha(0.95f));
        g.drawEllipse(badge, 1.4f);
        g.setFont(juce::Font(16.0f, juce::Font::bold));
        g.setColour(juce::Colours::white);
        g.drawText("SS", badge.toNearestInt(), juce::Justification::centred);

        g.setColour(line().withAlpha(0.45f));
        g.drawHorizontalLine(area.getY() + 248, static_cast<float>(area.getX() + 12), static_cast<float>(area.getRight() - 12));
        g.drawHorizontalLine(area.getY() + 322, static_cast<float>(area.getX() + 12), static_cast<float>(area.getRight() - 12));
        g.drawHorizontalLine(area.getBottom() - 92, static_cast<float>(area.getX() + 12), static_cast<float>(area.getRight() - 12));
    }

    void drawSidebarLabel(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text)
    {
        g.setFont(juce::Font(10.5f, juce::Font::bold));
        g.setColour(neonAmber().withAlpha(0.68f));
        g.drawText(text, area, juce::Justification::centredLeft);
    }

    void drawTopBar(juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour(panelAlt().withAlpha(0.82f));
        g.fillRoundedRectangle(area.toFloat(), 7.0f);
        g.setColour(neonCyan().withAlpha(0.32f));
        g.drawRoundedRectangle(area.toFloat(), 7.0f, 1.0f);

        auto label = area.reduced(12, 4).removeFromTop(14);
        g.setFont(juce::Font(10.0f, juce::Font::bold));
        g.setColour(neonAmber().withAlpha(0.70f));
        g.drawText("MONITOR", label.removeFromLeft(280), juce::Justification::centredLeft);
        g.drawText("COMPARE", label.removeFromLeft(240), juce::Justification::centredLeft);
    }

    void drawInspector(juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour(panelAlt().withAlpha(0.88f));
        g.fillRoundedRectangle(area.toFloat(), 7.0f);
        g.setColour(neonOrange().withAlpha(0.36f));
        g.drawRoundedRectangle(area.toFloat(), 7.0f, 1.0f);

        auto inner = area.reduced(12);
        drawSidebarLabel(g, inner.removeFromTop(18), "SAFETY");
        drawSidebarLabel(g, juce::Rectangle<int>(area.getX() + 12, area.getY() + 86, area.getWidth() - 24, 18), "QUICK FIX");

        const auto meterTop = area.getY() + 222;
        auto meter = juce::Rectangle<int>(area.getCentreX() - 21, meterTop, 42, 112);
        drawOutputMeter(g, meter);

        const auto statsTop = meter.getBottom() + 34;
        auto midiPanel = juce::Rectangle<int>(area.getX() + 12, statsTop, area.getWidth() - 24, 84);
        drawMidiPanel(g, midiPanel);

        auto nextPanelTop = midiPanel.getBottom() + 12;
        if (!lastBatchResults.empty())
        {
            auto batchPanel = juce::Rectangle<int>(area.getX() + 12, nextPanelTop, area.getWidth() - 24, 114);
            drawBatchReviewPanel(g, batchPanel);
            nextPanelTop = batchPanel.getBottom() + 12;
        }

        auto statsArea = juce::Rectangle<int>(area.getX() + 12,
                                              nextPanelTop,
                                              area.getWidth() - 24,
                                              juce::jmax(118, area.getBottom() - nextPanelTop - 12));
        drawAnalysisPanel(g, statsArea);
    }

    void drawOutputMeter(juce::Graphics& g, juce::Rectangle<int> meter)
    {
        g.setColour(juce::Colour(0xff06101b));
        g.fillRoundedRectangle(meter.toFloat(), 5.0f);

        const auto peak = juce::jlimit(0.0f, 1.0f, processor.getOutputPeakLevel());
        auto fill = meter.reduced(9);
        fill.removeFromTop(static_cast<int>((1.0f - peak) * fill.getHeight()));
        g.setGradientFill(juce::ColourGradient(neonCyan(), static_cast<float>(fill.getCentreX()), static_cast<float>(fill.getY()),
                                               neonGreen(), static_cast<float>(fill.getCentreX()), static_cast<float>(fill.getBottom()), false));
        if (peak > 0.95f)
            g.setColour(neonPink());
        g.fillRoundedRectangle(fill.toFloat(), 3.0f);

        g.setColour(neonOrange().withAlpha(0.78f));
        g.drawRoundedRectangle(meter.toFloat(), 5.0f, 1.0f);

        g.setFont(juce::Font(9.5f, juce::Font::bold));
        g.setColour(neonAmber().withAlpha(0.82f));
        g.drawText("OUTPUT", meter.withY(meter.getBottom() + 8).withHeight(14), juce::Justification::centred);
    }

    void drawMidiPanel(juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour(juce::Colour(0xff06101b));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(neonViolet().withAlpha(midiAnalysis.valid ? 0.62f : 0.28f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);

        auto inner = area.reduced(12, 9);
        g.setFont(juce::Font(12.0f, juce::Font::bold));
        auto titleRow = inner.removeFromTop(17);
        g.setColour(neonCyan());
        g.drawText("MIDI MAP", titleRow, juce::Justification::centredLeft);
        if (sectionMastering.enabled)
        {
            g.setColour(neonGreen().withAlpha(0.88f));
            g.drawText("SECTION ON", titleRow, juce::Justification::centredRight);
        }
        else if (sectionMastering.repairApplied)
        {
            g.setColour(neonGreen().withAlpha(0.88f));
            g.drawText("MIDI REPAIR", titleRow, juce::Justification::centredRight);
        }

        g.setFont(juce::Font(10.5f));
        if (!midiAnalysis.valid)
        {
            g.setColour(juce::Colour(0xffb7d7ff));
            g.drawFittedText("Drop Suno .mid to unlock key, tempo and section density.",
                             inner, juce::Justification::centredLeft, 2);
            return;
        }

        g.setColour(juce::Colours::white.withAlpha(0.92f));
        g.drawText(midiAnalysis.summary, inner.removeFromTop(17), juce::Justification::centredLeft);
        g.setColour(neonAmber().withAlpha(0.86f));
        g.drawFittedText(sectionMastering.enabled || sectionMastering.repairApplied
                             ? (sectionMastering.summary.isNotEmpty() ? sectionMastering.summary : sectionMastering.repairSummary)
                             : midiAnalysis.suggestion,
                         inner, juce::Justification::centredLeft, 2);
    }

    void drawBatchReviewPanel(juce::Graphics& g, juce::Rectangle<int> area)
    {
        auto counts = getBatchReleaseCounts(lastBatchResults);
        g.setColour(juce::Colour(0xff06101b));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour((counts.fix > 0 ? neonPink() : counts.warn > 0 ? neonAmber() : neonCyan()).withAlpha(0.58f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);

        auto inner = area.reduced(12, 9);
        auto titleRow = inner.removeFromTop(17);
        g.setFont(juce::Font(12.0f, juce::Font::bold));
        g.setColour(neonCyan());
        g.drawText("BATCH REVIEW", titleRow, juce::Justification::centredLeft);

        g.setColour(counts.fix > 0 ? neonPink() : counts.warn > 0 ? neonAmber() : neonGreen());
        g.drawText(makeBatchReviewStatusText(counts), titleRow, juce::Justification::centredRight);

        inner.removeFromTop(4);
        drawBatchCountPill(g, inner.removeFromLeft(58), "OK", counts.ok, neonGreen());
        inner.removeFromLeft(6);
        drawBatchCountPill(g, inner.removeFromLeft(70), "WARN", counts.warn, neonAmber());
        inner.removeFromLeft(6);
        drawBatchCountPill(g, inner.removeFromLeft(58), "FIX", counts.fix, neonPink());

        inner = area.reduced(12, 9).withTrimmedTop(43);
        g.setFont(juce::Font(10.2f));
        g.setColour(juce::Colour(0xffb7d7ff));

        const auto actionable = findFirstBatchReviewIndex(true);
        if (actionable >= 0)
        {
            const auto& item = lastBatchResults[static_cast<size_t>(actionable)];
            g.drawFittedText(item.releaseStatus + ": " + item.sourceFile.getFileName(), inner.removeFromTop(18),
                             juce::Justification::centredLeft, 1);
            g.setColour(neonAmber().withAlpha(0.86f));
            const auto detail = item.cohesionSummary.isNotEmpty() ? item.cohesionSummary
                                                                  : item.exportResult.renderStats.makeWarning();
            g.drawFittedText(detail, inner, juce::Justification::centredLeft, 2);
            return;
        }

        if (lastBatchCsv.existsAsFile())
        {
            g.drawFittedText("All batch items look release-ready.", inner.removeFromTop(18),
                             juce::Justification::centredLeft, 1);
            g.setColour(neonGreen().withAlpha(0.86f));
            g.drawFittedText("CSV ready: " + lastBatchCsv.getFileName(), inner, juce::Justification::centredLeft, 2);
        }
    }

    struct BatchReleaseCounts
    {
        int ok = 0;
        int warn = 0;
        int fix = 0;
        int skip = 0;
        int fail = 0;
    };

    static BatchReleaseCounts getBatchReleaseCounts(const std::vector<BatchItemResult>& results)
    {
        BatchReleaseCounts counts;
        for (const auto& item : results)
        {
            if (item.releaseStatus == "OK")
                ++counts.ok;
            else if (item.releaseStatus == "WARN")
                ++counts.warn;
            else if (item.releaseStatus == "FIX")
                ++counts.fix;
            else if (item.releaseStatus == "SKIP")
                ++counts.skip;
            else if (item.releaseStatus == "FAIL")
                ++counts.fail;
        }
        return counts;
    }

    static juce::String makeBatchReviewStatusText(const BatchReleaseCounts& counts)
    {
        if (counts.fix > 0)
            return "FIX " + juce::String(counts.fix);
        if (counts.warn > 0)
            return "WARN " + juce::String(counts.warn);
        if (counts.fail > 0 || counts.skip > 0)
            return "CHECK";
        return "OK";
    }

    void drawBatchCountPill(juce::Graphics& g, juce::Rectangle<int> area,
                            const juce::String& label, int count, juce::Colour colour)
    {
        g.setColour(colour.withAlpha(count > 0 ? 0.20f : 0.08f));
        g.fillRoundedRectangle(area.toFloat(), 4.0f);
        g.setColour(colour.withAlpha(count > 0 ? 0.86f : 0.36f));
        g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);
        g.setFont(juce::Font(9.6f, juce::Font::bold));
        g.drawText(label + " " + juce::String(count), area, juce::Justification::centred);
    }

    int findFirstBatchReviewIndex(bool actionableOnly) const
    {
        for (int i = 0; i < static_cast<int>(lastBatchResults.size()); ++i)
        {
            const auto& item = lastBatchResults[static_cast<size_t>(i)];
            const auto actionable = item.releaseStatus == "FIX" || item.releaseStatus == "WARN"
                                 || item.releaseStatus == "FAIL" || item.releaseStatus == "SKIP";
            if (!actionableOnly || actionable)
                return i;
        }
        return -1;
    }

    void drawWaveform(juce::Graphics& g, juce::Rectangle<int> area)
    {
        seekWaveformArea = area;
        g.setColour(juce::Colour(0xff06101b));
        g.fillRoundedRectangle(area.toFloat(), 6.0f);
        g.setColour(neonCyan().withAlpha(0.36f));
        g.drawRoundedRectangle(area.toFloat(), 6.0f, 1.0f);

        auto inner = area.reduced(12, 10);
        auto titleRow = inner.removeFromTop(20);
        g.setFont(juce::Font(11.0f, juce::Font::bold));
        g.setColour(neonAmber().withAlpha(0.76f));
        g.drawText("SOURCE / REFERENCE COMPARE", titleRow, juce::Justification::centredLeft);
        g.setColour((isPlaying ? neonGreen() : line()).withAlpha(0.90f));
        g.drawText(isPlaying ? "LIVE" : "READY", titleRow, juce::Justification::centredRight);

        inner.removeFromTop(6);
        auto compareStrip = inner.removeFromTop(72);
        drawCompareStrip(g, compareStrip);
        inner.removeFromTop(10);
        auto gridArea = inner;
        seekWaveformArea = gridArea;

        if (waveformMax.empty())
        {
            g.setColour(neonAmber().withAlpha(0.82f));
            g.setFont(juce::Font(18.0f, juce::Font::bold));
            g.drawText(midiAnalysis.valid ? "LOAD WAV / AIFF TO ALIGN MASTER" : "DROP WAV / AIFF OR SUNO MIDI HERE",
                       gridArea, juce::Justification::centred);
            if (midiAnalysis.valid)
                drawMidiSongMap(g, gridArea.reduced(18, 42));
            return;
        }

        std::vector<float> masteredMin = waveformMin;
        std::vector<float> masteredMax = waveformMax;
        const auto displayedGain = juce::Decibels::decibelsToGain(getParameter(processor.parameters, ParameterIDs::outputGainDb));
        const auto loudnessLift = 1.0f + getParameter(processor.parameters, ParameterIDs::loudnessMacro) * 0.22f;
        const auto warmthSoftening = 1.0f - std::abs(getParameter(processor.parameters, ParameterIDs::warmthMacro)) * 0.08f;
        for (size_t i = 0; i < masteredMin.size(); ++i)
        {
            masteredMin[i] = juce::jlimit(-1.0f, 1.0f, masteredMin[i] * displayedGain * loudnessLift * warmthSoftening);
            masteredMax[i] = juce::jlimit(-1.0f, 1.0f, masteredMax[i] * displayedGain * loudnessLift * warmthSoftening);
        }

        auto labels = gridArea.removeFromLeft(78);
        auto sourceLabel = labels.removeFromTop((labels.getHeight() - 10) / 2);
        labels.removeFromTop(10);
        auto masterLabel = labels;
        g.setFont(juce::Font(11.0f, juce::Font::bold));
        g.setColour(neonAmber().withAlpha(0.84f));
        g.drawText("SOURCE", sourceLabel, juce::Justification::centredLeft);
        g.setColour(neonCyan().withAlpha(0.94f));
        g.drawText("MASTER", masterLabel, juce::Justification::centredLeft);

        auto sourceLane = gridArea.removeFromTop((gridArea.getHeight() - 10) / 2);
        gridArea.removeFromTop(10);
        auto masterLane = gridArea;
        drawWaveGridLane(g, sourceLane, waveformMin, waveformMax, neonAmber(), false);
        drawWaveGridLane(g, masterLane, masteredMin, masteredMax, neonCyan(), true);

        if (midiAnalysis.valid)
            drawMidiSongMap(g, masterLane.withTrimmedTop(masterLane.getHeight() - 34).reduced(8, 4));

        drawProblemMarkers(g, sourceLane.getUnion(masterLane).expanded(0, 6));

        const juce::ScopedLock lock(bufferLock);
        if (sourceLengthSamples > 0)
        {
            const auto sourceDuration = static_cast<double>(sourceLengthSamples) / sourceSampleRate;
            const auto currentSeconds = listeningReference ? referenceTransportSource.getCurrentPosition()
                                                           : transportSource.getCurrentPosition();
            const auto ratio = juce::jlimit(0.0, 1.0, currentSeconds / juce::jmax(0.001, sourceDuration));
            const auto playX = sourceLane.getX() + static_cast<float>(ratio) * sourceLane.getWidth();
            const auto playhead = juce::Rectangle<float>(playX - 1.5f,
                                                         static_cast<float>(sourceLane.getY()),
                                                         3.0f,
                                                         static_cast<float>(masterLane.getBottom() - sourceLane.getY()));
            g.setColour(neonOrange().withAlpha(0.09f));
            g.fillRect(juce::Rectangle<float>(static_cast<float>(sourceLane.getX()),
                                              static_cast<float>(sourceLane.getY()),
                                              playX - static_cast<float>(sourceLane.getX()),
                                              static_cast<float>(masterLane.getBottom() - sourceLane.getY())));
            g.setColour(listeningReference ? neonPink() : neonCyan());
            g.fillRoundedRectangle(playhead, 1.5f);
            g.fillEllipse(playX - 4.5f, static_cast<float>(sourceLane.getY()) + 4.0f, 9.0f, 9.0f);

            g.setFont(juce::Font(11.0f, juce::Font::bold));
            g.setColour(juce::Colour(0xffdbe9ff));
            g.drawText(formatSeconds(currentSeconds) + " / " + formatSeconds(sourceDuration),
                       titleRow, juce::Justification::centred);
        }
    }

    void drawCompareStrip(juce::Graphics& g, juce::Rectangle<int> area)
    {
        const auto gap = 8;
        auto cardArea = area;
        const auto cardWidth = (cardArea.getWidth() - gap * 2) / 3;
        auto source = cardArea.removeFromLeft(cardWidth);
        cardArea.removeFromLeft(gap);
        auto reference = cardArea.removeFromLeft(cardWidth);
        cardArea.removeFromLeft(gap);
        auto master = cardArea;

        drawCompareCard(g, source, "A SOURCE", loadedFile.existsAsFile() ? loadedFile.getFileNameWithoutExtension() : "No WAV loaded",
                        analysisStats.valid ? formatLufs(analysisStats.estimatedLufs) : "-- LUFS",
                        analysisStats.valid ? juce::String(analysisStats.truePeakDb, 1) + " dBTP" : "-- dBTP",
                        playingMastered || !isPlaying ? neonAmber() : neonGreen());

        drawCompareCard(g, reference, "REF TRACK", referenceFile.existsAsFile() ? referenceFile.getFileNameWithoutExtension() : "Copy WAV path + REF",
                        referenceStats.valid ? formatLufs(referenceStats.estimatedLufs) : "not loaded",
                        referenceStats.valid && analysisStats.valid ? makeReferenceDeltaSummary(analysisStats, referenceStats) : "A/B ready",
                        listeningReference ? neonPink() : neonViolet());

        const auto masterStatus = referenceMatch.valid ? juce::String(referenceMatch.matchPercent, 0) + "% match"
                                                       : makeMasterQualityVerdict(analysisStats, analysisStats.clippingSamples);
        drawCompareCard(g, master, "B MASTER", getCurrentPresetDisplayName(),
                        analysisStats.valid ? masterStatus : "analysis pending",
                        analysisStats.valid ? makeMasterCompareHint(analysisStats, levelMatchButton.getToggleState())
                                            : (levelMatchButton.getToggleState() ? "Level Match ON" : "Level Match OFF"),
                        playingMastered ? neonCyan() : neonOrange());
    }

    static juce::String makeSignedDelta(float value, const juce::String& suffix)
    {
        return (value >= 0.0f ? "+" : "") + juce::String(value, 1) + suffix;
    }

    static juce::String makeReferenceDeltaSummary(const AnalysisStats& source, const AnalysisStats& reference)
    {
        juce::StringArray deltas;
        deltas.add("LU " + makeSignedDelta(source.estimatedLufs - reference.estimatedLufs, ""));
        deltas.add("TP " + makeSignedDelta(source.truePeakDb - reference.truePeakDb, ""));
        deltas.add("W " + makeSignedDelta((source.stereoWidth - reference.stereoWidth) * 100.0f, "%"));
        return deltas.joinIntoString("  ");
    }

    static juce::String makeMasterCompareHint(const AnalysisStats& stats, bool levelMatchOn)
    {
        if (stats.truePeakDb > -1.0f)
            return "Lower ceiling for TP";
        if (stats.estimatedLufs > -12.0f)
            return "Loud: use -2 TP";
        if (stats.estimatedLufs < -18.0f)
            return "Needs lift";
        return levelMatchOn ? "Level Match ON" : "Level Match OFF";
    }

    void drawCompareCard(juce::Graphics& g, juce::Rectangle<int> area,
                         const juce::String& titleText, const juce::String& name,
                         const juce::String& metricA, const juce::String& metricB,
                         juce::Colour accent)
    {
        g.setColour(panelAlt().withAlpha(0.72f));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(accent.withAlpha(0.54f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);
        g.fillRoundedRectangle(area.withWidth(4).toFloat(), 2.0f);

        auto inner = area.reduced(10, 7);
        g.setFont(juce::Font(9.5f, juce::Font::bold));
        g.setColour(accent.withAlpha(0.88f));
        g.drawText(titleText, inner.removeFromTop(14), juce::Justification::centredLeft);

        g.setFont(juce::Font(11.2f, juce::Font::bold));
        g.setColour(juce::Colours::white.withAlpha(0.92f));
        g.drawFittedText(name, inner.removeFromTop(18), juce::Justification::centredLeft, 1);

        g.setFont(juce::Font(10.0f));
        g.setColour(juce::Colour(0xffb7d7ff));
        auto metricRow = inner.removeFromTop(18);
        g.drawText(metricA, metricRow.removeFromLeft(metricRow.getWidth() / 2), juce::Justification::centredLeft);
        g.drawText(metricB, metricRow, juce::Justification::centredRight);
    }

    void drawWaveGridLane(juce::Graphics& g, juce::Rectangle<int> area,
                          const std::vector<float>& mins, const std::vector<float>& maxes,
                          juce::Colour colour, bool masteredLane)
    {
        g.setColour(panelAlt().withAlpha(0.42f));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(line().withAlpha(0.28f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);

        if (mins.empty() || maxes.empty())
            return;

        const auto inner = area.reduced(8, 7);
        constexpr int columns = 72;
        const auto gap = 3.0f;
        const auto tileWidth = (static_cast<float>(inner.getWidth()) - gap * (columns - 1)) / columns;
        const auto centreY = static_cast<float>(inner.getCentreY());
        const auto maxTileHeight = static_cast<float>(inner.getHeight()) * 0.92f;

        for (int i = 0; i < columns; ++i)
        {
            const auto start = static_cast<size_t>(i * static_cast<int>(maxes.size()) / columns);
            const auto end = static_cast<size_t>(juce::jmax(static_cast<int>(start) + 1,
                                                           (i + 1) * static_cast<int>(maxes.size()) / columns));
            auto peak = 0.0f;
            auto density = 0.0f;
            for (size_t j = start; j < juce::jmin(end, maxes.size()); ++j)
            {
                const auto localPeak = juce::jmax(std::abs(mins[j]), std::abs(maxes[j]));
                peak = juce::jmax(peak, localPeak);
                density += localPeak;
            }
            density /= static_cast<float>(juce::jmax<size_t>(1, end - start));
            const auto energy = juce::jlimit(0.02f, 1.0f, peak * 0.78f + density * 0.38f);
            const auto height = juce::jlimit(5.0f, maxTileHeight, maxTileHeight * energy);
            const auto x = static_cast<float>(inner.getX()) + i * (tileWidth + gap);
            const auto y = centreY - height * 0.5f;
            const auto tile = juce::Rectangle<float>(x, y, tileWidth, height);

            auto tileColour = colour.interpolatedWith(masteredLane ? neonGreen() : neonCyan(), energy * 0.58f);
            if (energy > 0.88f)
                tileColour = tileColour.interpolatedWith(neonPink(), (energy - 0.88f) * 3.5f);
            g.setColour(tileColour.withAlpha(0.18f + energy * 0.70f));
            g.fillRoundedRectangle(tile, 2.0f);
        }

        g.setColour(colour.withAlpha(0.26f));
        g.drawHorizontalLine(inner.getCentreY(), static_cast<float>(inner.getX()), static_cast<float>(inner.getRight()));
    }

    void drawProblemMarkers(juce::Graphics& g, juce::Rectangle<int> area)
    {
        if (!analysisStats.valid)
            return;

        struct Marker
        {
            juce::String label;
            float xRatio = 0.0f;
            juce::Colour colour;
        };

        std::vector<Marker> markers;
        const auto peakRatio = findWaveformPeakRatio(0.18f);
        const auto focusRatio = findMidiPeakSectionRatio(peakRatio);
        if (analysisStats.truePeakDb > -1.0f || analysisStats.clippingSamples > 0)
            markers.push_back({ "PEAK", peakRatio, neonPink() });
        if (analysisStats.crestDb < 7.0f)
            markers.push_back({ "DYN", focusRatio, neonAmber() });
        if (analysisStats.tonalBalanceValid && analysisStats.mudBalance > 0.23f)
            markers.push_back({ "MUD", juce::jlimit(0.08f, 0.92f, focusRatio - 0.14f), neonOrange() });
        if (analysisStats.tonalBalanceValid && analysisStats.highBalance > 0.30f)
            markers.push_back({ "HARSH", juce::jlimit(0.08f, 0.92f, focusRatio + 0.14f), neonViolet() });
        if (analysisStats.correlation < 0.15f)
            markers.push_back({ "PHASE", juce::jlimit(0.08f, 0.92f, focusRatio + 0.28f), neonCyan() });

        if (markers.empty())
            return;

        auto markerArea = area.reduced(14, 10).removeFromTop(24);
        for (const auto& marker : markers)
        {
            const auto x = markerArea.getX() + static_cast<int>(marker.xRatio * markerArea.getWidth());
            auto tag = juce::Rectangle<int>(x - 22, markerArea.getY(), 44, 18).constrainedWithin(markerArea);
            g.setColour(marker.colour.withAlpha(0.18f));
            g.fillRoundedRectangle(tag.toFloat(), 4.0f);
            g.setColour(marker.colour.withAlpha(0.92f));
            g.drawRoundedRectangle(tag.toFloat(), 4.0f, 1.0f);
            g.setFont(juce::Font(8.8f, juce::Font::bold));
            g.drawFittedText(marker.label, tag.reduced(2, 0), juce::Justification::centred, 1);
        }
    }

    float findWaveformPeakRatio(float fallback) const
    {
        if (waveformMax.empty() || waveformMin.empty())
            return fallback;

        auto best = 0.0f;
        auto bestIndex = 0;
        const auto count = juce::jmin(waveformMax.size(), waveformMin.size());
        for (int i = 0; i < static_cast<int>(count); ++i)
        {
            const auto localPeak = juce::jmax(std::abs(waveformMin[static_cast<size_t>(i)]),
                                             std::abs(waveformMax[static_cast<size_t>(i)]));
            if (localPeak > best)
            {
                best = localPeak;
                bestIndex = i;
            }
        }

        if (count <= 1 || best <= 0.0f)
            return fallback;
        return static_cast<float>(bestIndex) / static_cast<float>(count - 1);
    }

    float findMidiPeakSectionRatio(float fallback) const
    {
        if (!midiAnalysis.valid || midiAnalysis.sections.empty())
            return fallback;

        auto bestEnergy = 0.0f;
        auto bestIndex = 0;
        for (int i = 0; i < static_cast<int>(midiAnalysis.sections.size()); ++i)
        {
            const auto energy = midiAnalysis.sections[static_cast<size_t>(i)].energy;
            if (energy > bestEnergy)
            {
                bestEnergy = energy;
                bestIndex = i;
            }
        }

        if (bestEnergy <= 0.0f)
            return fallback;
        return (static_cast<float>(bestIndex) + 0.5f) / static_cast<float>(midiAnalysis.sections.size());
    }

    void drawMidiSongMap(juce::Graphics& g, juce::Rectangle<int> area)
    {
        if (!midiAnalysis.valid || midiAnalysis.sections.empty())
            return;

        auto mapArea = area.withHeight(28);
        mapArea.setY(area.getBottom() - 32);
        g.setColour(juce::Colour(0xff050811).withAlpha(0.72f));
        g.fillRoundedRectangle(mapArea.toFloat(), 4.0f);
        g.setColour(neonViolet().withAlpha(0.50f));
        g.drawRoundedRectangle(mapArea.toFloat(), 4.0f, 1.0f);

        const auto labelWidth = 78;
        g.setFont(juce::Font(9.5f, juce::Font::bold));
        g.setColour(neonAmber().withAlpha(0.82f));
        g.drawText("SONG MAP", mapArea.removeFromLeft(labelWidth), juce::Justification::centred);

        const auto peak = juce::jmax(0.001f, midiAnalysis.peakSectionEnergy);
        const auto sectionWidth = mapArea.getWidth() / static_cast<int>(midiAnalysis.sections.size());
        for (int i = 0; i < static_cast<int>(midiAnalysis.sections.size()); ++i)
        {
            auto sectionArea = mapArea.withX(mapArea.getX() + i * sectionWidth)
                                      .withWidth(i == static_cast<int>(midiAnalysis.sections.size()) - 1
                                                     ? mapArea.getRight() - (mapArea.getX() + i * sectionWidth)
                                                     : sectionWidth)
                                      .reduced(2, 5);
            const auto energy = juce::jlimit(0.0f, 1.0f, midiAnalysis.sections[static_cast<size_t>(i)].energy / peak);
            sectionArea.removeFromTop(static_cast<int>((1.0f - energy) * sectionArea.getHeight()));
            g.setColour(neonCyan().interpolatedWith(neonGreen(), energy).withAlpha(0.35f + energy * 0.52f));
            g.fillRoundedRectangle(sectionArea.toFloat(), 2.0f);
        }
    }

    void drawWaveLane(juce::Graphics& g, juce::Rectangle<int> area,
                      const std::vector<float>& mins, const std::vector<float>& maxes,
                      juce::Colour colour)
    {
        const auto centreY = area.getCentreY();
        const auto halfHeight = area.getHeight() * 0.38f;
        const int points = static_cast<int>(maxes.size());
        juce::Path topPath;
        juce::Path bottomPath;
        juce::Path fillPath;

        for (int i = 0; i < points; ++i)
        {
            const auto x = area.getX() + static_cast<float>(i) * area.getWidth() / static_cast<float>(points - 1);
            const auto topY = centreY - maxes[static_cast<size_t>(i)] * halfHeight;
            const auto bottomY = centreY - mins[static_cast<size_t>(i)] * halfHeight;

            if (i == 0)
            {
                topPath.startNewSubPath(x, topY);
                bottomPath.startNewSubPath(x, bottomY);
                fillPath.startNewSubPath(x, topY);
            }
            else
            {
                topPath.lineTo(x, topY);
                bottomPath.lineTo(x, bottomY);
                fillPath.lineTo(x, topY);
            }
        }

        for (int i = points - 1; i >= 0; --i)
        {
            const auto x = area.getX() + static_cast<float>(i) * area.getWidth() / static_cast<float>(points - 1);
            const auto bottomY = centreY - mins[static_cast<size_t>(i)] * halfHeight;
            fillPath.lineTo(x, bottomY);
        }
        fillPath.closeSubPath();

        g.setColour(colour.withAlpha(0.14f));
        g.fillPath(fillPath);
        g.setColour(colour.withAlpha(0.24f));
        g.strokePath(topPath, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath(bottomPath, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(colour.withAlpha(0.92f));
        g.strokePath(topPath, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath(bottomPath, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawLiveWaveform(juce::Graphics& g, juce::Rectangle<int> area)
    {
        const auto liveArea = area.reduced(18, area.getHeight() / 3);
        const auto centreY = static_cast<float>(liveArea.getCentreY());

        g.setColour(line().withAlpha(0.35f));
        g.drawHorizontalLine(liveArea.getCentreY(), static_cast<float>(liveArea.getX()), static_cast<float>(liveArea.getRight()));

        if (liveWaveHistory.size() < 3)
            return;

        juce::Path livePath;
        for (size_t i = 0; i < liveWaveHistory.size(); ++i)
        {
            const auto x = liveArea.getX() + static_cast<float>(i) * liveArea.getWidth()
                                             / static_cast<float>(liveWaveHistory.size() - 1);
            const auto y = centreY - liveWaveHistory[i] * liveArea.getHeight() * 0.48f;
            if (i == 0)
                livePath.startNewSubPath(x, y);
            else
                livePath.lineTo(x, y);
        }

        const auto liveColour = listeningReference ? neonPink() : (playingMastered ? neonCyan() : neonOrange());
        g.setColour(liveColour.withAlpha(0.18f));
        g.strokePath(livePath, juce::PathStrokeType(8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(liveColour.withAlpha(isPlaying ? 0.95f : 0.35f));
        g.strokePath(livePath, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawAnalyser(juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour(juce::Colour(0xff06101b));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(neonCyan().withAlpha(0.34f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);

        area = area.reduced(12, 10);
        auto label = area.removeFromTop(18);
        g.setFont(juce::Font(10.5f, juce::Font::bold));
        g.setColour(neonAmber().withAlpha(0.72f));
        g.drawText("SPECTRUM", label, juce::Justification::centredLeft);
        area.removeFromTop(4);

        for (int i = 0; i < 8; ++i)
        {
            const auto y = area.getY() + i * area.getHeight() / 7;
            g.setColour(neonViolet().withAlpha(0.13f));
            g.drawHorizontalLine(y, static_cast<float>(area.getX()), static_cast<float>(area.getRight()));
        }

        juce::Path spectrum;
        if (!spectrumCache.empty())
        {
            for (int i = 0; i < static_cast<int>(spectrumCache.size()); ++i)
            {
                const auto x = area.getX() + static_cast<float>(i) * area.getWidth() / static_cast<float>(spectrumCache.size() - 1);
                const auto y = area.getBottom() - spectrumCache[static_cast<size_t>(i)] * area.getHeight() * 0.85f;

                if (i == 0)
                    spectrum.startNewSubPath(x, y);
                else
                    spectrum.lineTo(x, y);
            }
        }
        else
        {
            spectrum.startNewSubPath(static_cast<float>(area.getX()), static_cast<float>(area.getBottom() - 36));
            spectrum.lineTo(static_cast<float>(area.getRight()), static_cast<float>(area.getBottom() - 62));
        }

        g.setColour(neonCyan().withAlpha(0.16f));
        juce::Path filled = spectrum;
        filled.lineTo(static_cast<float>(area.getRight()), static_cast<float>(area.getBottom()));
        filled.lineTo(static_cast<float>(area.getX()), static_cast<float>(area.getBottom()));
        filled.closeSubPath();
        g.fillPath(filled);

        g.setColour(neonCyan().withAlpha(0.22f));
        g.strokePath(spectrum, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(neonCyan());
        g.strokePath(spectrum, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const std::array<const char*, 9> labels { "20", "40", "80", "200", "600", "1K", "3K", "10K", "20K" };
        g.setFont(juce::Font(13.0f, juce::Font::bold));
        for (size_t i = 0; i < labels.size(); ++i)
        {
            const auto x = area.getX() + static_cast<int>(i * area.getWidth() / (labels.size() - 1));
            g.setColour(neonAmber().withAlpha(0.82f));
            g.drawText(labels[i], x - 22, area.getBottom() - 22, 44, 18, juce::Justification::centred);
        }

    }

    void drawAnalysisPanel(juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour(juce::Colour(0xff081321));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(neonCyan().withAlpha(0.46f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);

        auto inner = area.reduced(14, 10);
        g.setFont(juce::Font(14.0f, juce::Font::bold));
        g.setColour(neonCyan());
        g.drawText("MASTER STATS", inner.removeFromTop(20), juce::Justification::centredLeft);
        inner.removeFromTop(6);

        if (!analysisStats.valid)
        {
            g.setFont(juce::Font(13.0f));
            g.setColour(juce::Colour(0xffb7d7ff));
            g.drawFittedText("Load a WAV to analyze loudness, peak, dynamics and stereo width.",
                             inner, juce::Justification::centred, 3);
            return;
        }

        const auto dashboardHeight = inner.getHeight() >= 220 ? 104 : 78;
        drawQaDashboardPanel(g, inner.removeFromTop(juce::jmin(dashboardHeight, juce::jmax(64, inner.getHeight()))));
        inner.removeFromTop(8);

        if (inner.getHeight() < 190)
        {
            drawStatLine(g, inner, "Length", formatSeconds(analysisStats.durationSeconds));
            drawStatLine(g, inner, "Stem", stemRoleLabel(loadedStemRole), loadedStemRole == StemRole::FullMix ? neonAmber() : neonGreen());
            drawStatLine(g, inner, "True Peak", juce::String(analysisStats.truePeakDb, 1) + " dBTP",
                         analysisStats.truePeakDb > -1.0f ? neonPink() : neonGreen());
            drawStatLine(g, inner, "I LUFS", juce::String(analysisStats.estimatedLufs, 1));
            if (referenceMatch.valid)
                drawStatLine(g, inner, "Match", juce::String(referenceMatch.matchPercent, 0) + "%",
                             referenceMatch.matchPercent >= 78.0f ? neonGreen() : neonAmber());
            drawStatLine(g, inner, "QA", makeMasterQualityVerdict(analysisStats, analysisStats.clippingSamples),
                         makeMasterQualityVerdict(analysisStats, analysisStats.clippingSamples).contains("ready") ? neonGreen() : neonAmber());

            inner.removeFromTop(4);
            g.setFont(juce::Font(10.5f, juce::Font::bold));
            g.setColour(exportQualitySummary.isNotEmpty() ? neonGreen().withAlpha(0.88f) : neonAmber());
            g.drawFittedText(exportQualitySummary.isNotEmpty() ? exportQualitySummary : analysisStats.summary,
                             inner, juce::Justification::centredLeft, 2);
            return;
        }

        drawStatLine(g, inner, "Length", formatSeconds(analysisStats.durationSeconds));
        drawStatLine(g, inner, "Stem", stemRoleLabel(loadedStemRole), loadedStemRole == StemRole::FullMix ? neonAmber() : neonGreen());
        drawStatLine(g, inner, "Peak", formatDb(analysisStats.peakDb), analysisStats.peakDb > -0.5f ? neonPink() : neonGreen());
        drawStatLine(g, inner, "True Peak", juce::String(analysisStats.truePeakDb, 1) + " dBTP",
                     analysisStats.truePeakDb > -1.0f ? neonPink() : neonGreen());
        drawStatLine(g, inner, "RMS", formatDb(analysisStats.rmsDb));
        drawStatLine(g, inner, "I LUFS", juce::String(analysisStats.estimatedLufs, 1));
        drawStatLine(g, inner, "Short LUFS", juce::String(analysisStats.shortTermLufs, 1));
        drawStatLine(g, inner, "LRA", juce::String(analysisStats.loudnessRangeDb, 1) + " LU");
        drawStatLine(g, inner, "Crest", juce::String(analysisStats.crestDb, 1) + " dB",
                     analysisStats.crestDb < 7.0f ? neonPink() : neonAmber());
        drawStatLine(g, inner, "Stereo", juce::String(analysisStats.stereoWidth * 100.0f, 0) + "%");
        drawStatLine(g, inner, "Phase", juce::String(analysisStats.correlation, 2),
                     analysisStats.correlation < 0.15f ? neonPink() : neonGreen());
        const auto lowEndSummary = makeLowEndCheckSummary(analysisStats);
        drawStatLine(g, inner, "Low-End", lowEndSummary.fromFirstOccurrenceOf(": ", false, false),
                     lowEndSummary.contains("controlled") ? neonGreen() : neonAmber());
        const auto qaVerdict = makeMasterQualityVerdict(analysisStats, analysisStats.clippingSamples);
        drawStatLine(g, inner, "QA", qaVerdict, qaVerdict.contains("ready") ? neonGreen() : neonAmber());
        if (referenceMatch.valid)
            drawStatLine(g, inner, "Match", juce::String(referenceMatch.matchPercent, 0) + "%",
                         referenceMatch.matchPercent >= 78.0f ? neonGreen() : neonAmber());
        drawStatLine(g, inner, "Gain Reduce", juce::String(processor.getGainReductionDb(), 1) + " dB",
                     processor.getGainReductionDb() < -6.0f ? neonPink() : neonGreen());

        inner.removeFromTop(6);
        if (inner.getHeight() > 82)
            drawReleaseCheckPanel(g, inner.removeFromTop(juce::jmin(126, inner.getHeight())));
        else
        {
            g.setFont(juce::Font(11.5f, juce::Font::bold));
            g.setColour(neonAmber());
            g.drawFittedText(makeReleaseReadinessLabel(analysisStats, analysisStats.clippingSamples),
                             inner.removeFromTop(24), juce::Justification::centredLeft, 1);
        }

        if (exportQualitySummary.isNotEmpty() && inner.getHeight() > 24)
        {
            inner.removeFromTop(4);
            g.setFont(juce::Font(10.5f, juce::Font::bold));
            g.setColour(neonGreen().withAlpha(0.88f));
            g.drawFittedText(exportQualitySummary, inner, juce::Justification::centredLeft, 2);
        }
    }

    struct QaChip
    {
        juce::String label;
        juce::String value;
        ReleaseCheck::Status status = ReleaseCheck::Status::Pass;
    };

    void drawQaDashboardPanel(juce::Graphics& g, juce::Rectangle<int> area)
    {
        if (area.getHeight() < 58)
            return;

        g.setColour(juce::Colour(0xff06101b).withAlpha(0.80f));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(neonCyan().withAlpha(0.26f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);

        auto inner = area.reduced(8, 6);
        auto header = inner.removeFromTop(16);
        g.setFont(juce::Font(10.8f, juce::Font::bold));
        g.setColour(neonCyan());
        g.drawText("QA DASHBOARD", header, juce::Justification::centredLeft);
        g.setColour(makeOverallQaColour(analysisStats, analysisStats.clippingSamples));
        g.drawText(makeReleaseStatusCode(analysisStats, analysisStats.clippingSamples), header, juce::Justification::centredRight);

        inner.removeFromTop(5);
        const auto chipGap = 6;
        const auto chipHeight = juce::jmax(22, (inner.getHeight() - chipGap) / 2);
        const auto chipWidth = (inner.getWidth() - chipGap) / 2;

        std::array<QaChip, 4> chips {
            makeLoudnessChip(analysisStats),
            makeTruePeakChip(analysisStats, analysisStats.clippingSamples),
            makeDynamicsChip(analysisStats),
            makePhaseChip(analysisStats)
        };

        for (int i = 0; i < static_cast<int>(chips.size()); ++i)
        {
            const auto col = i % 2;
            const auto row = i / 2;
            auto chipArea = juce::Rectangle<int>(inner.getX() + col * (chipWidth + chipGap),
                                                 inner.getY() + row * (chipHeight + chipGap),
                                                 chipWidth,
                                                 chipHeight);
            drawQaChip(g, chipArea, chips[static_cast<size_t>(i)]);
        }
    }

    static QaChip makeLoudnessChip(const AnalysisStats& stats)
    {
        const auto status = stats.estimatedLufs > -8.0f || stats.estimatedLufs < -20.0f
            ? ReleaseCheck::Status::Fail
            : ((stats.estimatedLufs > -10.0f || stats.estimatedLufs < -18.0f)
                   ? ReleaseCheck::Status::Warn
                   : ReleaseCheck::Status::Pass);
        return { "LOUDNESS", juce::String(stats.estimatedLufs, 1) + " LUFS", status };
    }

    static QaChip makeTruePeakChip(const AnalysisStats& stats, int64_t clippedSamples)
    {
        const auto clips = clippedSamples + stats.clippingSamples;
        const auto status = clips > 0 || stats.truePeakDb > -0.3f
            ? ReleaseCheck::Status::Fail
            : (stats.truePeakDb > -1.0f ? ReleaseCheck::Status::Warn : ReleaseCheck::Status::Pass);
        return { "TRUE PEAK", juce::String(stats.truePeakDb, 1) + " dBTP", status };
    }

    static QaChip makeDynamicsChip(const AnalysisStats& stats)
    {
        const auto status = stats.crestDb < 6.0f
            ? ReleaseCheck::Status::Fail
            : (stats.crestDb < 8.0f ? ReleaseCheck::Status::Warn : ReleaseCheck::Status::Pass);
        return { "DYNAMICS", juce::String(stats.crestDb, 1) + " crest", status };
    }

    static QaChip makePhaseChip(const AnalysisStats& stats)
    {
        const auto status = stats.correlation < 0.05f
            ? ReleaseCheck::Status::Fail
            : (stats.correlation < 0.15f ? ReleaseCheck::Status::Warn : ReleaseCheck::Status::Pass);
        return { "PHASE", juce::String(stats.correlation, 2), status };
    }

    static juce::Colour getQaStatusColour(ReleaseCheck::Status status)
    {
        return status == ReleaseCheck::Status::Pass ? neonGreen()
             : status == ReleaseCheck::Status::Warn ? neonAmber()
                                                    : neonPink();
    }

    static juce::String getQaStatusTag(ReleaseCheck::Status status)
    {
        return status == ReleaseCheck::Status::Pass ? "OK"
             : status == ReleaseCheck::Status::Warn ? "WARN"
                                                    : "FIX";
    }

    static juce::Colour makeOverallQaColour(const AnalysisStats& stats, int64_t clippedSamples)
    {
        const auto status = makeReleaseStatusCode(stats, clippedSamples);
        if (status == "FIX")
            return neonPink();
        if (status == "WARN")
            return neonAmber();
        return neonGreen();
    }

    void drawQaChip(juce::Graphics& g, juce::Rectangle<int> area, const QaChip& chip)
    {
        const auto colour = getQaStatusColour(chip.status);
        g.setColour(colour.withAlpha(0.14f));
        g.fillRoundedRectangle(area.toFloat(), 4.0f);
        g.setColour(colour.withAlpha(0.72f));
        g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);

        auto inner = area.reduced(7, 4);
        g.setFont(juce::Font(8.5f, juce::Font::bold));
        g.setColour(colour);
        g.drawText(getQaStatusTag(chip.status), inner.removeFromRight(32), juce::Justification::centredRight);
        g.setColour(juce::Colour(0xff8aa5c8));
        g.drawFittedText(chip.label, inner.removeFromTop(11), juce::Justification::centredLeft, 1);
        g.setFont(juce::Font(10.4f, juce::Font::bold));
        g.setColour(juce::Colours::white.withAlpha(0.92f));
        g.drawFittedText(chip.value, inner, juce::Justification::centredLeft, 1);
    }

    void drawReleaseCheckPanel(juce::Graphics& g, juce::Rectangle<int> area)
    {
        const auto checks = makeReleaseChecks(analysisStats, analysisStats.clippingSamples);
        if (checks.empty())
            return;

        g.setColour(juce::Colour(0xff06101b).withAlpha(0.72f));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(neonCyan().withAlpha(0.25f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);

        auto inner = area.reduced(8, 6);
        auto header = inner.removeFromTop(18);
        g.setFont(juce::Font(11.5f, juce::Font::bold));
        g.setColour(neonCyan());
        g.drawText("RELEASE CHECK", header.removeFromLeft(104), juce::Justification::centredLeft);

        const auto readiness = makeReleaseReadinessLabel(analysisStats, analysisStats.clippingSamples);
        const auto badgeColour = readiness.contains("FIX") ? neonPink() : (readiness.contains("WARN") ? neonAmber() : neonGreen());
        g.setColour(badgeColour.withAlpha(0.18f));
        g.fillRoundedRectangle(header.toFloat(), 4.0f);
        g.setColour(badgeColour);
        g.drawRoundedRectangle(header.toFloat(), 4.0f, 1.0f);
        g.drawFittedText(readiness, header.reduced(4, 0), juce::Justification::centred, 1);

        inner.removeFromTop(4);
        constexpr int rowHeight = 16;
        const auto maxRows = juce::jmin(static_cast<int>(checks.size()), juce::jmax(1, inner.getHeight() / rowHeight));
        for (int i = 0; i < maxRows; ++i)
        {
            auto row = inner.removeFromTop(rowHeight);
            const auto& check = checks[static_cast<size_t>(i)];
            const auto colour = check.status == ReleaseCheck::Status::Pass ? neonGreen()
                              : check.status == ReleaseCheck::Status::Warn ? neonAmber()
                                                                           : neonPink();
            const auto tag = check.status == ReleaseCheck::Status::Pass ? "OK"
                           : check.status == ReleaseCheck::Status::Warn ? "WARN"
                                                                        : "FIX";

            auto statusBox = row.removeFromLeft(34).reduced(0, 2);
            g.setColour(colour.withAlpha(0.16f));
            g.fillRoundedRectangle(statusBox.toFloat(), 3.0f);
            g.setColour(colour);
            g.drawRoundedRectangle(statusBox.toFloat(), 3.0f, 1.0f);
            g.setFont(juce::Font(8.5f, juce::Font::bold));
            g.drawFittedText(tag, statusBox, juce::Justification::centred, 1);

            row.removeFromLeft(5);
            g.setFont(juce::Font(10.5f, juce::Font::bold));
            g.setColour(juce::Colour(0xffb7d7ff));
            g.drawText(check.label, row.removeFromLeft(68), juce::Justification::centredLeft);
            g.setColour(colour);
            g.drawFittedText(check.value, row, juce::Justification::centredRight, 1);
        }
    }

    void drawStatLine(juce::Graphics& g, juce::Rectangle<int>& area,
                      const juce::String& label,
                      const juce::String& value,
                      juce::Colour valueColour = juce::Colours::white)
    {
        auto row = area.removeFromTop(16);
        g.setFont(juce::Font(11.5f));
        g.setColour(juce::Colour(0xff8aa5c8));
        g.drawText(label, row.removeFromLeft(110), juce::Justification::centredLeft);
        g.setFont(juce::Font(11.5f, juce::Font::bold));
        g.setColour(valueColour);
        g.drawText(value, row, juce::Justification::centredRight);
    }

    void drawControlPanel(juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour(panelAlt().withAlpha(0.84f));
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(neonOrange().withAlpha(0.30f));
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);

        drawControlModuleLabels(g, area.reduced(12, 7));

        g.setFont(juce::Font(12.0f, juce::Font::plain));
        g.setColour(juce::Colours::white.withAlpha(0.92f));

        for (const auto& entry : sliderLabels)
            g.drawText(entry.first, entry.second, juce::Justification::centred);

    }

    void drawControlModuleLabels(juce::Graphics& g, juce::Rectangle<int> area)
    {
        const std::array<juce::String, 6> names { "GAIN", "TONE", "STEREO", "DYNAMICS", "COLOR", "CLEAN" };
        const auto width = area.getWidth() / static_cast<int>(names.size());
        g.setFont(juce::Font(10.0f, juce::Font::bold));
        for (int i = 0; i < static_cast<int>(names.size()); ++i)
        {
            auto moduleArea = area.withX(area.getX() + i * width).withWidth(i == static_cast<int>(names.size()) - 1
                                                                               ? area.getRight() - (area.getX() + i * width)
                                                                               : width);
            moduleArea = moduleArea.reduced(3, 4);
            const auto accent = i == 3 ? neonGreen() : (i == 5 ? neonViolet() : neonCyan());
            g.setColour(juce::Colour(0xff06101b).withAlpha(0.38f));
            g.fillRoundedRectangle(moduleArea.toFloat(), 5.0f);
            g.setColour(accent.withAlpha(0.22f));
            g.drawRoundedRectangle(moduleArea.toFloat(), 5.0f, 1.0f);
            g.fillRoundedRectangle(moduleArea.withHeight(3).toFloat(), 2.0f);

            auto titleArea = moduleArea.removeFromTop(16);
            g.setColour(accent.withAlpha(0.72f));
            g.drawText(names[static_cast<size_t>(i)], titleArea, juce::Justification::centred);
        }
    }

    void drawDropHint(juce::Graphics& g)
    {
        if (readerSource != nullptr)
            return;

        g.setColour(neonCyan().withAlpha(0.12f));
        g.drawRoundedRectangle(getLocalBounds().reduced(12).toFloat(), 8.0f, 2.0f);
    }

    void timerCallback() override
    {
        updateLiveWaveformHistory();

        if (autoAbButton.getToggleState() && isPlaying)
        {
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (lastAutoAbSwitchMs <= 0.0)
                lastAutoAbSwitchMs = now;

            if (now - lastAutoAbSwitchMs > 5000.0)
            {
                setMonitoringMode(!playingMastered);
                lastAutoAbSwitchMs = now;
            }
        }
        else
        {
            lastAutoAbSwitchMs = 0.0;
        }

        if (!isPlaying)
            playButton.setButtonText("PLAY");

        repaint();
    }

    void updateLiveWaveformHistory()
    {
        constexpr size_t maxHistory = 220;
        auto nextValue = 0.0f;

        if (isPlaying && !waveformMax.empty() && sourceLengthSamples > 0 && sourceSampleRate > 0.0)
        {
            double currentSeconds = 0.0;
            {
                const juce::ScopedLock lock(bufferLock);
                currentSeconds = listeningReference ? referenceTransportSource.getCurrentPosition()
                                                    : transportSource.getCurrentPosition();
            }

            const auto sourceDuration = static_cast<double>(sourceLengthSamples) / sourceSampleRate;
            const auto ratio = juce::jlimit(0.0, 1.0, currentSeconds / juce::jmax(0.001, sourceDuration));
            const auto index = static_cast<size_t>(juce::jlimit(0,
                                                                static_cast<int>(waveformMax.size()) - 1,
                                                                static_cast<int>(ratio * static_cast<double>(waveformMax.size() - 1))));
            const auto localAmplitude = juce::jlimit(0.03f, 1.0f,
                                                     juce::jmax(std::abs(waveformMin[index]), std::abs(waveformMax[index])));
            const auto meterLift = juce::jlimit(0.18f, 1.0f, processor.getOutputPeakLevel() * 1.35f);
            liveWavePhase += 0.42 + static_cast<double>(localAmplitude) * 0.24;
            nextValue = static_cast<float>(std::sin(liveWavePhase) * localAmplitude * meterLift);
            nextValue += static_cast<float>(std::sin(liveWavePhase * 2.17) * localAmplitude * 0.18f);
            nextValue = juce::jlimit(-1.0f, 1.0f, nextValue);
        }
        else if (!liveWaveHistory.empty())
        {
            nextValue = liveWaveHistory.back() * 0.88f;
        }

        liveWaveHistory.push_back(nextValue);
        if (liveWaveHistory.size() > maxHistory)
            liveWaveHistory.erase(liveWaveHistory.begin(), liveWaveHistory.begin() + static_cast<std::ptrdiff_t>(liveWaveHistory.size() - maxHistory));
    }

    void logMessage(const juce::String& message)
    {
        const auto logFile = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                 .getChildFile("SoraSleep")
                                 .getChildFile("standalone.log");
        logFile.getParentDirectory().createDirectory();
        logFile.appendText(juce::Time::getCurrentTime().toString(true, true, true, true)
                           + " | " + message + "\n", false, false, "\n");
    }

    NeonLookAndFeel lookAndFeel;
    SoraSleepMasterAudioProcessor processor;
    juce::AudioFormatManager formatManager;
    juce::TimeSliceThread readAheadThread { "SoraSleep audio read ahead" };
    juce::CriticalSection bufferLock;
    juce::AudioTransportSource transportSource;
    juce::AudioTransportSource referenceTransportSource;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    std::unique_ptr<juce::AudioFormatReaderSource> referenceReaderSource;
    juce::AudioBuffer<float> outputScratch;
    juce::AudioBuffer<float> rawScratch;
    juce::File loadedFile;
    juce::File lastBatchCsv;
    double sourceSampleRate = 44100.0;
    double deviceSampleRate = 44100.0;
    int64_t sourceLengthSamples = 0;
    int sourceNumChannels = 0;
    StemRole loadedStemRole = StemRole::FullMix;
    bool isPlaying = false;
    bool batchInProgress = false;
    bool restoringSnapshot = false;
    bool suppressFactoryPresetLoad = false;
    bool playingMastered = true;
    bool listeningReference = false;
    bool isSeekingWithMouse = false;
    double currentSeekRatio = 0.0;
    double lastAutoAbSwitchMs = 0.0;
    double liveWavePhase = 0.0;
    int activeSnapshotSlot = -1;
    float levelMatchGain = 1.0f;
    juce::String chainNote;
    std::array<float, 2> highPassPreviousInput { 0.0f, 0.0f };
    std::array<float, 2> highPassPreviousOutput { 0.0f, 0.0f };
    std::array<float, 2> lowPassPreviousOutput { 0.0f, 0.0f };
    std::vector<BatchItemResult> lastBatchResults;

    juce::Label title;
    juce::Label fileInfo;
    juce::TextButton loadButton;
    juce::TextButton playButton;
    juce::TextButton loopButton;
    juce::TextButton exportButton;
    juce::TextButton batchButton;
    juce::TextButton presetButton;
    juce::TextButton autoSongButton;
    juce::TextButton autoBatchButton;
    juce::TextButton batchReviewButton;
    juce::TextButton autoMasterButton;
    juce::TextButton referenceButton;
    juce::TextButton donateButton;
    juce::TextButton rawButton;
    juce::TextButton masteredButton;
    juce::TextButton deltaButton;
    juce::TextButton autoAbButton;
    juce::TextButton levelMatchButton;
    juce::TextButton undoButton;
    juce::TextButton snapshotButton;
    juce::TextButton lowCutButton;
    juce::TextButton hiCutButton;
    juce::TextButton maximizerButton;
    juce::TextButton stereoButton;
    juce::TextButton bassButton;
    juce::TextButton midButton;
    juce::TextButton highButton;
    juce::ComboBox genreBox;
    juce::ComboBox intensityBox;
    juce::ComboBox stemRoleBox;
    juce::ComboBox exportDepthBox;
    juce::Slider inputSlider;
    juce::Slider outputSlider;
    juce::Slider toneSlider;
    juce::Slider punchSlider;
    juce::Slider warmthSlider;
    juce::Slider widthSlider;
    juce::Slider loudnessSlider;
    juce::Slider fadeInSlider;
    juce::Slider fadeOutSlider;
    juce::Slider tapeHissSlider;
    juce::Slider bassDetailSlider;
    juce::Slider mudSlider;
    juce::Slider midDetailSlider;
    juce::Slider trebleSlider;
    juce::Slider monoLowSlider;
    juce::Slider monoHighSlider;
    juce::Slider analogLifeSlider;
    juce::Slider deChirpSlider;
    juce::Slider deEsserSlider;
    juce::Slider oddExciterSlider;
    juce::Slider evenExciterSlider;
    juce::Slider glueSlider;
    juce::Slider multibandSlider;
    juce::Slider limiterDriveSlider;
    juce::Slider ceilingSlider;

    std::vector<std::pair<juce::String, juce::Rectangle<int>>> sliderLabels;
    std::vector<float> waveformMin;
    std::vector<float> waveformMax;
    std::vector<float> spectrumCache;
    std::vector<float> liveWaveHistory;
    juce::Rectangle<int> seekWaveformArea;
    AnalysisStats analysisStats;
    MidiAnalysis midiAnalysis;
    SectionMasteringState sectionMastering;
    ReferenceMatchState referenceMatch;
    std::array<MasterSnapshot, 4> snapshots {};
    MasterSnapshot undoSnapshot;
    juce::File referenceFile;
    AnalysisStats referenceStats;
    juce::String referenceSummary;
    juce::String stemProfileSummary;
    juce::String exportQualitySummary;

    std::unique_ptr<SliderAttachment> inputAttachment;
    std::unique_ptr<SliderAttachment> outputAttachment;
    std::unique_ptr<SliderAttachment> toneAttachment;
    std::unique_ptr<SliderAttachment> punchAttachment;
    std::unique_ptr<SliderAttachment> warmthAttachment;
    std::unique_ptr<SliderAttachment> widthAttachment;
    std::unique_ptr<SliderAttachment> loudnessAttachment;
    std::unique_ptr<ComboBoxAttachment> genreAttachment;
    std::unique_ptr<ComboBoxAttachment> intensityAttachment;
    std::unique_ptr<ButtonAttachment> lowCutAttachment;
    std::unique_ptr<ButtonAttachment> highCutAttachment;
    std::unique_ptr<SliderAttachment> tapeHissAttachment;
    std::unique_ptr<SliderAttachment> bassDetailAttachment;
    std::unique_ptr<SliderAttachment> mudAttachment;
    std::unique_ptr<SliderAttachment> midDetailAttachment;
    std::unique_ptr<SliderAttachment> trebleAttachment;
    std::unique_ptr<SliderAttachment> monoLowAttachment;
    std::unique_ptr<SliderAttachment> monoHighAttachment;
    std::unique_ptr<SliderAttachment> analogLifeAttachment;
    std::unique_ptr<SliderAttachment> deChirpAttachment;
    std::unique_ptr<SliderAttachment> deEsserAttachment;
    std::unique_ptr<SliderAttachment> oddExciterAttachment;
    std::unique_ptr<SliderAttachment> evenExciterAttachment;
    std::unique_ptr<SliderAttachment> glueAttachment;
    std::unique_ptr<SliderAttachment> multibandAttachment;
    std::unique_ptr<ButtonAttachment> maximizerAttachment;
    std::unique_ptr<SliderAttachment> limiterDriveAttachment;
    std::unique_ptr<SliderAttachment> ceilingAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StandaloneMasteringComponent)
};

class StandaloneHostWindow : public juce::DocumentWindow
{
public:
    StandaloneHostWindow(juce::String name, juce::JUCEApplication& app)
        : juce::DocumentWindow(name, bg(), juce::DocumentWindow::allButtons),
          application(app)
    {
        setUsingNativeTitleBar(true);
        setResizable(true, true);
        auto* component = new StandaloneMasteringComponent();
        masteringComponent = component;
        setContentOwned(component, true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }

    void openFile(const juce::File& file)
    {
        if (masteringComponent != nullptr)
            masteringComponent->openFileFromCommandLine(file);
    }

    void closeButtonPressed() override
    {
        application.systemRequestedQuit();
    }

private:
    juce::JUCEApplication& application;
    StandaloneMasteringComponent* masteringComponent = nullptr;
};

class SoraSleepMasterStandaloneApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "SoraSleep Master Standalone"; }
    const juce::String getApplicationVersion() override { return PluginInfo::pluginVersion; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String& commandLine) override
    {
        mainWindow = std::make_unique<StandaloneHostWindow>(getApplicationName(), *this);

        const auto trimmed = commandLine.trim();
        if (trimmed.isNotEmpty())
        {
            auto file = juce::File(trimmed.unquoted());
            if (!file.existsAsFile())
            {
                auto tokens = juce::StringArray::fromTokens(trimmed, true);
                if (!tokens.isEmpty())
                    file = juce::File(tokens.joinIntoString(" ").unquoted());
            }

            mainWindow->openFile(file);
        }
    }

    void shutdown() override
    {
        mainWindow = nullptr;
    }

private:
    std::unique_ptr<StandaloneHostWindow> mainWindow;
};

START_JUCE_APPLICATION(SoraSleepMasterStandaloneApplication)
