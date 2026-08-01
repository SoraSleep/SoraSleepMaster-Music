#include "PresetManager.h"

namespace
{
    const juce::Identifier userPresetTreeType{ "USERPRESET" };
    constexpr auto presetFileExtension = ".sspreset";

    struct FactoryPresetProfile
    {
        float tone = 0.0f;
        float punch = 0.0f;
        float warmth = 0.0f;
        float width = 0.0f;
        float loudness = 0.0f;
        float outputGainDb = 0.0f;
        float bass = 0.0f;
        float mud = 0.0f;
        float mid = 0.0f;
        float treble = 0.0f;
        float monoLow = 0.0f;
        float monoHigh = 0.0f;
        float analogLife = 0.0f;
        float deChirp = 0.0f;
        float deEsser = 0.0f;
        float oddExciter = 0.0f;
        float evenExciter = 0.0f;
        float glue = 0.0f;
        float multiband = 0.0f;
        float limiterDrive = 0.0f;
    };

    float clampMacro(float value)
    {
        return juce::jlimit(-1.0f, 1.0f, value);
    }

    float getIntensityScale(const juce::String& modeId)
    {
        if (modeId == "safe")
            return 0.58f;
        if (modeId == "aggressive")
            return 1.10f;
        return 1.0f;
    }

    float getIntensityOutputTrimDb(const juce::String& modeId)
    {
        if (modeId == "safe")
            return -1.4f;
        if (modeId == "aggressive")
            return -1.8f;
        return -1.2f;
    }

    float getIntensityLimiterCeilingDb(const juce::String& modeId)
    {
        if (modeId == "safe")
            return -1.6f;
        if (modeId == "aggressive")
            return -1.0f;
        return -1.2f;
    }

    float scaleUnipolar(float value, float scale, float ceiling)
    {
        return juce::jlimit(0.0f, ceiling, value * scale);
    }

    FactoryPresetProfile getFactoryPresetProfile(const juce::String& genreId, const juce::String& modeId)
    {
        FactoryPresetProfile base;

        if (genreId == "deepNightDriving")
            base = { 0.04f, 0.075f, 0.018f, 0.14f, 0.020f, 0.0f,
                     0.04f, -0.07f, 0.015f, 0.025f, 0.24f, 0.01f,
                     0.012f, 0.020f, 0.035f, 0.00f, 0.008f, 0.07f, 0.06f, 0.012f };
        else if (genreId == "noir")
            base = { -0.14f, 0.00f, 0.030f, 0.04f, -0.035f, 0.0f,
                     0.02f, -0.04f, 0.030f, -0.11f, 0.18f, 0.00f,
                     0.018f, 0.090f, 0.030f, 0.00f, 0.00f, 0.045f, 0.045f, 0.008f };
        else if (genreId == "edmChillout")
            base = { 0.07f, 0.10f, 0.012f, 0.20f, 0.028f, 0.0f,
                     0.06f, -0.11f, -0.015f, 0.055f, 0.28f, 0.00f,
                     0.010f, 0.014f, 0.045f, 0.00f, 0.010f, 0.08f, 0.095f, 0.018f };
        else if (genreId == "rnbLatin")
            base = { 0.025f, 0.06f, 0.028f, 0.10f, 0.018f, 0.0f,
                     0.035f, -0.07f, 0.085f, 0.015f, 0.22f, 0.00f,
                     0.014f, 0.030f, 0.090f, 0.00f, 0.008f, 0.06f, 0.06f, 0.012f };
        else if (genreId == "phonk")
            base = { -0.04f, 0.14f, 0.035f, 0.07f, 0.025f, 0.0f,
                     0.11f, -0.16f, -0.035f, -0.025f, 0.34f, 0.00f,
                     0.022f, 0.055f, 0.040f, 0.012f, 0.008f, 0.085f, 0.085f, 0.018f };

        const auto scale = getIntensityScale(modeId);
        base.tone = clampMacro(base.tone * scale);
        base.punch = clampMacro(base.punch * scale);
        base.warmth = clampMacro(base.warmth * scale);
        base.width = clampMacro(base.width * scale);
        base.loudness = clampMacro(base.loudness * scale);
        base.outputGainDb = getIntensityOutputTrimDb(modeId);
        base.bass = clampMacro(base.bass * scale);
        base.mud = clampMacro(base.mud * scale);
        base.mid = clampMacro(base.mid * scale);
        base.treble = clampMacro(base.treble * scale);
        base.monoLow = scaleUnipolar(base.monoLow, scale, 0.52f);
        base.monoHigh = scaleUnipolar(base.monoHigh, scale, 0.12f);
        base.analogLife = scaleUnipolar(base.analogLife, scale, 0.06f);
        base.deChirp = scaleUnipolar(base.deChirp, scale, 0.12f);
        base.deEsser = scaleUnipolar(base.deEsser, scale, 0.12f);
        base.oddExciter = scaleUnipolar(base.oddExciter, scale, 0.035f);
        base.evenExciter = scaleUnipolar(base.evenExciter, scale, 0.035f);
        base.glue = scaleUnipolar(base.glue, scale, 0.12f);
        base.multiband = scaleUnipolar(base.multiband, scale, 0.12f);
        base.limiterDrive = scaleUnipolar(base.limiterDrive, scale, 0.05f);
        return base;
    }

    FactoryPresetProfile makeProfile(float tone,
                                     float punch,
                                     float warmth,
                                     float width,
                                     float loudness,
                                     float bass,
                                     float mud,
                                     float mid,
                                     float treble,
                                     float monoLow,
                                     float monoHigh,
                                     float analogLife,
                                     float deChirp,
                                     float deEsser,
                                     float oddExciter,
                                     float evenExciter,
                                     float glue,
                                     float multiband,
                                     float limiterDrive,
                                     float outputGainDb = -1.4f)
    {
        FactoryPresetProfile profile;
        profile.tone = clampMacro(tone);
        profile.punch = clampMacro(punch);
        profile.warmth = clampMacro(warmth);
        profile.width = clampMacro(width);
        profile.loudness = clampMacro(loudness);
        profile.outputGainDb = outputGainDb;
        profile.bass = clampMacro(bass);
        profile.mud = clampMacro(mud);
        profile.mid = clampMacro(mid);
        profile.treble = clampMacro(treble);
        profile.monoLow = juce::jlimit(0.0f, 0.52f, monoLow);
        profile.monoHigh = juce::jlimit(0.0f, 0.12f, monoHigh);
        profile.analogLife = juce::jlimit(0.0f, 0.06f, analogLife);
        profile.deChirp = juce::jlimit(0.0f, 0.12f, deChirp);
        profile.deEsser = juce::jlimit(0.0f, 0.12f, deEsser);
        profile.oddExciter = juce::jlimit(0.0f, 0.035f, oddExciter);
        profile.evenExciter = juce::jlimit(0.0f, 0.035f, evenExciter);
        profile.glue = juce::jlimit(0.0f, 0.12f, glue);
        profile.multiband = juce::jlimit(0.0f, 0.12f, multiband);
        profile.limiterDrive = juce::jlimit(0.0f, 0.05f, limiterDrive);
        return profile;
    }

