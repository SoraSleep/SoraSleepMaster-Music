#include "PluginProcessor.h"
#include "PluginEditor.h"

SoraSleepMasterAudioProcessor::SoraSleepMasterAudioProcessor()
    : AudioProcessor(
          BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", ParameterIDs::createParameterLayout()),
      presetManager(parameters)
{
    presetManager.initializeState();
    resetLimiterState();
    setLatencySamples(limiterDelaySamples);
}

void SoraSleepMasterAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    resetToneState();
    resetDetailedToneState();
    resetPunchState();
    glueEnvelopeState.fill(0.0f);
    multibandLowState.fill(0.0f);
    multibandMidState.fill(0.0f);
    resetLimiterState();
    setLatencySamples(limiterDelaySamples);
    resetSmoothedValues();
}

void SoraSleepMasterAudioProcessor::releaseResources()
{
    resetToneState();
    resetDetailedToneState();
    resetPunchState();
    glueEnvelopeState.fill(0.0f);
    multibandLowState.fill(0.0f);
    multibandMidState.fill(0.0f);
    resetLimiterState();
}

bool SoraSleepMasterAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SoraSleepMasterAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    const auto bypass = parameters.getRawParameterValue(ParameterIDs::bypass)->load() > 0.5f;
    const auto processingEnabled = parameters.getRawParameterValue(ParameterIDs::processingEnabled)->load() > 0.5f;

    if (bypass || !processingEnabled)
    {
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            float latencyFrame[2] {};
            const auto frameChannels = juce::jmin(buffer.getNumChannels(), 2);
            for (int channel = 0; channel < frameChannels; ++channel)
                latencyFrame[channel] = buffer.getSample(channel, sample);

            processLatencyDelayFrame(latencyFrame, frameChannels);

            for (int channel = 0; channel < frameChannels; ++channel)
                buffer.setSample(channel, sample, latencyFrame[channel]);
        }

        updateOutputMeter(buffer);
        return;
    }

    updateSmoothedTargets();
    const auto lowCut = parameters.getRawParameterValue(ParameterIDs::lowCutEnabled)->load() > 0.5f;
    const auto highCut = parameters.getRawParameterValue(ParameterIDs::highCutEnabled)->load() > 0.5f;
    const auto mudAmount = parameters.getRawParameterValue(ParameterIDs::mudTrim)->load();
    const auto deEsserAmount = parameters.getRawParameterValue(ParameterIDs::deEsser)->load();
    const auto deChirpAmount = parameters.getRawParameterValue(ParameterIDs::deChirp)->load();
    const auto oddExciterAmount = parameters.getRawParameterValue(ParameterIDs::oddExciter)->load();
    const auto evenExciterAmount = parameters.getRawParameterValue(ParameterIDs::evenExciter)->load();
    const auto analogLifeAmount = parameters.getRawParameterValue(ParameterIDs::analogLife)->load();
    const auto tapeHissAmount = parameters.getRawParameterValue(ParameterIDs::tapeHiss)->load();
    const auto glueAmount = parameters.getRawParameterValue(ParameterIDs::glueAmount)->load();
    const auto multibandTightness = parameters.getRawParameterValue(ParameterIDs::multibandTightness)->load();
    const auto maximizerEnabled = parameters.getRawParameterValue(ParameterIDs::maximizerEnabled)->load() > 0.5f;
    const auto limiterDrive = parameters.getRawParameterValue(ParameterIDs::limiterDrive)->load();
    const auto limiterCeilingDb = parameters.getRawParameterValue(ParameterIDs::limiterCeilingDb)->load();
    float blockGainReductionDb = 0.0f;

    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        const auto inputGain = inputGainSmoothed.getNextValue();
        const auto outputGain = outputGainSmoothed.getNextValue();
        const auto toneAmount = toneSmoothed.getNextValue();
        const auto punchAmount = punchSmoothed.getNextValue();
        const auto warmthAmount = warmthSmoothed.getNextValue();
        const auto widthAmount = widthSmoothed.getNextValue();
        const auto loudnessAmount = loudnessSmoothed.getNextValue();

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            auto* samples = buffer.getWritePointer(channel);
            auto value = samples[sample] * inputGain;

            if (lowCut || highCut)
                value = processCutFilters(value, channel);

            value = processDetailedToneSample(value, channel);

            if (std::abs(toneAmount) > 0.0001f)
                value = processToneSample(value, channel, toneAmount);

            if (deEsserAmount > 0.0001f || deChirpAmount > 0.0001f || mudAmount < -0.0001f)
                value = processAiArtifactRepairSample(value, channel, deEsserAmount, deChirpAmount, mudAmount);

            if (std::abs(punchAmount) > 0.0001f)
                value = processPunchSample(value, channel, punchAmount);

            if (std::abs(warmthAmount) > 0.0001f)
                value = processWarmthSample(value, warmthAmount);

            if (glueAmount > 0.0001f)
                value = processGlueCompressorSample(value, channel, glueAmount);

            if (multibandTightness > 0.0001f)
                value = processMultibandTightnessSample(value, channel, multibandTightness);

            if (oddExciterAmount > 0.0001f || evenExciterAmount > 0.0001f || analogLifeAmount > 0.0001f)
                value = processExciterSample(value, oddExciterAmount, evenExciterAmount, analogLifeAmount);

            if (tapeHissAmount > 0.0001f)
            {
                const auto signalGate = juce::jlimit(0.0f, 1.0f, std::abs(value) * 4.0f);
                value += (noiseGenerator.nextFloat() * 2.0f - 1.0f) * tapeHissAmount * 0.00035f * signalGate;
            }

            samples[sample] = value;
        }

        if (buffer.getNumChannels() >= 2)
        {
            auto* left = buffer.getWritePointer(0);
            auto* right = buffer.getWritePointer(1);
            if (std::abs(widthAmount) > 0.0001f)
                processStereoWidthSample(left[sample], right[sample], widthAmount);
            processStereoImageDetails(left[sample], right[sample]);
        }

        float limiterFrame[2] {};
        const auto frameChannels = juce::jmin(buffer.getNumChannels(), 2);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            auto* samples = buffer.getWritePointer(channel);
            if (std::abs(loudnessAmount) > 0.0001f)
                samples[sample] = processLoudnessSample(samples[sample], loudnessAmount);

            samples[sample] *= outputGain;
            if (channel < frameChannels)
                limiterFrame[channel] = samples[sample];
        }

        if ((maximizerEnabled || limiterDrive > 0.0001f) && frameChannels > 0)
        {
            float sampleReductionDb = 0.0f;
            processLimiterFrame(limiterFrame, frameChannels, limiterDrive, limiterCeilingDb, sampleReductionDb);
            blockGainReductionDb = juce::jmin(blockGainReductionDb, sampleReductionDb);

            for (int channel = 0; channel < frameChannels; ++channel)
                buffer.setSample(channel, sample, limiterFrame[channel]);
        }
        else if (frameChannels > 0)
        {
            processLatencyDelayFrame(limiterFrame, frameChannels);

            for (int channel = 0; channel < frameChannels; ++channel)
                buffer.setSample(channel, sample, limiterFrame[channel]);
        }
    }

    gainReductionDb.store(blockGainReductionDb);
    updateOutputMeter(buffer);
}

