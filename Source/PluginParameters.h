#pragma once

#include <JuceHeader.h>

namespace PluginInfo
{
    inline constexpr auto pluginName = "SoraSleep Master";
    inline constexpr auto manufacturerName = "SoraSleep";
    inline constexpr auto pluginVersion = "1.0.0";
    inline constexpr int presetSchemaVersion = 3;
}

namespace ParameterIDs
{
    // Global parameters
    inline constexpr auto bypass = "bypass";
    inline constexpr auto inputGainDb = "inputGainDb";
    inline constexpr auto outputGainDb = "outputGainDb";
    inline constexpr auto processingEnabled = "processingEnabled";
    inline constexpr auto selectedGenre = "selectedGenre";
    inline constexpr auto intensityMode = "intensityMode";
    inline constexpr auto toneMacro = "toneMacro";
    inline constexpr auto punchMacro = "punchMacro";
    inline constexpr auto warmthMacro = "warmthMacro";
    inline constexpr auto widthMacro = "widthMacro";
    inline constexpr auto loudnessMacro = "loudnessMacro";
    inline constexpr auto lowCutEnabled = "lowCutEnabled";
    inline constexpr auto highCutEnabled = "highCutEnabled";
    inline constexpr auto bassTrim = "bassTrim";
    inline constexpr auto mudTrim = "mudTrim";
    inline constexpr auto midTrim = "midTrim";
    inline constexpr auto trebleTrim = "trebleTrim";
    inline constexpr auto monoLow = "monoLow";
    inline constexpr auto monoHigh = "monoHigh";
    inline constexpr auto analogLife = "analogLife";
    inline constexpr auto deChirp = "deChirp";
    inline constexpr auto deEsser = "deEsser";
    inline constexpr auto oddExciter = "oddExciter";
    inline constexpr auto evenExciter = "evenExciter";
    inline constexpr auto tapeHiss = "tapeHiss";
    inline constexpr auto glueAmount = "glueAmount";
    inline constexpr auto multibandTightness = "multibandTightness";
    inline constexpr auto maximizerEnabled = "maximizerEnabled";
    inline constexpr auto limiterDrive = "limiterDrive";
    inline constexpr auto limiterCeilingDb = "limiterCeilingDb";

    // Comparison parameters
    inline constexpr auto comparisonMode = "comparisonMode";
    inline constexpr auto levelMatchEnabled = "levelMatchEnabled";
    inline constexpr auto deltaEnabled = "deltaEnabled";
    inline constexpr auto autoSwitchEnabled = "autoSwitchEnabled";
    inline constexpr auto autoSwitchSeconds = "autoSwitchSeconds";

    // Workflow parameters
    inline constexpr auto analysisState = "analysisState";
    inline constexpr auto previewEnabled = "previewEnabled";

    inline const juce::StringArray genreIds = { "deepNightDriving", "noir", "edmChillout", "rnbLatin", "phonk" };
    inline const juce::StringArray genreLabels = { "Deep Night Driving", "Noir", "EDM Chillout", "R&B Latin", "Phonk" };

    inline const juce::StringArray intensityModeIds = { "safe", "balanced", "aggressive" };
    inline const juce::StringArray intensityModeLabels = { "Safe", "Balanced", "Aggressive" };

    inline const juce::StringArray comparisonModeLabels = { "Original", "Mastered" };
    inline const juce::StringArray analysisStateLabels = { "Idle", "Analyzing", "Complete" };

    inline const juce::StringArray allParameterIds = {
        bypass,
        inputGainDb,
        outputGainDb,
        processingEnabled,
        selectedGenre,
        intensityMode,
        toneMacro,
        punchMacro,
        warmthMacro,
        widthMacro,
        loudnessMacro,
        lowCutEnabled,
        highCutEnabled,
        bassTrim,
        mudTrim,
        midTrim,
        trebleTrim,
        monoLow,
        monoHigh,
        analogLife,
        deChirp,
        deEsser,
        oddExciter,
        evenExciter,
        tapeHiss,
        glueAmount,
        multibandTightness,
        maximizerEnabled,
        limiterDrive,
        limiterCeilingDb,
        comparisonMode,
        levelMatchEnabled,
        deltaEnabled,
        autoSwitchEnabled,
        autoSwitchSeconds,
        analysisState,
        previewEnabled
    };

    struct ParameterMetadata
    {
        juce::String id;
        juce::String name;
        float defaultValue;
        float minValue;
        float maxValue;
        float smoothingMs;
        bool isBoolean;
        bool isChoice;
        juce::StringArray choiceLabels;
    };