    PresetManager::Preset createFactoryPresetFromProfile(const juce::String& genreId,
                                                         const juce::String& modeId,
                                                         const juce::String& presetId,
                                                         const juce::String& presetName,
                                                         const FactoryPresetProfile& profile,
                                                         float limiterCeilingDb);
}

PresetManager::PresetManager(juce::AudioProcessorValueTreeState& state)
    : parameters(state)
{
}

bool PresetManager::restoreState(const juce::ValueTree& inStateTree)
{
    if (!inStateTree.isValid())
        return false;

    juce::ValueTree stateTree(inStateTree);
    ensurePresetSchemaVersion(stateTree);
    ensureCurrentPresetId(stateTree);
    if (!validateStateTree(stateTree))
        return false;

    parameters.replaceState(stateTree);
    return true;
}

void PresetManager::initializeState()
{
    restoreState(parameters.copyState());
}

bool PresetManager::loadPreset(const juce::String& presetId)
{
    if (auto factoryPreset = findFactoryPreset(presetId))
        return applyPresetValues(*factoryPreset);

    const auto root = parameters.state;
    for (int i = 0; i < root.getNumChildren(); ++i)
    {
        const auto child = root.getChild(i);
        if (child.getType() != userPresetTreeType)
            continue;

        if (child.getProperty(StatePropertyIDs::presetId, {}).toString() == presetId)
        {
            const auto fileName = child.getProperty(StatePropertyIDs::presetFileName, {}).toString();
            if (!fileName.isEmpty())
            {
                const auto presetFile = buildUserPresetFile(fileName);
                if (presetFile.existsAsFile())
                {
                    const auto loadedTree = loadUserPresetFile(presetFile);
                    if (loadedTree.isValid())
                    {
                        return applyStatePreset(loadedTree);
                    }
                }
            }

            return applyStatePreset(child);
        }
    }

    return false;
}

bool PresetManager::saveUserPreset(const juce::String& presetName, juce::String& outPresetId)
{
    const auto safeName = sanitizePresetName(presetName);
    if (safeName.isEmpty())
        return false;

    const auto genreValue = juce::jlimit(0, ParameterIDs::genreIds.size() - 1,
        static_cast<int>(parameters.getRawParameterValue(ParameterIDs::selectedGenre)->load()));
    const auto intensityValue = juce::jlimit(0, ParameterIDs::intensityModeIds.size() - 1,
        static_cast<int>(parameters.getRawParameterValue(ParameterIDs::intensityMode)->load()));

    const auto genreId = ParameterIDs::genreIds[genreValue];
    const auto intensityModeId = ParameterIDs::intensityModeIds[intensityValue];

    std::map<juce::String, juce::var> values;
    for (const auto& paramId : ParameterIDs::allParameterIds)
    {
        if (auto* value = parameters.getRawParameterValue(paramId))
            values[paramId] = value->load();
    }

    const auto newPresetId = makeUserPresetId();
    const auto fileName = makeUserPresetFileName(safeName, newPresetId);
    const auto presetTree = createUserPresetTree(newPresetId, safeName, genreId, intensityModeId, values, fileName);

    const auto presetXml = presetTree.createXml();
    if (!presetXml)
        return false;

    const auto userPresetFile = buildUserPresetFile(fileName);
    if (!writeFileAtomically(userPresetFile, presetXml->toString()))
        return false;

    auto state = parameters.state;
    state.addChild(presetTree, -1, nullptr);
    state.setProperty(StatePropertyIDs::currentPresetId, newPresetId, nullptr);
    parameters.replaceState(state);

    outPresetId = newPresetId;
    return true;
}

bool PresetManager::renameUserPreset(const juce::String& presetId, const juce::String& newName)
{
    if (isFactoryPreset(presetId))
        return false;

    const auto safeName = sanitizePresetName(newName);
    if (safeName.isEmpty())
        return false;

    auto state = parameters.state;
    for (int i = 0; i < state.getNumChildren(); ++i)
    {
        auto child = state.getChild(i);
        if (child.getType() != userPresetTreeType)
            continue;

        if (child.getProperty(StatePropertyIDs::presetId, {}).toString() != presetId)
            continue;

        const auto oldFileName = child.getProperty(StatePropertyIDs::presetFileName, {}).toString();
        const auto newFileName = makeUserPresetFileName(safeName, presetId);
        if (!oldFileName.isEmpty())
        {
            const auto oldFile = buildUserPresetFile(oldFileName);
            const auto newFile = buildUserPresetFile(newFileName);
            if (oldFile.existsAsFile())
                oldFile.moveFileTo(newFile);
        }

        child.setProperty(StatePropertyIDs::presetName, safeName, nullptr);
        child.setProperty(StatePropertyIDs::presetFileName, newFileName, nullptr);
        parameters.replaceState(state);
        return true;
    }

    return false;
}

bool PresetManager::deleteUserPreset(const juce::String& presetId)
{
    if (isFactoryPreset(presetId))
        return false;

    auto state = parameters.state;
    for (int i = state.getNumChildren() - 1; i >= 0; --i)
    {
        auto child = state.getChild(i);
        if (child.getType() != userPresetTreeType)
            continue;

        if (child.getProperty(StatePropertyIDs::presetId, {}).toString() != presetId)
            continue;

        const auto fileName = child.getProperty(StatePropertyIDs::presetFileName, {}).toString();
        if (!fileName.isEmpty())
        {
            const auto file = buildUserPresetFile(fileName);
            if (file.existsAsFile())
                file.deleteFile();
        }

        state.removeChild(i, nullptr);
        if (state.getProperty(StatePropertyIDs::currentPresetId, {}).toString() == presetId)
            state.setProperty(StatePropertyIDs::currentPresetId, getFactoryPresets().front().presetId, nullptr);

        parameters.replaceState(state);
        return true;
    }

    return false;
}

bool PresetManager::nextPreset()
{
    const auto ids = getAvailablePresetIds();
    const auto currentId = getCurrentPresetId();
    const int index = ids.indexOf(currentId);
    if (index < 0 || index == ids.size() - 1)
        return false;
    return loadPreset(ids[index + 1]);
}

bool PresetManager::previousPreset()
{
    const auto ids = getAvailablePresetIds();
    const auto currentId = getCurrentPresetId();
    const int index = ids.indexOf(currentId);
    if (index <= 0)
        return false;
    return loadPreset(ids[index - 1]);
}

juce::String PresetManager::getCurrentPresetId() const
{
    return parameters.state.getProperty(StatePropertyIDs::currentPresetId, getFactoryPresets().front().presetId).toString();
}

juce::String PresetManager::getCurrentPresetName() const
{
    const auto currentId = getCurrentPresetId();
    if (auto preset = findFactoryPreset(currentId))
        return preset->presetName;

    const auto root = parameters.state;
    for (int i = 0; i < root.getNumChildren(); ++i)
    {
        const auto child = root.getChild(i);
        if (child.getType() == userPresetTreeType && child.getProperty(StatePropertyIDs::presetId, {}).toString() == currentId)
            return child.getProperty(StatePropertyIDs::presetName, {}).toString();
    }

    return {};
}