void SoraSleepMasterAudioProcessor::updateOutputMeter(const juce::AudioBuffer<float>& buffer)
{
    float peak = 0.0f;
    double squareTotal = 0.0;
    int sampleCount = 0;

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const auto value = buffer.getSample(channel, sample);
            peak = std::max(peak, std::abs(value));
            squareTotal += static_cast<double>(value) * static_cast<double>(value);
            ++sampleCount;
        }
    }

    outputPeakLevel.store(peak);
    outputRmsLevel.store(sampleCount > 0 ? static_cast<float>(std::sqrt(squareTotal / sampleCount)) : 0.0f);
}

void SoraSleepMasterAudioProcessor::resetToneState()
{
    toneLowpassState.fill(0.0f);
}

void SoraSleepMasterAudioProcessor::resetDetailedToneState()
{
    detailLowState.fill(0.0f);
    detailLowMidState.fill(0.0f);
    detailHighMidState.fill(0.0f);
    cutHighPassPreviousInput.fill(0.0f);
    cutHighPassPreviousOutput.fill(0.0f);
    cutLowPassPreviousOutput.fill(0.0f);
    artifactLowState.fill(0.0f);
    artifactMudState.fill(0.0f);
    artifactPresenceState.fill(0.0f);
    artifactSizzleState.fill(0.0f);
    artifactAirState.fill(0.0f);
    artifactFullEnvelope.fill(0.0f);
    artifactMudEnvelope.fill(0.0f);
    artifactEssEnvelope.fill(0.0f);
    artifactChirpEnvelope.fill(0.0f);
}