    inline const std::vector<ParameterMetadata>& getParameterMetaData()
    {
        static const std::vector<ParameterMetadata> metadata = {
            { bypass, "Bypass", 0.0f, 0.0f, 1.0f, 0.0f, true, false, {} },
            { inputGainDb, "Input Gain", 0.0f, -12.0f, 12.0f, 100.0f, false, false, {} },
            { outputGainDb, "Output Gain", 0.0f, -12.0f, 12.0f, 100.0f, false, false, {} },
            { processingEnabled, "Processing Enabled", 1.0f, 0.0f, 1.0f, 0.0f, true, false, {} },
            { selectedGenre, "Selected Genre", 0.0f, 0.0f, 4.0f, 0.0f, false, true, genreLabels },
            { intensityMode, "Intensity Mode", 1.0f, 0.0f, 2.0f, 0.0f, false, true, intensityModeLabels },
            { toneMacro, "Tone Macro", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { punchMacro, "Punch Macro", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { warmthMacro, "Warmth Macro", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { widthMacro, "Width Macro", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { loudnessMacro, "Loudness Macro", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { lowCutEnabled, "Low Cut", 0.0f, 0.0f, 1.0f, 0.0f, true, false, {} },
            { highCutEnabled, "High Cut", 0.0f, 0.0f, 1.0f, 0.0f, true, false, {} },
            { bassTrim, "Bass", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { mudTrim, "Mud", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { midTrim, "Mid", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { trebleTrim, "Treble", 0.0f, -1.0f, 1.0f, 100.0f, false, false, {} },
            { monoLow, "Mono Low", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { monoHigh, "Mono High", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { analogLife, "Analog Life", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { deChirp, "De-Chirp", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { deEsser, "De-Esser", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { oddExciter, "Odd Exciter", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { evenExciter, "Even Exciter", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { tapeHiss, "Tape Hiss", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { glueAmount, "Glue", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { multibandTightness, "MB Tight", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { maximizerEnabled, "Maximizer", 0.0f, 0.0f, 1.0f, 0.0f, true, false, {} },
            { limiterDrive, "Max Drive", 0.0f, 0.0f, 1.0f, 100.0f, false, false, {} },
            { limiterCeilingDb, "Ceiling", -1.0f, -3.0f, -0.1f, 100.0f, false, false, {} },
            { comparisonMode, "Comparison Mode", 0.0f, 0.0f, 1.0f, 0.0f, false, true, comparisonModeLabels },
            { levelMatchEnabled, "Level Match", 1.0f, 0.0f, 1.0f, 0.0f, true, false, {} },
            { deltaEnabled, "Delta Enabled", 0.0f, 0.0f, 1.0f, 0.0f, true, false, {} },
            { autoSwitchEnabled, "Auto Switch", 0.0f, 0.0f, 1.0f, 0.0f, true, false, {} },
            { autoSwitchSeconds, "Auto Switch Seconds", 5.0f, 0.0f, 30.0f, 20.0f, false, false, {} },
            { analysisState, "Analysis State", 0.0f, 0.0f, 2.0f, 0.0f, false, true, analysisStateLabels },
            { previewEnabled, "Preview Enabled", 0.0f, 0.0f, 1.0f, 0.0f, true, false, {} }
        };
        return metadata;
    }

    inline const ParameterMetadata* getParameterMetadata(const juce::String& id)
    {
        for (const auto& metadata : getParameterMetaData())
        {
            if (metadata.id == id)
                return &metadata;
        }
        return nullptr;
    }

    inline bool isBooleanId(const juce::String& id)
    {
        const auto* metadata = getParameterMetadata(id);
        return metadata != nullptr && metadata->isBoolean;
    }

    inline bool isChoiceId(const juce::String& id)
    {
        const auto* metadata = getParameterMetadata(id);
        return metadata != nullptr && metadata->isChoice;
    }

    inline juce::NormalisableRange<float> getParameterRange(const juce::String& id)
    {
        if (auto* metadata = getParameterMetadata(id))
            return { metadata->minValue, metadata->maxValue };
        return { 0.0f, 1.0f };
    }

    inline float getDefaultValue(const juce::String& id)
    {
        if (auto* metadata = getParameterMetadata(id))
            return metadata->defaultValue;
        return 0.0f;
    }

    inline juce::StringArray getChoiceLabels(const juce::String& id)
    {
        if (auto* metadata = getParameterMetadata(id))
            return metadata->choiceLabels;
        return {};
    }

    inline int getGenreIndex(const juce::String& genreId)
    {
        return genreIds.indexOf(genreId);
    }

    inline int getIntensityModeIndex(const juce::String& modeId)
    {
        return intensityModeIds.indexOf(modeId);
    }

    inline juce::StringArray getGenreIds()
    {
        return genreIds;
    }

    inline juce::StringArray getGenreLabels()
    {
        return genreLabels;
    }

    inline juce::StringArray getIntensityModeIds()
    {
        return intensityModeIds;
    }

    inline juce::StringArray getIntensityModeLabels()
    {
        return intensityModeLabels;
    }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;
        for (const auto& metadata : getParameterMetaData())
        {
            if (metadata.isChoice)
            {
                auto choice = std::make_unique<juce::AudioParameterChoice>(
                    metadata.id,
                    metadata.name,
                    metadata.choiceLabels,
                    static_cast<int>(metadata.defaultValue));
                layout.add(std::move(choice));
            }
            else if (metadata.isBoolean)
            {
                layout.add(std::make_unique<juce::AudioParameterBool>(metadata.id, metadata.name, metadata.defaultValue > 0.5f));
            }
            else
            {
                layout.add(std::make_unique<juce::AudioParameterFloat>(
                    metadata.id,
                    metadata.name,
                    juce::NormalisableRange<float>(metadata.minValue, metadata.maxValue),
                    metadata.defaultValue));
            }
        }
        return layout;
    }
}

namespace StatePropertyIDs
{
    inline constexpr auto pluginVersion = "pluginVersion";
    inline constexpr auto presetSchemaVersion = "presetSchemaVersion";
    inline constexpr auto currentPresetId = "currentPresetId";
    inline constexpr auto presetId = "presetId";
    inline constexpr auto presetName = "presetName";
    inline constexpr auto presetFileName = "presetFileName";
    inline constexpr auto genreId = "genreId";
    inline constexpr auto intensityModeId = "intensityModeId";
}