juce::StringArray PresetManager::getAvailablePresetIds() const
{
    auto ids = getFactoryPresetIds();
    const auto userIds = getUserPresetIdsFromState(parameters.state);
    for (const auto& id : userIds)
        ids.add(id);
    return ids;
}

juce::StringArray PresetManager::getAvailablePresetNames() const
{
    juce::StringArray names;
    for (const auto& preset : getFactoryPresets())
        names.add(preset.presetName);

    for (const auto& id : getUserPresetIdsFromState(parameters.state))
    {
        const auto child = parameters.state.getChildWithProperty(StatePropertyIDs::presetId, id);
        if (child.isValid())
            names.add(child.getProperty(StatePropertyIDs::presetName, {}).toString());
    }

    return names;
}

bool PresetManager::isUserPreset(const juce::String& presetId) const
{
    return getUserPresetIdsFromState(parameters.state).contains(presetId);
}

bool PresetManager::isFactoryPreset(const juce::String& presetId) const
{
    return findFactoryPreset(presetId) != nullptr;
}

juce::String PresetManager::makePresetId(const juce::String& genreId, const juce::String& modeId)
{
    return "factory." + genreId + "." + modeId;
}

juce::String PresetManager::makePresetName(const juce::String& genreLabel, const juce::String& modeLabel)
{
    return genreLabel + " - " + modeLabel;
}

juce::String PresetManager::makeUserPresetId()
{
    return "user." + juce::Uuid().toString();
}

juce::String PresetManager::sanitizePresetName(const juce::String& rawName)
{
    auto sanitized = rawName.trim();
    sanitized = sanitized.replaceCharacters("\\/", "--");
    sanitized = sanitized.replaceCharacters(":*?\"<>|", "--------");
    sanitized = sanitized.replace("..", ".");
    sanitized = sanitized.retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-.");
    if (sanitized.isEmpty())
        sanitized = "Preset";
    return sanitized;
}

bool PresetManager::isSafePresetFileName(const juce::String& fileName)
{
    return !fileName.contains("..") && !fileName.containsAnyOf("\\/") && !fileName.isEmpty();
}

juce::File PresetManager::getUserPresetDirectory()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("SoraSleep")
        .getChildFile("SoraSleep Master")
        .getChildFile("UserPresets");
}

juce::File PresetManager::buildUserPresetFile(const juce::String& fileName)
{
    return getUserPresetDirectory().getChildFile(fileName);
}

juce::String PresetManager::makeUserPresetFileName(const juce::String& presetName, const juce::String& presetId)
{
    return sanitizePresetName(presetName) + "-" + presetId + presetFileExtension;
}

bool PresetManager::writeFileAtomically(const juce::File& targetFile, const juce::String& contents)
{
    const auto directory = targetFile.getParentDirectory();
    if (!directory.createDirectory())
        return false;

    const auto tempFile = targetFile.getNonexistentSibling();
    if (!tempFile.replaceWithText(contents))
        return false;

    return tempFile.moveFileTo(targetFile);
}

juce::ValueTree PresetManager::loadUserPresetFile(const juce::File& file)
{
    if (!file.existsAsFile())
        return {};

    juce::XmlDocument xml(file);
    std::unique_ptr<juce::XmlElement> xmlElement(xml.getDocumentElement());
    if (xmlElement == nullptr)
        return {};

    return juce::ValueTree::fromXml(*xmlElement);
}

PresetManager::Preset PresetManager::createFactoryPreset(const juce::String& genreId,
                                                          const juce::String& genreLabel,
                                                          const juce::String& modeId,
                                                          const juce::String& modeLabel)
{
    const auto profile = getFactoryPresetProfile(genreId, modeId);
    return createFactoryPresetFromProfile(genreId,
                                          modeId,
                                          makePresetId(genreId, modeId),
                                          makePresetName(genreLabel, modeLabel),
                                          profile,
                                          getIntensityLimiterCeilingDb(modeId));
}

namespace
{
PresetManager::Preset createFactoryPresetFromProfile(const juce::String& genreId,
                                                     const juce::String& modeId,
                                                     const juce::String& presetId,
                                                     const juce::String& presetName,
                                                     const FactoryPresetProfile& profile,
                                                     float limiterCeilingDb)
{
    const float defaultInputGain = 0.0f;
    const bool defaultProcessingEnabled = true;
    const bool defaultLevelMatchEnabled = true;
    const bool defaultDeltaEnabled = false;
    const bool defaultAutoSwitchEnabled = false;
    const float defaultAutoSwitchSeconds = 5.0f;
    const int defaultComparisonMode = 0;
    const int defaultAnalysisState = 0;
    const bool defaultPreviewEnabled = false;

    PresetManager::Preset preset;
    preset.presetId = presetId;
    preset.presetName = presetName;
    preset.isFactory = true;
    preset.genre = genreId;
    preset.intensityMode = modeId;
    preset.values = {
        { ParameterIDs::inputGainDb, defaultInputGain },
        { ParameterIDs::outputGainDb, profile.outputGainDb },
        { ParameterIDs::processingEnabled, defaultProcessingEnabled },
        { ParameterIDs::selectedGenre, static_cast<int>(ParameterIDs::getGenreIndex(genreId)) },
        { ParameterIDs::intensityMode, static_cast<int>(ParameterIDs::getIntensityModeIndex(modeId)) },
        { ParameterIDs::toneMacro, profile.tone },
        { ParameterIDs::punchMacro, profile.punch },
        { ParameterIDs::warmthMacro, profile.warmth },
        { ParameterIDs::widthMacro, profile.width },
        { ParameterIDs::loudnessMacro, profile.loudness },
        { ParameterIDs::lowCutEnabled, false },
        { ParameterIDs::highCutEnabled, false },
        { ParameterIDs::bassTrim, profile.bass },
        { ParameterIDs::mudTrim, profile.mud },
        { ParameterIDs::midTrim, profile.mid },
        { ParameterIDs::trebleTrim, profile.treble },
        { ParameterIDs::monoLow, profile.monoLow },
        { ParameterIDs::monoHigh, profile.monoHigh },
        { ParameterIDs::analogLife, profile.analogLife },
        { ParameterIDs::deChirp, profile.deChirp },
        { ParameterIDs::deEsser, profile.deEsser },
        { ParameterIDs::oddExciter, profile.oddExciter },
        { ParameterIDs::evenExciter, profile.evenExciter },
        { ParameterIDs::tapeHiss, 0.0f },
        { ParameterIDs::glueAmount, profile.glue },
        { ParameterIDs::multibandTightness, profile.multiband },
        { ParameterIDs::maximizerEnabled, false },
        { ParameterIDs::limiterDrive, profile.limiterDrive },
        { ParameterIDs::limiterCeilingDb, limiterCeilingDb },
        { ParameterIDs::comparisonMode, defaultComparisonMode },
        { ParameterIDs::levelMatchEnabled, defaultLevelMatchEnabled },
        { ParameterIDs::deltaEnabled, defaultDeltaEnabled },
        { ParameterIDs::autoSwitchEnabled, defaultAutoSwitchEnabled },
        { ParameterIDs::autoSwitchSeconds, defaultAutoSwitchSeconds },
        { ParameterIDs::analysisState, defaultAnalysisState },
        { ParameterIDs::previewEnabled, defaultPreviewEnabled },
    };

    return preset;
}
}