void SoraSleepMasterAudioProcessor::resetSmoothedValues()
{
    constexpr auto smoothingTimeSeconds = 0.02;

    for (auto* value : { &inputGainSmoothed, &outputGainSmoothed, &toneSmoothed, &punchSmoothed, &warmthSmoothed, &widthSmoothed, &loudnessSmoothed })
        value->reset(currentSampleRate, smoothingTimeSeconds);

    inputGainSmoothed.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(parameters.getRawParameterValue(ParameterIDs::inputGainDb)->load()));
    outputGainSmoothed.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(parameters.getRawParameterValue(ParameterIDs::outputGainDb)->load()));
    toneSmoothed.setCurrentAndTargetValue(parameters.getRawParameterValue(ParameterIDs::toneMacro)->load());
    punchSmoothed.setCurrentAndTargetValue(parameters.getRawParameterValue(ParameterIDs::punchMacro)->load());
    warmthSmoothed.setCurrentAndTargetValue(parameters.getRawParameterValue(ParameterIDs::warmthMacro)->load());
    widthSmoothed.setCurrentAndTargetValue(parameters.getRawParameterValue(ParameterIDs::widthMacro)->load());
    loudnessSmoothed.setCurrentAndTargetValue(parameters.getRawParameterValue(ParameterIDs::loudnessMacro)->load());
}

void SoraSleepMasterAudioProcessor::updateSmoothedTargets()
{
    inputGainSmoothed.setTargetValue(juce::Decibels::decibelsToGain(parameters.getRawParameterValue(ParameterIDs::inputGainDb)->load()));
    outputGainSmoothed.setTargetValue(juce::Decibels::decibelsToGain(parameters.getRawParameterValue(ParameterIDs::outputGainDb)->load()));
    toneSmoothed.setTargetValue(parameters.getRawParameterValue(ParameterIDs::toneMacro)->load());
    punchSmoothed.setTargetValue(parameters.getRawParameterValue(ParameterIDs::punchMacro)->load());
    warmthSmoothed.setTargetValue(parameters.getRawParameterValue(ParameterIDs::warmthMacro)->load());
    widthSmoothed.setTargetValue(parameters.getRawParameterValue(ParameterIDs::widthMacro)->load());
    loudnessSmoothed.setTargetValue(parameters.getRawParameterValue(ParameterIDs::loudnessMacro)->load());
}

float SoraSleepMasterAudioProcessor::processToneSample(float input, int channelIndex, float toneAmount)
{
    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(toneLowpassState.size()) - 1, channelIndex));
    const auto cutoffHz = 1200.0f;
    const auto coefficient = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * cutoffHz / static_cast<float>(currentSampleRate));

    auto& lowState = toneLowpassState[stateIndex];
    lowState += coefficient * (input - lowState);

    const auto low = lowState;
    const auto high = input - low;
    const auto lowGainDb = toneAmount < 0.0f ? -toneAmount * 3.0f : -toneAmount * 1.5f;
    const auto highGainDb = toneAmount > 0.0f ? toneAmount * 3.0f : toneAmount * 1.5f;

    return low * juce::Decibels::decibelsToGain(lowGainDb)
        + high * juce::Decibels::decibelsToGain(highGainDb);
}

float SoraSleepMasterAudioProcessor::processDetailedToneSample(float input, int channelIndex)
{
    const auto bassAmount = parameters.getRawParameterValue(ParameterIDs::bassTrim)->load();
    const auto mudAmount = parameters.getRawParameterValue(ParameterIDs::mudTrim)->load();
    const auto midAmount = parameters.getRawParameterValue(ParameterIDs::midTrim)->load();
    const auto trebleAmount = parameters.getRawParameterValue(ParameterIDs::trebleTrim)->load();

    if (std::abs(bassAmount) < 0.0001f
        && std::abs(mudAmount) < 0.0001f
        && std::abs(midAmount) < 0.0001f
        && std::abs(trebleAmount) < 0.0001f)
        return input;

    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(detailLowState.size()) - 1, channelIndex));
    const auto lowCoeff = getOnePoleCoefficient(150.0f, currentSampleRate);
    const auto lowMidCoeff = getOnePoleCoefficient(520.0f, currentSampleRate);
    const auto highMidCoeff = getOnePoleCoefficient(4200.0f, currentSampleRate);

    detailLowState[stateIndex] += lowCoeff * (input - detailLowState[stateIndex]);
    detailLowMidState[stateIndex] += lowMidCoeff * (input - detailLowMidState[stateIndex]);
    detailHighMidState[stateIndex] += highMidCoeff * (input - detailHighMidState[stateIndex]);

    const auto low = detailLowState[stateIndex];
    const auto mud = detailLowMidState[stateIndex] - detailLowState[stateIndex];
    const auto mid = detailHighMidState[stateIndex] - detailLowMidState[stateIndex];
    const auto high = input - detailHighMidState[stateIndex];

    const auto lowGain = juce::Decibels::decibelsToGain(bassAmount * 5.0f);
    const auto mudGain = juce::Decibels::decibelsToGain(mudAmount * 4.0f);
    const auto midGain = juce::Decibels::decibelsToGain(midAmount * 4.0f);
    const auto highGain = juce::Decibels::decibelsToGain(trebleAmount * 5.0f);

    return low * lowGain + mud * mudGain + mid * midGain + high * highGain;
}

