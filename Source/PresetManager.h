#pragma once

#include <JuceHeader.h>
#include "PluginParameters.h"

class PresetManager
{
public:
    struct Preset
    {
        juce::String presetId;
        juce::String presetName;
        bool isFactory = false;
        juce::String genre;
        juce::String intensityMode;
        std::map<juce::String, juce::var> values;
    };

    explicit PresetManager(juce::AudioProcessorValueTreeState& state);

    bool restoreState(const juce::ValueTree& stateTree);
    void initializeState();
    bool loadPreset(const juce::String& presetId);
    bool saveUserPreset(const juce::String& presetName, juce::String& outPresetId);
    bool renameUserPreset(const juce::String& presetId, const juce::String& newName);
    bool deleteUserPreset(const juce::String& presetId);
    bool nextPreset();
    bool previousPreset();

    juce::String getCurrentPresetId() const;
    juce::String getCurrentPresetName() const;
    juce::StringArray getAvailablePresetIds() const;
    juce::StringArray getAvailablePresetNames() const;
    bool isUserPreset(const juce::String& presetId) const;
    bool isFactoryPreset(const juce::String& presetId) const;

private:
    static juce::String makePresetId(const juce::String& genreId, const juce::String& modeId);
    static juce::String makePresetName(const juce::String& genreLabel, const juce::String& modeLabel);
    static juce::String makeUserPresetId();
    static juce::String sanitizePresetName(const juce::String& rawName);
    static bool isSafePresetFileName(const juce::String& fileName);
    static juce::File getUserPresetDirectory();
    static juce::File buildUserPresetFile(const juce::String& fileName);
    static juce::String makeUserPresetFileName(const juce::String& presetName, const juce::String& presetId);
    static bool writeFileAtomically(const juce::File& targetFile, const juce::String& contents);
    static bool fileNameMatchesPreset(const juce::ValueTree& presetTree, const juce::File& file);
    static juce::ValueTree loadUserPresetFile(const juce::File& file);
    static Preset createFactoryPreset(const juce::String& genreId,
                                      const juce::String& genreLabel,
                                      const juce::String& modeId,
                                      const juce::String& modeLabel);
    static const std::vector<Preset>& getFactoryPresets();
    static juce::StringArray getFactoryPresetIds();
    static const Preset* findFactoryPreset(const juce::String& presetId);
    static bool parameterValueToVariant(const juce::String& parameterId,
                                        const juce::var& value,
                                        juce::var& outValue);
    static juce::var clampValue(const juce::String& parameterId, const juce::var& value);
    static bool isValidChoice(const juce::String& parameterId, int intValue);
    static int clampChoiceValue(const juce::String& parameterId, int intValue);
    static juce::StringArray getAllPresetIds(const juce::StringArray& userPresetIds);
    static juce::ValueTree createUserPresetTree(const juce::String& presetId,
                                                const juce::String& presetName,
                                                const juce::String& genreId,
                                                const juce::String& intensityModeId,
                                                const std::map<juce::String, juce::var>& values,
                                                const juce::String& fileName = {});
    static juce::StringArray getUserPresetIdsFromState(const juce::ValueTree& rootState);
    static Preset createPresetFromTree(const juce::ValueTree& presetTree);
    static bool validateStateTree(juce::ValueTree& stateTree);
    static bool validateUserPresetTree(juce::ValueTree& presetTree);
    static void ensurePresetSchemaVersion(juce::ValueTree& stateTree);
    static void ensureCurrentPresetId(juce::ValueTree& stateTree);
    static bool isKnownPresetId(const juce::String& presetId, const juce::ValueTree& stateTree);

    bool applyPresetValues(const Preset& preset);
    bool applyStatePreset(const juce::ValueTree& presetTree);

    juce::AudioProcessorValueTreeState& parameters;
};