const std::vector<PresetManager::Preset>& PresetManager::getFactoryPresets()
{
    static const std::vector<Preset> presets = []()
    {
        std::vector<Preset> list;
        const auto genres = ParameterIDs::getGenreIds();
        const auto genreLabels = ParameterIDs::getGenreLabels();
        const auto modes = ParameterIDs::getIntensityModeIds();
        const auto modeLabels = ParameterIDs::getIntensityModeLabels();

        for (int g = 0; g < genres.size(); ++g)
        {
            for (int m = 0; m < modes.size(); ++m)
            {
                list.push_back(createFactoryPreset(genres[g], genreLabels[g], modes[m], modeLabels[m]));
            }
        }

        auto addCurated = [&list](const juce::String& genreId,
                                  const juce::String& genreLabel,
                                  const juce::String& styleId,
                                  const juce::String& styleLabel,
                                  const FactoryPresetProfile& profile,
                                  float ceiling = -1.4f)
        {
            list.push_back(createFactoryPresetFromProfile(genreId,
                                                          "balanced",
                                                          "factory." + genreId + "." + styleId,
                                                          genreLabel + " - " + styleLabel,
                                                          profile,
                                                          ceiling));
        };

        addCurated("deepNightDriving", "Deep Night Driving", "midnightGlass", "Midnight Glass",
                   makeProfile(0.02f, 0.06f, 0.012f, 0.18f, 0.026f, 0.035f, -0.080f, 0.010f, 0.045f,
                               0.24f, 0.01f, 0.010f, 0.020f, 0.038f, 0.004f, 0.010f, 0.064f, 0.070f, 0.014f, -1.35f));
        addCurated("deepNightDriving", "Deep Night Driving", "subVelvet", "Sub Velvet",
                   makeProfile(-0.01f, 0.05f, 0.020f, 0.10f, 0.018f, 0.075f, -0.105f, 0.008f, -0.012f,
                               0.34f, 0.00f, 0.018f, 0.030f, 0.030f, 0.000f, 0.006f, 0.080f, 0.090f, 0.012f, -1.55f),
                   -1.6f);
        addCurated("deepNightDriving", "Deep Night Driving", "wideHorizon", "Wide Horizon",
                   makeProfile(0.055f, 0.050f, 0.010f, 0.25f, 0.022f, 0.020f, -0.060f, 0.012f, 0.055f,
                               0.20f, 0.02f, 0.008f, 0.014f, 0.035f, 0.004f, 0.014f, 0.055f, 0.055f, 0.012f, -1.35f));
        addCurated("deepNightDriving", "Deep Night Driving", "radioSmooth", "Radio Smooth",
                   makeProfile(0.035f, 0.040f, 0.012f, 0.12f, 0.034f, 0.030f, -0.070f, 0.030f, 0.030f,
                               0.22f, 0.01f, 0.010f, 0.025f, 0.050f, 0.002f, 0.008f, 0.075f, 0.080f, 0.018f, -1.55f),
                   -1.6f);
        addCurated("deepNightDriving", "Deep Night Driving", "rainyCassette", "Rainy Cassette",
                   makeProfile(-0.060f, 0.025f, 0.038f, 0.08f, 0.006f, 0.015f, -0.035f, 0.020f, -0.075f,
                               0.18f, 0.00f, 0.034f, 0.065f, 0.025f, 0.000f, 0.000f, 0.050f, 0.045f, 0.006f, -1.45f));

        addCurated("noir", "Noir", "smokeTape", "Smoke Tape",
                   makeProfile(-0.15f, 0.000f, 0.042f, 0.04f, -0.018f, 0.020f, -0.020f, 0.035f, -0.120f,
                               0.18f, 0.00f, 0.040f, 0.090f, 0.020f, 0.000f, 0.000f, 0.045f, 0.045f, 0.006f, -1.35f));
        addCurated("noir", "Noir", "darkVelvet", "Dark Velvet",
                   makeProfile(-0.11f, 0.020f, 0.035f, 0.06f, -0.010f, 0.040f, -0.060f, 0.020f, -0.080f,
                               0.22f, 0.00f, 0.026f, 0.060f, 0.025f, 0.000f, 0.004f, 0.060f, 0.060f, 0.008f, -1.45f));
        addCurated("noir", "Noir", "vocalShadow", "Vocal Shadow",
                   makeProfile(-0.060f, 0.000f, 0.028f, 0.02f, -0.014f, -0.020f, -0.095f, 0.075f, -0.040f,
                               0.18f, 0.00f, 0.022f, 0.095f, 0.080f, 0.000f, 0.002f, 0.045f, 0.050f, 0.004f, -1.50f));
        addCurated("noir", "Noir", "analogFilm", "Analog Film",
                   makeProfile(-0.095f, 0.020f, 0.050f, 0.05f, -0.006f, 0.020f, -0.040f, 0.030f, -0.060f,
                               0.18f, 0.00f, 0.050f, 0.070f, 0.020f, 0.004f, 0.000f, 0.065f, 0.050f, 0.006f, -1.40f));
        addCurated("noir", "Noir", "softBroadcast", "Soft Broadcast",
                   makeProfile(-0.045f, 0.015f, 0.026f, 0.02f, 0.010f, -0.005f, -0.065f, 0.055f, -0.030f,
                               0.20f, 0.00f, 0.020f, 0.060f, 0.070f, 0.000f, 0.000f, 0.080f, 0.085f, 0.016f, -1.65f),
                   -1.8f);

        addCurated("edmChillout", "EDM Chillout", "airLift", "Air Lift",
                   makeProfile(0.090f, 0.075f, 0.008f, 0.24f, 0.030f, 0.035f, -0.120f, -0.010f, 0.080f,
                               0.30f, 0.02f, 0.006f, 0.014f, 0.055f, 0.004f, 0.020f, 0.075f, 0.095f, 0.016f, -1.50f),
                   -1.6f);
        addCurated("edmChillout", "EDM Chillout", "clubSafe", "Club Safe",
                   makeProfile(0.040f, 0.115f, 0.008f, 0.18f, 0.044f, 0.070f, -0.145f, -0.018f, 0.030f,
                               0.36f, 0.00f, 0.006f, 0.020f, 0.060f, 0.002f, 0.010f, 0.100f, 0.110f, 0.028f, -1.85f),
                   -2.0f);
        addCurated("edmChillout", "EDM Chillout", "subAnchor", "Sub Anchor",
                   makeProfile(0.010f, 0.080f, 0.010f, 0.14f, 0.026f, 0.090f, -0.160f, -0.030f, 0.010f,
                               0.42f, 0.00f, 0.008f, 0.016f, 0.045f, 0.000f, 0.006f, 0.085f, 0.110f, 0.018f, -1.65f),
                   -1.8f);
        addCurated("edmChillout", "EDM Chillout", "sparkleWide", "Sparkle Wide",
                   makeProfile(0.105f, 0.055f, 0.006f, 0.30f, 0.022f, 0.020f, -0.100f, -0.005f, 0.095f,
                               0.24f, 0.03f, 0.005f, 0.012f, 0.068f, 0.006f, 0.026f, 0.060f, 0.070f, 0.012f, -1.40f));
        addCurated("edmChillout", "EDM Chillout", "warmGlue", "Warm Glue",
                   makeProfile(0.040f, 0.065f, 0.032f, 0.16f, 0.024f, 0.045f, -0.090f, 0.010f, 0.020f,
                               0.28f, 0.01f, 0.030f, 0.018f, 0.040f, 0.004f, 0.012f, 0.110f, 0.090f, 0.014f, -1.50f));

        addCurated("rnbLatin", "R&B Latin", "vocalVelvet", "Vocal Velvet",
                   makeProfile(0.020f, 0.045f, 0.040f, 0.08f, 0.016f, 0.020f, -0.080f, 0.095f, 0.010f,
                               0.22f, 0.00f, 0.025f, 0.040f, 0.095f, 0.000f, 0.006f, 0.070f, 0.060f, 0.010f, -1.45f));
        addCurated("rnbLatin", "R&B Latin", "percussionShine", "Percussion Shine",
                   makeProfile(0.075f, 0.080f, 0.014f, 0.12f, 0.020f, 0.020f, -0.095f, 0.045f, 0.075f,
                               0.22f, 0.01f, 0.010f, 0.025f, 0.085f, 0.006f, 0.018f, 0.070f, 0.075f, 0.012f, -1.45f));
        addCurated("rnbLatin", "R&B Latin", "bassPillow", "Bass Pillow",
                   makeProfile(0.005f, 0.055f, 0.032f, 0.08f, 0.016f, 0.080f, -0.125f, 0.045f, -0.010f,
                               0.34f, 0.00f, 0.024f, 0.035f, 0.070f, 0.000f, 0.006f, 0.085f, 0.085f, 0.010f, -1.55f),
                   -1.6f);
        addCurated("rnbLatin", "R&B Latin", "radioSatin", "Radio Satin",
                   makeProfile(0.045f, 0.055f, 0.022f, 0.10f, 0.034f, 0.020f, -0.100f, 0.075f, 0.035f,
                               0.24f, 0.01f, 0.016f, 0.040f, 0.105f, 0.002f, 0.010f, 0.090f, 0.095f, 0.020f, -1.75f),
                   -1.9f);
        addCurated("rnbLatin", "R&B Latin", "lateNightDance", "Late Night Dance",
                   makeProfile(0.060f, 0.090f, 0.018f, 0.16f, 0.030f, 0.050f, -0.110f, 0.035f, 0.045f,
                               0.30f, 0.01f, 0.014f, 0.025f, 0.075f, 0.004f, 0.014f, 0.095f, 0.100f, 0.018f, -1.65f),
                   -1.8f);

        addCurated("phonk", "Phonk", "drift808", "Drift 808",
                   makeProfile(-0.040f, 0.120f, 0.032f, 0.06f, 0.032f, 0.125f, -0.180f, -0.050f, -0.035f,
                               0.44f, 0.00f, 0.028f, 0.060f, 0.050f, 0.012f, 0.006f, 0.100f, 0.110f, 0.020f, -1.75f),
                   -1.9f);
        addCurated("phonk", "Phonk", "cowbellTame", "Cowbell Tame",
                   makeProfile(-0.020f, 0.095f, 0.020f, 0.04f, 0.024f, 0.090f, -0.160f, -0.020f, -0.080f,
                               0.38f, 0.00f, 0.020f, 0.105f, 0.075f, 0.006f, 0.004f, 0.080f, 0.095f, 0.014f, -1.55f),
                   -1.7f);
        addCurated("phonk", "Phonk", "gritClean", "Grit Clean",
                   makeProfile(-0.015f, 0.105f, 0.028f, 0.05f, 0.026f, 0.085f, -0.155f, -0.015f, -0.040f,
                               0.36f, 0.00f, 0.026f, 0.070f, 0.055f, 0.018f, 0.008f, 0.095f, 0.095f, 0.018f, -1.60f),
                   -1.8f);
        addCurated("phonk", "Phonk", "subWeight", "Sub Weight",
                   makeProfile(-0.060f, 0.085f, 0.030f, 0.02f, 0.016f, 0.145f, -0.190f, -0.055f, -0.075f,
                               0.48f, 0.00f, 0.024f, 0.070f, 0.040f, 0.006f, 0.004f, 0.090f, 0.115f, 0.012f, -1.70f),
                   -1.9f);
        addCurated("phonk", "Phonk", "tapeDark", "Tape Dark",
                   makeProfile(-0.110f, 0.075f, 0.048f, 0.03f, 0.006f, 0.085f, -0.110f, -0.010f, -0.120f,
                               0.34f, 0.00f, 0.050f, 0.110f, 0.045f, 0.010f, 0.000f, 0.070f, 0.070f, 0.008f, -1.45f));

        addCurated("deepNightDriving", "SoraSleep", "midiMapAssist", "MIDI Map Assist",
                   makeProfile(0.010f, 0.035f, 0.012f, 0.10f, 0.010f, 0.025f, -0.090f, 0.025f, 0.010f,
                               0.30f, 0.00f, 0.012f, 0.070f, 0.075f, 0.000f, 0.004f, 0.060f, 0.090f, 0.006f, -1.70f),
                   -1.8f);

        addCurated("rnbLatin", "Universal", "rnbBalladVelvet", "R&B Ballad Velvet",
                   makeProfile(0.010f, 0.030f, 0.045f, 0.07f, 0.006f, 0.030f, -0.085f, 0.105f, -0.010f,
                               0.24f, 0.00f, 0.030f, 0.040f, 0.105f, 0.000f, 0.006f, 0.062f, 0.055f, 0.006f, -1.55f),
                   -1.8f);
        addCurated("rnbLatin", "Universal", "popBalladOpen", "Pop Ballad Open",
                   makeProfile(0.045f, 0.035f, 0.020f, 0.13f, 0.012f, 0.020f, -0.075f, 0.070f, 0.040f,
                               0.22f, 0.01f, 0.016f, 0.030f, 0.085f, 0.002f, 0.014f, 0.055f, 0.060f, 0.008f, -1.50f));
        addCurated("noir", "Universal", "acousticWarm", "Acoustic Warm",
                   makeProfile(-0.030f, 0.018f, 0.040f, 0.04f, -0.004f, 0.005f, -0.060f, 0.045f, -0.035f,
                               0.16f, 0.00f, 0.030f, 0.050f, 0.045f, 0.000f, 0.000f, 0.040f, 0.040f, 0.002f, -1.35f));
        addCurated("noir", "Universal", "folkIntimate", "Folk Intimate",
                   makeProfile(-0.055f, 0.010f, 0.048f, 0.02f, -0.010f, -0.010f, -0.050f, 0.060f, -0.060f,
                               0.14f, 0.00f, 0.035f, 0.065f, 0.050f, 0.000f, 0.000f, 0.035f, 0.035f, 0.002f, -1.30f));
        addCurated("deepNightDriving", "Universal", "singerSongwriter", "Singer Songwriter",
                   makeProfile(0.005f, 0.020f, 0.035f, 0.06f, 0.000f, 0.010f, -0.070f, 0.075f, -0.015f,
                               0.18f, 0.00f, 0.026f, 0.045f, 0.080f, 0.000f, 0.004f, 0.045f, 0.045f, 0.004f, -1.40f));

        addCurated("deepNightDriving", "Universal", "popRadioPolish", "Pop Radio Polish",
                   makeProfile(0.055f, 0.055f, 0.014f, 0.16f, 0.032f, 0.020f, -0.105f, 0.050f, 0.050f,
                               0.26f, 0.01f, 0.012f, 0.030f, 0.090f, 0.002f, 0.014f, 0.085f, 0.095f, 0.020f, -1.75f),
                   -1.9f);
        addCurated("edmChillout", "Universal", "kpopBright", "K-Pop Bright",
                   makeProfile(0.090f, 0.070f, 0.006f, 0.20f, 0.034f, 0.030f, -0.130f, 0.025f, 0.085f,
                               0.30f, 0.02f, 0.006f, 0.022f, 0.110f, 0.004f, 0.022f, 0.090f, 0.105f, 0.022f, -1.85f),
                   -2.0f);
        addCurated("edmChillout", "Universal", "jpopSparkle", "J-Pop Sparkle",
                   makeProfile(0.080f, 0.052f, 0.008f, 0.18f, 0.026f, 0.015f, -0.100f, 0.045f, 0.075f,
                               0.24f, 0.02f, 0.008f, 0.022f, 0.100f, 0.004f, 0.020f, 0.072f, 0.080f, 0.014f, -1.60f),
                   -1.8f);
        addCurated("rnbLatin", "Universal", "latinPopClean", "Latin Pop Clean",
                   makeProfile(0.055f, 0.070f, 0.016f, 0.14f, 0.024f, 0.040f, -0.105f, 0.055f, 0.045f,
                               0.28f, 0.01f, 0.014f, 0.032f, 0.080f, 0.004f, 0.014f, 0.085f, 0.088f, 0.014f, -1.60f),
                   -1.8f);
        addCurated("edmChillout", "Universal", "dancePopWide", "Dance Pop Wide",
                   makeProfile(0.070f, 0.090f, 0.008f, 0.25f, 0.038f, 0.050f, -0.135f, 0.005f, 0.060f,
                               0.34f, 0.02f, 0.006f, 0.018f, 0.075f, 0.004f, 0.020f, 0.095f, 0.105f, 0.024f, -1.85f),
                   -2.0f);

        addCurated("deepNightDriving", "Universal", "rockGlue", "Rock Glue",
                   makeProfile(0.035f, 0.095f, 0.026f, 0.10f, 0.020f, 0.035f, -0.115f, 0.045f, 0.025f,
                               0.26f, 0.00f, 0.020f, 0.050f, 0.060f, 0.006f, 0.010f, 0.110f, 0.090f, 0.014f, -1.60f),
                   -1.8f);
        addCurated("deepNightDriving", "Universal", "indieRockAir", "Indie Rock Air",
                   makeProfile(0.060f, 0.065f, 0.018f, 0.15f, 0.014f, 0.020f, -0.090f, 0.035f, 0.060f,
                               0.22f, 0.01f, 0.018f, 0.055f, 0.055f, 0.004f, 0.012f, 0.075f, 0.070f, 0.010f, -1.45f));
        addCurated("phonk", "Universal", "hardRockPunch", "Hard Rock Punch",
                   makeProfile(0.030f, 0.125f, 0.020f, 0.08f, 0.026f, 0.050f, -0.145f, 0.020f, 0.020f,
                               0.34f, 0.00f, 0.016f, 0.075f, 0.070f, 0.010f, 0.008f, 0.115f, 0.110f, 0.020f, -1.80f),
                   -2.0f);
        addCurated("phonk", "Universal", "metalTight", "Metal Tight",
                   makeProfile(0.020f, 0.140f, 0.010f, 0.06f, 0.030f, 0.040f, -0.180f, -0.010f, 0.025f,
                               0.40f, 0.00f, 0.010f, 0.095f, 0.080f, 0.012f, 0.006f, 0.120f, 0.120f, 0.022f, -1.95f),
                   -2.0f);
        addCurated("phonk", "Universal", "punkFast", "Punk Fast",
                   makeProfile(0.040f, 0.120f, 0.010f, 0.05f, 0.028f, 0.015f, -0.160f, 0.025f, 0.030f,
                               0.30f, 0.00f, 0.010f, 0.080f, 0.070f, 0.006f, 0.004f, 0.100f, 0.115f, 0.018f, -1.85f),
                   -2.0f);

        addCurated("phonk", "Universal", "hipHopModern", "Hip-Hop Modern",
                   makeProfile(-0.005f, 0.100f, 0.018f, 0.08f, 0.028f, 0.105f, -0.160f, -0.020f, 0.005f,
                               0.42f, 0.00f, 0.016f, 0.055f, 0.060f, 0.006f, 0.004f, 0.095f, 0.105f, 0.018f, -1.80f),
                   -2.0f);
        addCurated("phonk", "Universal", "trap808Safe", "Trap 808 Safe",
                   makeProfile(-0.025f, 0.090f, 0.018f, 0.06f, 0.024f, 0.135f, -0.190f, -0.050f, -0.015f,
                               0.50f, 0.00f, 0.016f, 0.065f, 0.060f, 0.004f, 0.002f, 0.085f, 0.120f, 0.016f, -1.95f),
                   -2.0f);
        addCurated("phonk", "Universal", "drillDark", "Drill Dark",
                   makeProfile(-0.060f, 0.105f, 0.025f, 0.04f, 0.020f, 0.115f, -0.175f, -0.030f, -0.060f,
                               0.46f, 0.00f, 0.022f, 0.080f, 0.060f, 0.006f, 0.002f, 0.095f, 0.115f, 0.016f, -1.80f),
                   -2.0f);
        addCurated("rnbLatin", "Universal", "reggaetonKnock", "Reggaeton Knock",
                   makeProfile(0.025f, 0.105f, 0.016f, 0.10f, 0.030f, 0.090f, -0.155f, 0.025f, 0.020f,
                               0.40f, 0.00f, 0.014f, 0.042f, 0.075f, 0.004f, 0.008f, 0.100f, 0.110f, 0.020f, -1.80f),
                   -2.0f);
        addCurated("rnbLatin", "Universal", "dancehallWarm", "Dancehall Warm",
                   makeProfile(0.020f, 0.085f, 0.030f, 0.09f, 0.022f, 0.100f, -0.135f, 0.020f, -0.010f,
                               0.42f, 0.00f, 0.026f, 0.040f, 0.060f, 0.002f, 0.006f, 0.090f, 0.095f, 0.014f, -1.70f),
                   -1.9f);

        addCurated("rnbLatin", "Universal", "afrobeatBounce", "Afrobeat Bounce",
                   makeProfile(0.045f, 0.075f, 0.020f, 0.15f, 0.020f, 0.060f, -0.115f, 0.040f, 0.040f,
                               0.32f, 0.01f, 0.016f, 0.030f, 0.070f, 0.004f, 0.012f, 0.085f, 0.085f, 0.012f, -1.55f));
        addCurated("rnbLatin", "Universal", "amapianoLogDrum", "Amapiano Log Drum",
                   makeProfile(0.015f, 0.070f, 0.020f, 0.13f, 0.018f, 0.120f, -0.170f, -0.020f, 0.010f,
                               0.48f, 0.00f, 0.018f, 0.035f, 0.055f, 0.002f, 0.006f, 0.080f, 0.115f, 0.012f, -1.75f),
                   -1.9f);
        addCurated("edmChillout", "Universal", "houseClub", "House Club",
                   makeProfile(0.060f, 0.115f, 0.008f, 0.22f, 0.040f, 0.075f, -0.155f, -0.020f, 0.050f,
                               0.38f, 0.01f, 0.006f, 0.018f, 0.060f, 0.004f, 0.014f, 0.105f, 0.120f, 0.028f, -1.90f),
                   -2.0f);
        addCurated("edmChillout", "Universal", "technoTight", "Techno Tight",
                   makeProfile(0.045f, 0.130f, 0.006f, 0.18f, 0.038f, 0.085f, -0.175f, -0.030f, 0.030f,
                               0.42f, 0.00f, 0.006f, 0.020f, 0.055f, 0.004f, 0.010f, 0.115f, 0.120f, 0.030f, -1.95f),
                   -2.0f);
        addCurated("edmChillout", "Universal", "futureBassWide", "Future Bass Wide",
                   makeProfile(0.085f, 0.075f, 0.010f, 0.30f, 0.030f, 0.060f, -0.135f, -0.010f, 0.080f,
                               0.34f, 0.03f, 0.008f, 0.018f, 0.085f, 0.006f, 0.022f, 0.080f, 0.095f, 0.018f, -1.70f),
                   -1.9f);

        addCurated("noir", "Universal", "lofiDust", "Lo-Fi Dust",
                   makeProfile(-0.120f, 0.020f, 0.055f, 0.02f, -0.020f, 0.030f, -0.040f, 0.015f, -0.130f,
                               0.18f, 0.00f, 0.055f, 0.105f, 0.025f, 0.002f, 0.000f, 0.035f, 0.030f, 0.002f, -1.30f));
        addCurated("deepNightDriving", "Universal", "ambientWide", "Ambient Wide",
                   makeProfile(0.040f, 0.000f, 0.018f, 0.32f, -0.010f, 0.010f, -0.055f, 0.000f, 0.035f,
                               0.18f, 0.03f, 0.018f, 0.025f, 0.025f, 0.000f, 0.010f, 0.025f, 0.035f, 0.000f, -1.40f));
        addCurated("deepNightDriving", "Universal", "cinematicTrailer", "Cinematic Trailer",
                   makeProfile(0.020f, 0.105f, 0.020f, 0.22f, 0.018f, 0.080f, -0.125f, -0.020f, 0.030f,
                               0.36f, 0.01f, 0.018f, 0.035f, 0.040f, 0.006f, 0.010f, 0.095f, 0.105f, 0.014f, -1.70f),
                   -1.9f);
        addCurated("noir", "Universal", "jazzNatural", "Jazz Natural",
                   makeProfile(-0.045f, 0.012f, 0.040f, 0.05f, -0.020f, 0.020f, -0.045f, 0.045f, -0.035f,
                               0.16f, 0.00f, 0.030f, 0.035f, 0.035f, 0.000f, 0.000f, 0.030f, 0.025f, 0.000f, -1.20f),
                   -1.4f);
        addCurated("noir", "Universal", "orchestralDepth", "Orchestral Depth",
                   makeProfile(-0.020f, 0.000f, 0.035f, 0.20f, -0.030f, 0.045f, -0.055f, 0.015f, -0.010f,
                               0.20f, 0.01f, 0.030f, 0.030f, 0.025f, 0.000f, 0.004f, 0.025f, 0.035f, 0.000f, -1.35f));
        return list;
    }();

    return presets;
}