void SoraSleepMasterAudioProcessor::resetPunchState()
{
    punchEnvelopeState.fill(0.0f);
}

float SoraSleepMasterAudioProcessor::processPunchSample(float input, int channelIndex, float punchAmount)
{
    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(punchEnvelopeState.size()) - 1, channelIndex));
    const auto releaseHz = 35.0f;
    const auto coefficient = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * releaseHz / static_cast<float>(currentSampleRate));

    auto& envelope = punchEnvelopeState[stateIndex];
    envelope += coefficient * (input - envelope);

    const auto transient = input - envelope;
    const auto transientGain = punchAmount >= 0.0f ? punchAmount * 0.26f : punchAmount * 0.24f;
    return input + transient * transientGain;
}

float SoraSleepMasterAudioProcessor::processWarmthSample(float input, float warmthAmount)
{
    if (warmthAmount <= 0.0f)
        return input * juce::Decibels::decibelsToGain(warmthAmount * 0.6f);

    const auto drive = 1.0f + warmthAmount * 0.55f;
    const auto saturated = std::tanh(input * drive) / std::tanh(drive);
    const auto blend = warmthAmount * 0.10f;
    return input + (saturated - input) * blend;
}

void SoraSleepMasterAudioProcessor::processStereoWidthSample(float& left, float& right, float widthAmount)
{
    const auto sideGain = widthAmount >= 0.0f ? 1.0f + widthAmount * 0.75f : 1.0f + widthAmount;
    const auto compensation = juce::Decibels::decibelsToGain(-std::max(0.0f, widthAmount) * 0.8f);
    const auto mid = (left + right) * 0.5f;
    const auto side = (left - right) * 0.5f * sideGain;
    left = (mid + side) * compensation;
    right = (mid - side) * compensation;
}

float SoraSleepMasterAudioProcessor::processLoudnessSample(float input, float loudnessAmount)
{
    const auto gainDb = loudnessAmount >= 0.0f ? loudnessAmount * 2.2f : loudnessAmount * 2.0f;
    return input * juce::Decibels::decibelsToGain(gainDb);
}

void SoraSleepMasterAudioProcessor::processStereoImageDetails(float& left, float& right) const
{
    const auto monoLowAmount = parameters.getRawParameterValue(ParameterIDs::monoLow)->load();
    const auto monoHighAmount = parameters.getRawParameterValue(ParameterIDs::monoHigh)->load();
    const auto monoBlend = juce::jlimit(0.0f, 0.85f, monoLowAmount * 0.38f + monoHighAmount * 0.18f);

    if (monoBlend <= 0.0001f)
        return;

    const auto mid = (left + right) * 0.5f;
    left = left * (1.0f - monoBlend) + mid * monoBlend;
    right = right * (1.0f - monoBlend) + mid * monoBlend;
}

float SoraSleepMasterAudioProcessor::processExciterSample(float input, float oddAmount, float evenAmount, float analogAmount)
{
    auto value = input;

    if (analogAmount > 0.0001f)
    {
        const auto drive = 1.0f + analogAmount * 0.50f;
        const auto driven = std::tanh(value * drive) / std::tanh(drive);
        value += (driven - value) * analogAmount * 0.05f;
    }

    if (oddAmount > 0.0001f)
        value += (std::tanh(value * 1.5f) - value) * oddAmount * 0.025f;

    if (evenAmount > 0.0001f)
        value += (value * value) * (value >= 0.0f ? 1.0f : -1.0f) * evenAmount * 0.010f;

    return juce::jlimit(-1.2f, 1.2f, value);
}

