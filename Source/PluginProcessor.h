#pragma once

#include <JuceHeader.h>
#include "PluginParameters.h"
#include "PresetManager.h"

class SoraSleepMasterAudioProcessorEditor;

class SoraSleepMasterAudioProcessor : public juce::AudioProcessor
{
public:
    SoraSleepMasterAudioProcessor();
    ~SoraSleepMasterAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return PluginInfo::pluginName; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    bool saveUserPreset(const juce::String& presetName, juce::String& outPresetId);
    bool renameUserPreset(const juce::String& presetId, const juce::String& newName);
    bool deleteUserPreset(const juce::String& presetId);
    bool loadPreset(const juce::String& presetId);
    bool nextPreset();
    bool previousPreset();
    juce::String getCurrentPresetId() const;
    juce::String getCurrentPresetName() const;
    juce::StringArray getAvailablePresetIds() const;
    juce::StringArray getAvailablePresetNames() const;
    bool isUserPreset(const juce::String& presetId) const;
    float getOutputPeakLevel() const;
    float getOutputRmsLevel() const;
    float getGainReductionDb() const;

    juce::AudioProcessorValueTreeState parameters;

private:
    void updateOutputMeter(const juce::AudioBuffer<float>& buffer);
    void resetToneState();
    void resetDetailedToneState();
    void resetSmoothedValues();
    void updateSmoothedTargets();
    float processToneSample(float input, int channelIndex, float toneAmount);
    float processDetailedToneSample(float input, int channelIndex);
    void resetPunchState();
    float processPunchSample(float input, int channelIndex, float punchAmount);
    static float processWarmthSample(float input, float warmthAmount);
    static void processStereoWidthSample(float& left, float& right, float widthAmount);
    static float processLoudnessSample(float input, float loudnessAmount);
    void processStereoImageDetails(float& left, float& right) const;
    static float processExciterSample(float input, float oddAmount, float evenAmount, float analogAmount);
    float processAiArtifactRepairSample(float input, int channelIndex, float deEsserAmount, float deChirpAmount, float mudAmount);
    float processCutFilters(float input, int channelIndex);
    float processGlueCompressorSample(float input, int channelIndex, float glueAmount);
    float processMultibandTightnessSample(float input, int channelIndex, float amount);
    void resetLimiterState();
    void processLimiterFrame(float* frameSamples, int numChannels, float driveAmount, float ceilingDb, float& gainReductionDb);
    void processLatencyDelayFrame(float* frameSamples, int numChannels);
    float estimateTruePeakMagnitude(float input, int channelIndex);
    float estimateOutputTruePeakMagnitude(float input, int channelIndex);
    static float estimateTruePeakMagnitudeForState(float input, float& p0, float& p1, float& p2, int& samplesSeen);
    static float getOnePoleCoefficient(float cutoffHz, double sampleRate);

    PresetManager presetManager;
    double currentSampleRate = 44100.0;
    std::array<float, 2> toneLowpassState {};
    std::array<float, 2> detailLowState {};
    std::array<float, 2> detailLowMidState {};
    std::array<float, 2> detailHighMidState {};
    std::array<float, 2> cutHighPassPreviousInput {};
    std::array<float, 2> cutHighPassPreviousOutput {};
    std::array<float, 2> cutLowPassPreviousOutput {};
    std::array<float, 2> artifactLowState {};
    std::array<float, 2> artifactMudState {};
    std::array<float, 2> artifactPresenceState {};
    std::array<float, 2> artifactSizzleState {};
    std::array<float, 2> artifactAirState {};
    std::array<float, 2> artifactFullEnvelope {};
    std::array<float, 2> artifactMudEnvelope {};
    std::array<float, 2> artifactEssEnvelope {};
    std::array<float, 2> artifactChirpEnvelope {};
    std::array<float, 2> punchEnvelopeState {};
    std::array<float, 2> glueEnvelopeState {};
    std::array<float, 2> multibandLowState {};
    std::array<float, 2> multibandMidState {};
    std::array<float, 2> limiterEnvelopeState {};
    std::array<float, 2> limiterTruePeakP0 {};
    std::array<float, 2> limiterTruePeakP1 {};
    std::array<float, 2> limiterTruePeakP2 {};
    std::array<int, 2> limiterTruePeakSamplesSeen {};
    std::array<float, 2> limiterOutputTruePeakP0 {};
    std::array<float, 2> limiterOutputTruePeakP1 {};
    std::array<float, 2> limiterOutputTruePeakP2 {};
    std::array<int, 2> limiterOutputTruePeakSamplesSeen {};
    std::array<std::vector<float>, 2> limiterDelayBuffers {};
    std::array<int, 2> limiterDelayWritePositions {};
    int limiterDelaySamples = 0;
    juce::Random noiseGenerator;
    juce::SmoothedValue<float> inputGainSmoothed;
    juce::SmoothedValue<float> outputGainSmoothed;
    juce::SmoothedValue<float> toneSmoothed;
    juce::SmoothedValue<float> punchSmoothed;
    juce::SmoothedValue<float> warmthSmoothed;
    juce::SmoothedValue<float> widthSmoothed;
    juce::SmoothedValue<float> loudnessSmoothed;
    std::atomic<float> outputPeakLevel { 0.0f };
    std::atomic<float> outputRmsLevel { 0.0f };
    std::atomic<float> gainReductionDb { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoraSleepMasterAudioProcessor)
};