const PresetManager::Preset* PresetManager::findFactoryPreset(const juce::String& presetId)
{
    const auto& presets = getFactoryPresets();
    for (const auto& preset : presets)
    {
        if (preset.presetId == presetId)
            return &preset;
    }
    return nullptr;
}

bool PresetManager::parameterValueToVariant(const juce::String& parameterId,
                                            const juce::var& value,
                                            juce::var& outValue)
{
    if (ParameterIDs::isBooleanId(parameterId))
    {
        outValue = value ? true : false;
        return true;
    }

    if (ParameterIDs::isChoiceId(parameterId))
    {
        if (value.isInt() || value.isDouble())
        {
            outValue = clampChoiceValue(parameterId, static_cast<int>(static_cast<double>(value)));
            return true;
        }
        if (value.isString())
        {
            const auto stringValue = value.toString();
            const auto choiceLabels = ParameterIDs::getChoiceLabels(parameterId);
            const int index = choiceLabels.indexOf(stringValue);
            if (index >= 0)
            {
                outValue = index;
                return true;
            }
        }
        return false;
    }

    if (value.isDouble() || value.isInt())
    {
        outValue = clampValue(parameterId, value);
        return true;
    }

    return false;
}

juce::var PresetManager::clampValue(const juce::String& parameterId, const juce::var& value)
{
    const auto range = ParameterIDs::getParameterRange(parameterId);
    const auto floatValue = static_cast<float>(static_cast<double>(value));
    const auto clamped = juce::jlimit(range.start, range.end, floatValue);
    return clamped;
}