float SoraSleepMasterAudioProcessor::processAiArtifactRepairSample(float input,
                                                                   int channelIndex,
                                                                   float deEsserAmount,
                                                                   float deChirpAmount,
                                                                   float mudAmount)
{
    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(artifactLowState.size()) - 1, channelIndex));
    const auto lowCoeff = getOnePoleCoefficient(180.0f, currentSampleRate);
    const auto mudCoeff = getOnePoleCoefficient(680.0f, currentSampleRate);
    const auto presenceCoeff = getOnePoleCoefficient(4800.0f, currentSampleRate);
    const auto sizzleCoeff = getOnePoleCoefficient(8300.0f, currentSampleRate);
    const auto airCoeff = getOnePoleCoefficient(13200.0f, currentSampleRate);

    artifactLowState[stateIndex] += lowCoeff * (input - artifactLowState[stateIndex]);
    artifactMudState[stateIndex] += mudCoeff * (input - artifactMudState[stateIndex]);
    artifactPresenceState[stateIndex] += presenceCoeff * (input - artifactPresenceState[stateIndex]);
    artifactSizzleState[stateIndex] += sizzleCoeff * (input - artifactSizzleState[stateIndex]);
    artifactAirState[stateIndex] += airCoeff * (input - artifactAirState[stateIndex]);

    const auto low = artifactLowState[stateIndex];
    const auto mud = artifactMudState[stateIndex] - artifactLowState[stateIndex];
    const auto body = artifactPresenceState[stateIndex] - artifactMudState[stateIndex];
    const auto ess = artifactSizzleState[stateIndex] - artifactPresenceState[stateIndex];
    const auto chirp = artifactAirState[stateIndex] - artifactSizzleState[stateIndex];
    const auto air = input - artifactAirState[stateIndex];

    const auto envCoeff = getOnePoleCoefficient(55.0f, currentSampleRate);
    artifactFullEnvelope[stateIndex] += envCoeff * (std::abs(input) - artifactFullEnvelope[stateIndex]);
    artifactMudEnvelope[stateIndex] += envCoeff * (std::abs(mud) - artifactMudEnvelope[stateIndex]);
    artifactEssEnvelope[stateIndex] += envCoeff * (std::abs(ess) - artifactEssEnvelope[stateIndex]);
    artifactChirpEnvelope[stateIndex] += envCoeff * (std::abs(chirp) + std::abs(air) * 0.65f - artifactChirpEnvelope[stateIndex]);

    const auto fullEnvelope = juce::jmax(artifactFullEnvelope[stateIndex], 0.00001f);
    const auto mudActivity = juce::jlimit(0.0f, 1.0f, artifactMudEnvelope[stateIndex] / (fullEnvelope * 0.66f) - 0.55f);
    const auto essActivity = juce::jlimit(0.0f, 1.0f, artifactEssEnvelope[stateIndex] / (fullEnvelope * 0.26f) - 0.25f);
    const auto chirpActivity = juce::jlimit(0.0f, 1.0f, artifactChirpEnvelope[stateIndex] / (fullEnvelope * 0.18f) - 0.20f);

    const auto dynamicMudCutDb = mudAmount < 0.0f ? -std::abs(mudAmount) * mudActivity * 4.5f : 0.0f;
    const auto dynamicEssCutDb = -deEsserAmount * essActivity * 12.0f;
    const auto dynamicChirpCutDb = -deChirpAmount * chirpActivity * 16.0f;
    const auto dynamicAirCutDb = -deChirpAmount * chirpActivity * 6.0f;

    const auto mudGain = juce::Decibels::decibelsToGain(dynamicMudCutDb);
    const auto essGain = juce::Decibels::decibelsToGain(dynamicEssCutDb);
    const auto chirpGain = juce::Decibels::decibelsToGain(dynamicChirpCutDb);
    const auto airGain = juce::Decibels::decibelsToGain(dynamicAirCutDb);

    return low + mud * mudGain + body + ess * essGain + chirp * chirpGain + air * airGain;
}

float SoraSleepMasterAudioProcessor::processCutFilters(float input, int channelIndex)
{
    auto value = input;
    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(cutHighPassPreviousInput.size()) - 1, channelIndex));

    if (parameters.getRawParameterValue(ParameterIDs::lowCutEnabled)->load() > 0.5f)
    {
        const auto coefficient = 0.995f;
        const auto filtered = coefficient * (cutHighPassPreviousOutput[stateIndex] + value - cutHighPassPreviousInput[stateIndex]);
        cutHighPassPreviousInput[stateIndex] = value;
        cutHighPassPreviousOutput[stateIndex] = filtered;
        value = filtered;
    }

    if (parameters.getRawParameterValue(ParameterIDs::highCutEnabled)->load() > 0.5f)
    {
        const auto coefficient = getOnePoleCoefficient(16500.0f, currentSampleRate);
        cutLowPassPreviousOutput[stateIndex] += coefficient * (value - cutLowPassPreviousOutput[stateIndex]);
        value = cutLowPassPreviousOutput[stateIndex];
    }

    return value;
}

float SoraSleepMasterAudioProcessor::processGlueCompressorSample(float input, int channelIndex, float amount)
{
    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(glueEnvelopeState.size()) - 1, channelIndex));
    const auto attackCoeff = getOnePoleCoefficient(25.0f + amount * 90.0f, currentSampleRate);
    const auto releaseCoeff = getOnePoleCoefficient(3.5f + amount * 9.0f, currentSampleRate);
    auto& envelope = glueEnvelopeState[stateIndex];
    const auto detector = std::abs(input);
    envelope += (detector > envelope ? attackCoeff : releaseCoeff) * (detector - envelope);

    const auto envelopeDb = juce::Decibels::gainToDecibels(juce::jmax(envelope, 0.000001f));
    const auto thresholdDb = -18.0f - amount * 8.0f;
    const auto ratio = 1.0f + amount * 3.5f;
    float gainDb = 0.0f;

    if (envelopeDb > thresholdDb)
    {
        const auto compressedDb = thresholdDb + (envelopeDb - thresholdDb) / ratio;
        gainDb = compressedDb - envelopeDb;
    }

    const auto makeupDb = amount * 0.8f;
    return input * juce::Decibels::decibelsToGain(gainDb + makeupDb);
}

float SoraSleepMasterAudioProcessor::processMultibandTightnessSample(float input, int channelIndex, float amount)
{
    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(multibandLowState.size()) - 1, channelIndex));
    const auto lowCoeff = getOnePoleCoefficient(180.0f, currentSampleRate);
    const auto midCoeff = getOnePoleCoefficient(2400.0f, currentSampleRate);

    multibandLowState[stateIndex] += lowCoeff * (input - multibandLowState[stateIndex]);
    multibandMidState[stateIndex] += midCoeff * (input - multibandMidState[stateIndex]);

    const auto low = multibandLowState[stateIndex];
    const auto lowMid = multibandMidState[stateIndex] - multibandLowState[stateIndex];
    const auto high = input - multibandMidState[stateIndex];

    const auto lowControlled = low * juce::Decibels::decibelsToGain(-amount * 0.9f);
    const auto midTrim = juce::Decibels::decibelsToGain(-amount * 0.9f);
    const auto highLift = juce::Decibels::decibelsToGain(amount * 0.35f);
    return lowControlled + lowMid * midTrim + high * highLift;
}

void SoraSleepMasterAudioProcessor::resetLimiterState()
{
    limiterEnvelopeState.fill(1.0f);
    limiterTruePeakP0.fill(0.0f);
    limiterTruePeakP1.fill(0.0f);
    limiterTruePeakP2.fill(0.0f);
    limiterTruePeakSamplesSeen.fill(0);
    limiterOutputTruePeakP0.fill(0.0f);
    limiterOutputTruePeakP1.fill(0.0f);
    limiterOutputTruePeakP2.fill(0.0f);
    limiterOutputTruePeakSamplesSeen.fill(0);
    limiterDelayWritePositions.fill(0);
    limiterDelaySamples = juce::jlimit(32, 4096, static_cast<int>(std::round(currentSampleRate * 0.0040)));

    for (auto& delayBuffer : limiterDelayBuffers)
        delayBuffer.assign(static_cast<size_t>(limiterDelaySamples), 0.0f);
}