bool PresetManager::isValidChoice(const juce::String& parameterId, int intValue)
{
    const auto choiceLabels = ParameterIDs::getChoiceLabels(parameterId);
    return intValue >= 0 && intValue < choiceLabels.size();
}

int PresetManager::clampChoiceValue(const juce::String& parameterId, int intValue)
{
    const auto choiceLabels = ParameterIDs::getChoiceLabels(parameterId);
    return juce::jlimit(0, choiceLabels.size() - 1, intValue);
}

juce::StringArray PresetManager::getAllPresetIds(const juce::StringArray& userPresetIds)
{
    auto ids = getFactoryPresetIds();
    for (const auto& id : userPresetIds)
        ids.add(id);
    return ids;
}

juce::ValueTree PresetManager::createUserPresetTree(const juce::String& presetId,
                                                    const juce::String& presetName,
                                                    const juce::String& genreId,
                                                    const juce::String& intensityModeId,
                                                    const std::map<juce::String, juce::var>& values,
                                                    const juce::String& fileName)
{
    juce::ValueTree presetTree(userPresetTreeType);
    presetTree.setProperty(StatePropertyIDs::presetId, presetId, nullptr);
    presetTree.setProperty(StatePropertyIDs::presetName, presetName, nullptr);
    presetTree.setProperty(StatePropertyIDs::genreId, genreId, nullptr);
    presetTree.setProperty(StatePropertyIDs::intensityModeId, intensityModeId, nullptr);
    if (!fileName.isEmpty())
        presetTree.setProperty(StatePropertyIDs::presetFileName, fileName, nullptr);

    for (const auto& [id, value] : values)
    {
        juce::var validated;
        if (parameterValueToVariant(id, value, validated))
            presetTree.setProperty(id, validated, nullptr);
    }

    return presetTree;
}