void SoraSleepMasterAudioProcessor::processLimiterFrame(float* frameSamples,
                                                        int numChannels,
                                                        float driveAmount,
                                                        float ceilingDb,
                                                        float& sampleGainReductionDb)
{
    const auto channels = juce::jlimit(1, 2, numChannels);
    const auto driveGain = juce::Decibels::decibelsToGain(driveAmount * 3.0f);
    const auto ceiling = juce::Decibels::decibelsToGain(ceilingDb);
    const auto workingCeiling = ceiling * 0.995f;
    float driven[2] {};
    float detectorMagnitude = 0.0f;

    for (int channel = 0; channel < channels; ++channel)
    {
        driven[channel] = frameSamples[channel] * driveGain;
        detectorMagnitude = juce::jmax(detectorMagnitude, estimateTruePeakMagnitude(driven[channel], channel));
    }

    const auto targetGain = detectorMagnitude > workingCeiling
                                ? juce::jlimit(0.0f, 1.0f, workingCeiling / juce::jmax(detectorMagnitude, 0.000001f))
                                : 1.0f;

    auto& envelope = limiterEnvelopeState[0];
    const auto attackCoeff = getOnePoleCoefficient(180.0f, currentSampleRate);
    const auto releaseCoeff = getOnePoleCoefficient(2.5f + driveAmount * 3.0f, currentSampleRate);
    envelope += (targetGain < envelope ? attackCoeff : releaseCoeff) * (targetGain - envelope);
    envelope = juce::jlimit(0.05f, 1.0f, envelope);

    float framePeak = 0.0f;
    for (int channel = 0; channel < channels; ++channel)
    {
        const auto stateIndex = static_cast<size_t>(channel);
        auto delayed = driven[channel];
        auto& delayBuffer = limiterDelayBuffers[stateIndex];
        if (!delayBuffer.empty())
        {
            auto& writePosition = limiterDelayWritePositions[stateIndex];
            writePosition = juce::jlimit(0, static_cast<int>(delayBuffer.size()) - 1, writePosition);
            delayed = delayBuffer[static_cast<size_t>(writePosition)];
            delayBuffer[static_cast<size_t>(writePosition)] = driven[channel];
            writePosition = (writePosition + 1) % static_cast<int>(delayBuffer.size());
        }

        frameSamples[channel] = delayed * envelope;
        framePeak = juce::jmax(framePeak, std::abs(frameSamples[channel]));
    }

    auto residualGain = 1.0f;
    if (framePeak > workingCeiling)
    {
        residualGain = workingCeiling / juce::jmax(framePeak, 0.000001f);
        for (int channel = 0; channel < channels; ++channel)
            frameSamples[channel] *= residualGain;
    }

    float truePeakGuardGain = 1.0f;
    float outputTruePeak = 0.0f;
    for (int channel = 0; channel < channels; ++channel)
    {
        const auto stateIndex = static_cast<size_t>(channel);
        auto p0 = limiterOutputTruePeakP0[stateIndex];
        auto p1 = limiterOutputTruePeakP1[stateIndex];
        auto p2 = limiterOutputTruePeakP2[stateIndex];
        auto samplesSeen = limiterOutputTruePeakSamplesSeen[stateIndex];
        outputTruePeak = juce::jmax(outputTruePeak,
                                    estimateTruePeakMagnitudeForState(frameSamples[channel], p0, p1, p2, samplesSeen));
    }

    if (outputTruePeak > ceiling)
    {
        truePeakGuardGain = ceiling / juce::jmax(outputTruePeak, 0.000001f);
        for (int channel = 0; channel < channels; ++channel)
            frameSamples[channel] *= truePeakGuardGain;
    }

    for (int channel = 0; channel < channels; ++channel)
        ignoreUnused(estimateOutputTruePeakMagnitude(frameSamples[channel], channel));

    sampleGainReductionDb = juce::Decibels::gainToDecibels(juce::jmax(envelope * residualGain * truePeakGuardGain, 0.000001f));
}

void SoraSleepMasterAudioProcessor::processLatencyDelayFrame(float* frameSamples, int numChannels)
{
    const auto channels = juce::jlimit(1, 2, numChannels);
    for (int channel = 0; channel < channels; ++channel)
    {
        const auto stateIndex = static_cast<size_t>(channel);
        auto& delayBuffer = limiterDelayBuffers[stateIndex];
        if (delayBuffer.empty())
            continue;

        auto& writePosition = limiterDelayWritePositions[stateIndex];
        writePosition = juce::jlimit(0, static_cast<int>(delayBuffer.size()) - 1, writePosition);
        const auto delayed = delayBuffer[static_cast<size_t>(writePosition)];
        delayBuffer[static_cast<size_t>(writePosition)] = frameSamples[channel];
        writePosition = (writePosition + 1) % static_cast<int>(delayBuffer.size());
        frameSamples[channel] = delayed;
    }
}

float SoraSleepMasterAudioProcessor::estimateTruePeakMagnitude(float input, int channelIndex)
{
    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(limiterTruePeakP0.size()) - 1, channelIndex));
    return estimateTruePeakMagnitudeForState(input,
                                             limiterTruePeakP0[stateIndex],
                                             limiterTruePeakP1[stateIndex],
                                             limiterTruePeakP2[stateIndex],
                                             limiterTruePeakSamplesSeen[stateIndex]);
}

float SoraSleepMasterAudioProcessor::estimateOutputTruePeakMagnitude(float input, int channelIndex)
{
    const auto stateIndex = static_cast<size_t>(juce::jlimit(0, static_cast<int>(limiterOutputTruePeakP0.size()) - 1, channelIndex));
    return estimateTruePeakMagnitudeForState(input,
                                             limiterOutputTruePeakP0[stateIndex],
                                             limiterOutputTruePeakP1[stateIndex],
                                             limiterOutputTruePeakP2[stateIndex],
                                             limiterOutputTruePeakSamplesSeen[stateIndex]);
}

float SoraSleepMasterAudioProcessor::estimateTruePeakMagnitudeForState(float input, float& p0, float& p1, float& p2, int& samplesSeen)
{
    const auto x = input;
    auto peak = std::abs(x);

    if (samplesSeen == 0)
    {
        p0 = x;
        ++samplesSeen;
        return peak;
    }

    if (samplesSeen == 1)
    {
        p1 = x;
        ++samplesSeen;
        return peak;
    }

    if (samplesSeen == 2)
    {
        p2 = x;
        ++samplesSeen;
        return peak;
    }

    const auto previous0 = p0;
    const auto previous1 = p1;
    const auto previous2 = p2;
    for (int step = 1; step < 8; ++step)
    {
        const auto t = static_cast<float>(step) / 8.0f;
        const auto t2 = t * t;
        const auto t3 = t2 * t;
        const auto interpolated = 0.5f * ((2.0f * previous1)
                                          + (-previous0 + previous2) * t
                                          + (2.0f * previous0 - 5.0f * previous1 + 4.0f * previous2 - x) * t2
                                          + (-previous0 + 3.0f * previous1 - 3.0f * previous2 + x) * t3);
        peak = juce::jmax(peak, std::abs(interpolated));
    }

    p0 = previous1;
    p1 = previous2;
    p2 = x;
    return peak;
}

float SoraSleepMasterAudioProcessor::getOnePoleCoefficient(float cutoffHz, double sampleRate)
{
    return juce::jlimit(0.0f, 1.0f,
                       1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * cutoffHz / static_cast<float>(sampleRate)));
}

juce::AudioProcessorEditor* SoraSleepMasterAudioProcessor::createEditor()
{
    return new SoraSleepMasterAudioProcessorEditor(*this);
}

void SoraSleepMasterAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty("pluginVersion", PluginInfo::pluginVersion, nullptr);
    state.setProperty("presetSchemaVersion", PluginInfo::presetSchemaVersion, nullptr);

    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void SoraSleepMasterAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState == nullptr)
        return;

    const juce::ValueTree newState = juce::ValueTree::fromXml(*xmlState);
    if (!newState.isValid())
        return;

    presetManager.restoreState(newState);
}

bool SoraSleepMasterAudioProcessor::saveUserPreset(const juce::String& presetName, juce::String& outPresetId)
{
    return presetManager.saveUserPreset(presetName, outPresetId);
}

bool SoraSleepMasterAudioProcessor::renameUserPreset(const juce::String& presetId, const juce::String& newName)
{
    return presetManager.renameUserPreset(presetId, newName);
}

bool SoraSleepMasterAudioProcessor::deleteUserPreset(const juce::String& presetId)
{
    return presetManager.deleteUserPreset(presetId);
}

bool SoraSleepMasterAudioProcessor::loadPreset(const juce::String& presetId)
{
    return presetManager.loadPreset(presetId);
}

bool SoraSleepMasterAudioProcessor::nextPreset()
{
    return presetManager.nextPreset();
}

bool SoraSleepMasterAudioProcessor::previousPreset()
{
    return presetManager.previousPreset();
}

juce::String SoraSleepMasterAudioProcessor::getCurrentPresetId() const
{
    return presetManager.getCurrentPresetId();
}

juce::String SoraSleepMasterAudioProcessor::getCurrentPresetName() const
{
    return presetManager.getCurrentPresetName();
}

juce::StringArray SoraSleepMasterAudioProcessor::getAvailablePresetIds() const
{
    return presetManager.getAvailablePresetIds();
}

juce::StringArray SoraSleepMasterAudioProcessor::getAvailablePresetNames() const
{
    return presetManager.getAvailablePresetNames();
}

bool SoraSleepMasterAudioProcessor::isUserPreset(const juce::String& presetId) const
{
    return presetManager.isUserPreset(presetId);
}

float SoraSleepMasterAudioProcessor::getOutputPeakLevel() const
{
    return outputPeakLevel.load();
}

float SoraSleepMasterAudioProcessor::getOutputRmsLevel() const
{
    return outputRmsLevel.load();
}

float SoraSleepMasterAudioProcessor::getGainReductionDb() const
{
    return gainReductionDb.load();
}