juce::StringArray PresetManager::getUserPresetIdsFromState(const juce::ValueTree& rootState)
{
    juce::StringArray ids;
    for (int i = 0; i < rootState.getNumChildren(); ++i)
    {
        const auto child = rootState.getChild(i);
        if (child.getType() == userPresetTreeType)
            ids.add(child.getProperty(StatePropertyIDs::presetId, {}).toString());
    }
    return ids;
}

PresetManager::Preset PresetManager::createPresetFromTree(const juce::ValueTree& presetTree)
{
    Preset preset;
    preset.presetId = presetTree.getProperty(StatePropertyIDs::presetId, {}).toString();
    preset.presetName = presetTree.getProperty(StatePropertyIDs::presetName, {}).toString();
    preset.isFactory = false;
    preset.genre = presetTree.getProperty(StatePropertyIDs::genreId, {}).toString();
    preset.intensityMode = presetTree.getProperty(StatePropertyIDs::intensityModeId, {}).toString();

    for (const auto& id : ParameterIDs::allParameterIds)
    {
        if (presetTree.hasProperty(id))
            preset.values[id] = presetTree.getProperty(id);
    }

    return preset;
}

bool PresetManager::validateStateTree(juce::ValueTree& stateTree)
{
    for (const auto& id : ParameterIDs::allParameterIds)
    {
        if (stateTree.hasProperty(id))
        {
            const auto varValue = stateTree.getProperty(id);
            if (varValue.isDouble() && (std::isnan(static_cast<double>(varValue)) || std::isinf(static_cast<double>(varValue))))
            {
                stateTree.setProperty(id, ParameterIDs::getDefaultValue(id), nullptr);
                continue;
            }

            juce::var validated;
            if (parameterValueToVariant(id, varValue, validated))
            {
                stateTree.setProperty(id, validated, nullptr);
            }
            else
            {
                stateTree.setProperty(id, ParameterIDs::getDefaultValue(id), nullptr);
            }
        }
        else
        {
            stateTree.setProperty(id, ParameterIDs::getDefaultValue(id), nullptr);
        }
    }

    if (!stateTree.hasProperty(StatePropertyIDs::presetSchemaVersion))
        stateTree.setProperty(StatePropertyIDs::presetSchemaVersion, PluginInfo::presetSchemaVersion, nullptr);
    else if (static_cast<int>(stateTree.getProperty(StatePropertyIDs::presetSchemaVersion, 0)) != PluginInfo::presetSchemaVersion)
        stateTree.setProperty(StatePropertyIDs::presetSchemaVersion, PluginInfo::presetSchemaVersion, nullptr);

    if (!stateTree.hasProperty(StatePropertyIDs::currentPresetId) || !isKnownPresetId(stateTree.getProperty(StatePropertyIDs::currentPresetId, {}).toString(), stateTree))
        stateTree.setProperty(StatePropertyIDs::currentPresetId, getFactoryPresets().front().presetId, nullptr);

    for (int i = 0; i < stateTree.getNumChildren(); ++i)
    {
        auto child = stateTree.getChild(i);
        if (child.getType() != userPresetTreeType)
            continue;
        if (!validateUserPresetTree(child))
            stateTree.removeChild(i, nullptr);
    }

    return true;
}

bool PresetManager::validateUserPresetTree(juce::ValueTree& presetTree)
{
    const auto presetId = presetTree.getProperty(StatePropertyIDs::presetId, {}).toString();
    const auto presetName = presetTree.getProperty(StatePropertyIDs::presetName, {}).toString();
    if (presetId.isEmpty() || presetName.isEmpty())
        return false;

    const auto genreId = presetTree.getProperty(StatePropertyIDs::genreId, {}).toString();
    if (ParameterIDs::getGenreIndex(genreId) < 0)
        presetTree.setProperty(StatePropertyIDs::genreId, ParameterIDs::genreIds[0], nullptr);

    const auto intensityId = presetTree.getProperty(StatePropertyIDs::intensityModeId, {}).toString();
    if (ParameterIDs::getIntensityModeIndex(intensityId) < 0)
        presetTree.setProperty(StatePropertyIDs::intensityModeId, ParameterIDs::intensityModeIds[1], nullptr);

    for (const auto& id : ParameterIDs::allParameterIds)
    {
        if (presetTree.hasProperty(id))
        {
            const auto varValue = presetTree.getProperty(id);
            if (varValue.isDouble() && (std::isnan(static_cast<double>(varValue)) || std::isinf(static_cast<double>(varValue))))
            {
                presetTree.setProperty(id, ParameterIDs::getDefaultValue(id), nullptr);
                continue;
            }

            juce::var validated;
            if (parameterValueToVariant(id, varValue, validated))
                presetTree.setProperty(id, validated, nullptr);
            else
                presetTree.setProperty(id, ParameterIDs::getDefaultValue(id), nullptr);
        }
        else
        {
            presetTree.setProperty(id, ParameterIDs::getDefaultValue(id), nullptr);
        }
    }

    const auto fileName = presetTree.getProperty(StatePropertyIDs::presetFileName, {}).toString();
    if (!fileName.isEmpty() && !isSafePresetFileName(fileName))
        presetTree.removeProperty(StatePropertyIDs::presetFileName, nullptr);

    return true;
}

void PresetManager::ensurePresetSchemaVersion(juce::ValueTree& stateTree)
{
    stateTree.setProperty(StatePropertyIDs::presetSchemaVersion, PluginInfo::presetSchemaVersion, nullptr);
}

void PresetManager::ensureCurrentPresetId(juce::ValueTree& stateTree)
{
    if (!stateTree.hasProperty(StatePropertyIDs::currentPresetId) || !isKnownPresetId(stateTree.getProperty(StatePropertyIDs::currentPresetId, {}).toString(), stateTree))
        stateTree.setProperty(StatePropertyIDs::currentPresetId, getFactoryPresets().front().presetId, nullptr);
}

bool PresetManager::isKnownPresetId(const juce::String& presetId, const juce::ValueTree& stateTree)
{
    if (findFactoryPreset(presetId) != nullptr)
        return true;

    const auto userPresetIds = getUserPresetIdsFromState(stateTree);
    return userPresetIds.contains(presetId);
}

bool PresetManager::applyPresetValues(const Preset& preset)
{
    for (const auto& [id, value] : preset.values)
    {
        juce::var validated;
        if (!parameterValueToVariant(id, value, validated))
            continue;

        if (auto* parameter = parameters.getParameter(id))
        {
            const auto rawValue = static_cast<float>(static_cast<double>(validated));
            parameter->setValueNotifyingHost(parameter->convertTo0to1(rawValue));
        }
    }

    parameters.state.setProperty(StatePropertyIDs::currentPresetId, preset.presetId, nullptr);
    return true;
}

bool PresetManager::applyStatePreset(const juce::ValueTree& presetTree)
{
    const auto preset = createPresetFromTree(presetTree);
    return applyPresetValues(preset);
}

juce::StringArray PresetManager::getFactoryPresetIds()
{
    juce::StringArray ids;
    for (const auto& preset : getFactoryPresets())
        ids.add(preset.presetId);
    return ids;
}
