#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginParameters.h"
#include <iostream>

static void fillTestBuffer(juce::AudioBuffer<float>& buffer)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
            buffer.setSample(channel, sample, static_cast<float>(channel) + sample * 0.001f);
    }
}

static void setParameterValue(juce::AudioProcessorValueTreeState& parameters, const juce::String& parameterId, float value)
{
    if (auto* parameter = parameters.getParameter(parameterId))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

static float calculateMeanAbsoluteValue(const juce::AudioBuffer<float>& buffer)
{
    double total = 0.0;
    int count = 0;

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            total += std::abs(buffer.getSample(channel, sample));
            ++count;
        }
    }

    return count > 0 ? static_cast<float>(total / count) : 0.0f;
}

static float calculateHighBandRms(const juce::AudioBuffer<float>& buffer, float cutoffHz, double sampleRate, int firstSample = 0)
{
    double total = 0.0;
    int count = 0;

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        float lowState = 0.0f;
        const auto coefficient = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * cutoffHz / static_cast<float>(sampleRate));
        for (int sample = juce::jmax(0, firstSample); sample < buffer.getNumSamples(); ++sample)
        {
            const auto value = buffer.getSample(channel, sample);
            lowState += coefficient * (value - lowState);
            const auto high = value - lowState;
            total += static_cast<double>(high) * static_cast<double>(high);
            ++count;
        }
    }

    return count > 0 ? static_cast<float>(std::sqrt(total / static_cast<double>(count))) : 0.0f;
}

static float calculateLowBandRms(const juce::AudioBuffer<float>& buffer, float cutoffHz, double sampleRate, int firstSample = 0)
{
    double total = 0.0;
    int count = 0;

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        float lowState = 0.0f;
        const auto coefficient = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * cutoffHz / static_cast<float>(sampleRate));
        for (int sample = juce::jmax(0, firstSample); sample < buffer.getNumSamples(); ++sample)
        {
            const auto value = buffer.getSample(channel, sample);
            lowState += coefficient * (value - lowState);
            total += static_cast<double>(lowState) * static_cast<double>(lowState);
            ++count;
        }
    }

    return count > 0 ? static_cast<float>(std::sqrt(total / static_cast<double>(count))) : 0.0f;
}

static float estimateInterpolatedTruePeak(const juce::AudioBuffer<float>& buffer, int firstSample = 0)
{
    float truePeak = 0.0f;
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        float p0 = 0.0f;
        float p1 = 0.0f;
        float p2 = 0.0f;
        int samplesSeen = 0;

        for (int sample = juce::jmax(0, firstSample); sample < buffer.getNumSamples(); ++sample)
        {
            const auto x = buffer.getSample(channel, sample);
            truePeak = juce::jmax(truePeak, std::abs(x));

            if (samplesSeen == 0)
            {
                p0 = x;
                ++samplesSeen;
                continue;
            }

            if (samplesSeen == 1)
            {
                p1 = x;
                ++samplesSeen;
                continue;
            }

            if (samplesSeen == 2)
            {
                p2 = x;
                ++samplesSeen;
                continue;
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
                truePeak = juce::jmax(truePeak, std::abs(interpolated));
            }

            p0 = previous1;
            p1 = previous2;
            p2 = x;
        }
    }

    return truePeak;
}

static int getSafeLatencySample(const SoraSleepMasterAudioProcessor& processor, int numSamples, int offset = 0)
{
    return juce::jlimit(0, numSamples - 1, processor.getLatencySamples() + offset);
}

class SoraSleepMasterPluginTests : public juce::UnitTest
{
public:
    SoraSleepMasterPluginTests() : juce::UnitTest("SoraSleep Master plugin tests") {}

    void runTest() override
    {
        testPassthroughAudio();
        testReportsFixedLookaheadLatency();
        testInputOutputGainProcessing();
        testParameterChangesAreSmoothed();
        testOutputMeterTracksSignal();
        testToneMacroTiltsHighFrequencyContent();
        testPunchMacroShapesTransients();
        testWarmthMacroSoftClipsPeaks();
        testWidthMacroChangesStereoDifference();
        testLoudnessMacroAppliesTransparentGain();
        testLimiterHasStereoLinkedCeiling();
        testLimiterControlsEstimatedTruePeak();
        testAiArtifactRepairReducesHarshBands();
        testDetailedEqControlsShapeTone();
        testCutFiltersCanRemoveDcAndSmoothHighs();
        testExciterAndMonoControlsAffectSignal();
        testTapeHissIsGatedOnSilence();
        testGlueCompressorAndLimiterControlDynamics();
        testFactoryPresetsAvoidHotInputClipping();
        testStateRoundTrip();
        testFactoryPresetsLoadAll();
        testFactoryPresetProfilesAreDistinct();
        testFactoryPresetCeilingsAndHeadroom();
        testFactoryPresetsStayClean();
        testFactoryPresetsKeepSilenceSilent();
        testInvalidGenreIntensityRepair();
        testOutOfRangeNaNInfinityRejection();
        testMalformedStateRejectsAndRetainsPrevious();
        testUnknownFieldForwardCompatibility();
        testUserPresetSaveLoadRenameDelete();
        testFactoryPresetOverwriteRejection();
        testPreviousNextPresetNavigation();
        testSchemaVersionHandling();
    }

private:
    void testPassthroughAudio()
    {
        beginTest("Passthrough audio should remain unchanged after reported latency");
        SoraSleepMasterAudioProcessor processor;
        processor.prepareToPlay(44100.0, 512);

        juce::AudioBuffer<float> buffer(2, 512);
        juce::AudioBuffer<float> reference(2, 512);
        fillTestBuffer(buffer);
        fillTestBuffer(reference);

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            for (int sample = 0; sample < processor.getLatencySamples(); ++sample)
                expectWithinAbsoluteError(buffer.getSample(channel, sample), 0.0f, 1.0e-6f, "Latency pre-roll must be silent");

            for (int sample = processor.getLatencySamples(); sample < buffer.getNumSamples(); ++sample)
                expectWithinAbsoluteError(buffer.getSample(channel, sample),
                                          reference.getSample(channel, sample - processor.getLatencySamples()),
                                          1.0e-6f,
                                          "Audio must pass through unchanged after latency");
        }
    }

    void testReportsFixedLookaheadLatency()
    {
        beginTest("Processor should report fixed lookahead latency");
        SoraSleepMasterAudioProcessor processor;
        expectWithinAbsoluteError(static_cast<float>(processor.getLatencySamples()), 176.0f, 1.0f,
            "Constructor latency should be visible before host preparation");

        processor.prepareToPlay(44100.0, 512);
        expectWithinAbsoluteError(static_cast<float>(processor.getLatencySamples()), 176.0f, 1.0f,
            "Reported latency should match the 4ms limiter lookahead at 44.1 kHz");

        processor.prepareToPlay(48000.0, 512);
        expectWithinAbsoluteError(static_cast<float>(processor.getLatencySamples()), 192.0f, 1.0f,
            "Reported latency should follow sample rate");
    }

    void testInputOutputGainProcessing()
    {
        beginTest("Input and output gain should scale audio");
        SoraSleepMasterAudioProcessor processor;
        setParameterValue(processor.parameters, ParameterIDs::inputGainDb, 6.0f);
        setParameterValue(processor.parameters, ParameterIDs::outputGainDb, -3.0f);
        processor.prepareToPlay(44100.0, 512);

        juce::AudioBuffer<float> buffer(2, 512);
        juce::AudioBuffer<float> reference(2, 512);
        fillTestBuffer(buffer);
        fillTestBuffer(reference);

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        const auto expectedGain = juce::Decibels::decibelsToGain(3.0f);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            for (int sample = processor.getLatencySamples(); sample < buffer.getNumSamples(); ++sample)
                expectWithinAbsoluteError(buffer.getSample(channel, sample),
                                          reference.getSample(channel, sample - processor.getLatencySamples()) * expectedGain,
                                          1.0e-6f,
                                          "Audio must be scaled by input + output gain after latency");
    }

    void testParameterChangesAreSmoothed()
    {
        beginTest("Parameter changes should be smoothed during playback");
        SoraSleepMasterAudioProcessor processor;
        processor.prepareToPlay(44100.0, 2048);
        setParameterValue(processor.parameters, ParameterIDs::outputGainDb, 12.0f);

        juce::AudioBuffer<float> buffer(2, 2048);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
                buffer.setSample(channel, sample, 0.1f);

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        const auto target = 0.1f * juce::Decibels::decibelsToGain(12.0f);
        expect(buffer.getSample(0, getSafeLatencySample(processor, buffer.getNumSamples())) < target * 0.5f, "First audible sample should not jump immediately to the new gain");
        expect(buffer.getSample(0, buffer.getNumSamples() - 1) > target * 0.95f, "End of block should approach the new gain");
    }

    void testOutputMeterTracksSignal()
    {
        beginTest("Output meter should track peak and RMS");
        SoraSleepMasterAudioProcessor processor;
        processor.prepareToPlay(44100.0, 4096);

        juce::AudioBuffer<float> buffer(2, 4096);
        buffer.clear();
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            buffer.setSample(0, sample, 0.5f);
            buffer.setSample(1, sample, -0.25f);
        }

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        expectWithinAbsoluteError(processor.getOutputPeakLevel(), 0.5f, 1.0e-6f, "Peak meter should match largest output sample");
        expect(processor.getOutputRmsLevel() > 0.34f && processor.getOutputRmsLevel() < 0.40f, "RMS meter should reflect average output energy");
    }

    void testToneMacroTiltsHighFrequencyContent()
    {
        beginTest("Tone macro should tilt high-frequency content");
        juce::AudioBuffer<float> brightBuffer(2, 2048);
        juce::AudioBuffer<float> warmBuffer(2, 2048);

        for (int channel = 0; channel < brightBuffer.getNumChannels(); ++channel)
        {
            for (int sample = 0; sample < brightBuffer.getNumSamples(); ++sample)
            {
                const auto value = sample % 2 == 0 ? 0.25f : -0.25f;
                brightBuffer.setSample(channel, sample, value);
                warmBuffer.setSample(channel, sample, value);
            }
        }

        SoraSleepMasterAudioProcessor brightProcessor;
        setParameterValue(brightProcessor.parameters, ParameterIDs::toneMacro, 1.0f);
        brightProcessor.prepareToPlay(44100.0, 512);

        SoraSleepMasterAudioProcessor warmProcessor;
        setParameterValue(warmProcessor.parameters, ParameterIDs::toneMacro, -1.0f);
        warmProcessor.prepareToPlay(44100.0, 512);

        juce::MidiBuffer midi;
        brightProcessor.processBlock(brightBuffer, midi);
        warmProcessor.processBlock(warmBuffer, midi);

        expect(calculateMeanAbsoluteValue(brightBuffer) > calculateMeanAbsoluteValue(warmBuffer) * 1.2f,
            "Positive tone should make fast-changing content louder than negative tone");
    }

    void testPunchMacroShapesTransients()
    {
        beginTest("Punch macro should shape transients");
        juce::AudioBuffer<float> punchyBuffer(2, 512);
        juce::AudioBuffer<float> softBuffer(2, 512);
        punchyBuffer.clear();
        softBuffer.clear();

        for (int channel = 0; channel < punchyBuffer.getNumChannels(); ++channel)
        {
            punchyBuffer.setSample(channel, 0, 0.5f);
            softBuffer.setSample(channel, 0, 0.5f);
        }

        SoraSleepMasterAudioProcessor punchyProcessor;
        setParameterValue(punchyProcessor.parameters, ParameterIDs::punchMacro, 1.0f);
        punchyProcessor.prepareToPlay(44100.0, 512);

        SoraSleepMasterAudioProcessor softProcessor;
        setParameterValue(softProcessor.parameters, ParameterIDs::punchMacro, -1.0f);
        softProcessor.prepareToPlay(44100.0, 512);

        juce::MidiBuffer midi;
        punchyProcessor.processBlock(punchyBuffer, midi);
        softProcessor.processBlock(softBuffer, midi);

        const auto punchSample = getSafeLatencySample(punchyProcessor, punchyBuffer.getNumSamples());
        expect(std::abs(punchyBuffer.getSample(0, punchSample)) > std::abs(softBuffer.getSample(0, punchSample)) * 1.25f,
            "Positive punch should increase the first transient more than negative punch");
    }

    void testWarmthMacroSoftClipsPeaks()
    {
        beginTest("Warmth macro should soft-clip peaks");
        SoraSleepMasterAudioProcessor processor;
        setParameterValue(processor.parameters, ParameterIDs::warmthMacro, 1.0f);
        processor.prepareToPlay(44100.0, 512);

        juce::AudioBuffer<float> buffer(2, 512);
        buffer.clear();
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            buffer.setSample(channel, 0, 1.2f);

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        const auto testSample = getSafeLatencySample(processor, buffer.getNumSamples());
        expect(std::abs(buffer.getSample(0, testSample)) < 1.2f, "Warmth should soften overscale peaks");
        expect(std::abs(buffer.getSample(0, testSample)) > 0.75f, "Warmth should not mute the signal");
    }

    void testWidthMacroChangesStereoDifference()
    {
        beginTest("Width macro should change stereo difference");
        juce::AudioBuffer<float> wideBuffer(2, 512);
        juce::AudioBuffer<float> narrowBuffer(2, 512);

        for (int sample = 0; sample < wideBuffer.getNumSamples(); ++sample)
        {
            wideBuffer.setSample(0, sample, 0.5f);
            wideBuffer.setSample(1, sample, -0.5f);
            narrowBuffer.setSample(0, sample, 0.5f);
            narrowBuffer.setSample(1, sample, -0.5f);
        }

        SoraSleepMasterAudioProcessor wideProcessor;
        setParameterValue(wideProcessor.parameters, ParameterIDs::widthMacro, 1.0f);
        wideProcessor.prepareToPlay(44100.0, 512);

        SoraSleepMasterAudioProcessor narrowProcessor;
        setParameterValue(narrowProcessor.parameters, ParameterIDs::widthMacro, -1.0f);
        narrowProcessor.prepareToPlay(44100.0, 512);

        juce::MidiBuffer midi;
        wideProcessor.processBlock(wideBuffer, midi);
        narrowProcessor.processBlock(narrowBuffer, midi);

        const auto widthSample = getSafeLatencySample(wideProcessor, wideBuffer.getNumSamples());
        const auto wideDifference = std::abs(wideBuffer.getSample(0, widthSample) - wideBuffer.getSample(1, widthSample));
        const auto narrowDifference = std::abs(narrowBuffer.getSample(0, widthSample) - narrowBuffer.getSample(1, widthSample));
        expect(wideDifference > 1.4f, "Positive width should expand side difference");
        expect(narrowDifference < 0.01f, "Negative full width should collapse side difference");
    }

    void testLoudnessMacroAppliesTransparentGain()
    {
        beginTest("Loudness macro should apply transparent gain");
        SoraSleepMasterAudioProcessor processor;
        setParameterValue(processor.parameters, ParameterIDs::loudnessMacro, 1.0f);
        processor.prepareToPlay(44100.0, 512);

        juce::AudioBuffer<float> buffer(2, 512);
        buffer.clear();
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            buffer.setSample(channel, 0, 0.25f);
            buffer.setSample(channel, 1, -0.50f);
        }

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        const auto loudnessSample = getSafeLatencySample(processor, buffer.getNumSamples());
        const auto positiveGain = buffer.getSample(0, loudnessSample) / 0.25f;
        const auto negativeGain = buffer.getSample(0, loudnessSample + 1) / -0.50f;
        expect(positiveGain > 1.20f, "Loudness should raise moderate material");
        expectWithinAbsoluteError(positiveGain, negativeGain, 1.0e-4f, "Loudness should not reshape the waveform");
    }

    void testLimiterHasStereoLinkedCeiling()
    {
        beginTest("Limiter should use a stereo-linked ceiling");
        SoraSleepMasterAudioProcessor processor;
        setParameterValue(processor.parameters, ParameterIDs::maximizerEnabled, 1.0f);
        setParameterValue(processor.parameters, ParameterIDs::limiterDrive, 1.0f);
        setParameterValue(processor.parameters, ParameterIDs::limiterCeilingDb, -1.0f);
        processor.prepareToPlay(44100.0, 4096);

        juce::AudioBuffer<float> buffer(2, 4096);
        buffer.clear();
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            buffer.setSample(0, sample, 0.92f);
            buffer.setSample(1, sample, 0.46f);
        }

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        const auto ceiling = juce::Decibels::decibelsToGain(-1.0f);
        float peak = 0.0f;
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            for (int sample = 256; sample < buffer.getNumSamples(); ++sample)
                peak = juce::jmax(peak, std::abs(buffer.getSample(channel, sample)));

        expect(peak <= ceiling + 0.001f, "Limiter should keep output near ceiling");
        for (int sample = 512; sample < buffer.getNumSamples(); sample += 257)
        {
            const auto left = buffer.getSample(0, sample);
            const auto right = buffer.getSample(1, sample);
            if (std::abs(right) > 0.0001f)
                expectWithinAbsoluteError(left / right, 2.0f, 0.02f, "Linked limiting should preserve stereo balance");
        }
    }

    void testLimiterControlsEstimatedTruePeak()
    {
        beginTest("Limiter should control estimated true peak");
        SoraSleepMasterAudioProcessor processor;
        setParameterValue(processor.parameters, ParameterIDs::maximizerEnabled, 1.0f);
        setParameterValue(processor.parameters, ParameterIDs::limiterDrive, 1.0f);
        setParameterValue(processor.parameters, ParameterIDs::limiterCeilingDb, -1.2f);
        processor.prepareToPlay(44100.0, 4096);

        juce::AudioBuffer<float> buffer(2, 4096);
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const auto fast = std::sin(2.0 * juce::MathConstants<double>::pi * 18300.0 * sample / 44100.0);
            const auto slow = std::sin(2.0 * juce::MathConstants<double>::pi * 7400.0 * sample / 44100.0);
            const auto value = static_cast<float>(fast * 0.72 + slow * 0.34);
            buffer.setSample(0, sample, value);
            buffer.setSample(1, sample, value * 0.82f);
        }

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        const auto ceiling = juce::Decibels::decibelsToGain(-1.2f);
        const auto truePeak = estimateInterpolatedTruePeak(buffer, processor.getLatencySamples() + 32);
        expect(truePeak <= ceiling + 0.0025f, "Limiter should keep estimated inter-sample peaks near ceiling");
    }

    void testAiArtifactRepairReducesHarshBands()
    {
        beginTest("AI artifact repair should reduce harsh high bands");
        constexpr auto sampleRate = 44100.0;
        juce::AudioBuffer<float> dry(2, 4096);
        juce::AudioBuffer<float> repaired(2, 4096);

        for (int sample = 0; sample < dry.getNumSamples(); ++sample)
        {
            const auto body = std::sin(2.0 * juce::MathConstants<double>::pi * 420.0 * sample / sampleRate) * 0.22;
            const auto ess = std::sin(2.0 * juce::MathConstants<double>::pi * 6800.0 * sample / sampleRate) * 0.20;
            const auto chirp = std::sin(2.0 * juce::MathConstants<double>::pi * 10800.0 * sample / sampleRate) * 0.18;
            const auto gate = (sample % 512) < 300 ? 1.0 : 0.35;
            const auto value = static_cast<float>(body + (ess + chirp) * gate);
            for (int channel = 0; channel < 2; ++channel)
            {
                dry.setSample(channel, sample, value);
                repaired.setSample(channel, sample, value);
            }
        }

        SoraSleepMasterAudioProcessor dryProcessor;
        dryProcessor.prepareToPlay(sampleRate, 512);

        SoraSleepMasterAudioProcessor repairProcessor;
        setParameterValue(repairProcessor.parameters, ParameterIDs::deEsser, 1.0f);
        setParameterValue(repairProcessor.parameters, ParameterIDs::deChirp, 1.0f);
        repairProcessor.prepareToPlay(sampleRate, 512);

        juce::MidiBuffer midi;
        dryProcessor.processBlock(dry, midi);
        repairProcessor.processBlock(repaired, midi);

        const auto firstSample = repairProcessor.getLatencySamples() + 128;
        const auto dryHigh = calculateHighBandRms(dry, 5200.0f, sampleRate, firstSample);
        const auto repairedHigh = calculateHighBandRms(repaired, 5200.0f, sampleRate, firstSample);
        const auto dryLow = calculateLowBandRms(dry, 1200.0f, sampleRate, firstSample);
        const auto repairedLow = calculateLowBandRms(repaired, 1200.0f, sampleRate, firstSample);

        expect(repairedHigh < dryHigh * 0.82f, "Artifact repair should reduce sibilant/chirpy energy");
        expect(repairedLow > dryLow * 0.85f, "Artifact repair should keep the musical body mostly intact");
    }

    void testDetailedEqControlsShapeTone()
    {
        beginTest("Detailed EQ controls should shape tone");
        juce::AudioBuffer<float> bassBoosted(2, 2048);
        juce::AudioBuffer<float> bassCut(2, 2048);

        for (int sample = 0; sample < bassBoosted.getNumSamples(); ++sample)
        {
            const auto value = std::sin(2.0 * juce::MathConstants<double>::pi * 80.0 * sample / 44100.0) * 0.2f;
            for (int channel = 0; channel < 2; ++channel)
            {
                bassBoosted.setSample(channel, sample, static_cast<float>(value));
                bassCut.setSample(channel, sample, static_cast<float>(value));
            }
        }

        SoraSleepMasterAudioProcessor boostProcessor;
        setParameterValue(boostProcessor.parameters, ParameterIDs::bassTrim, 1.0f);
        boostProcessor.prepareToPlay(44100.0, 512);

        SoraSleepMasterAudioProcessor cutProcessor;
        setParameterValue(cutProcessor.parameters, ParameterIDs::bassTrim, -1.0f);
        cutProcessor.prepareToPlay(44100.0, 512);

        juce::MidiBuffer midi;
        boostProcessor.processBlock(bassBoosted, midi);
        cutProcessor.processBlock(bassCut, midi);

        expect(calculateMeanAbsoluteValue(bassBoosted) > calculateMeanAbsoluteValue(bassCut) * 1.35f,
            "Bass boost should produce more low-frequency energy than bass cut");
    }

    void testCutFiltersCanRemoveDcAndSmoothHighs()
    {
        beginTest("Cut filters should remove DC and smooth high-frequency material");
        juce::AudioBuffer<float> lowCutBuffer(2, 4096);
        juce::AudioBuffer<float> highCutBuffer(2, 4096);

        for (int sample = 0; sample < lowCutBuffer.getNumSamples(); ++sample)
        {
            const auto alternating = sample % 2 == 0 ? 0.35f : -0.35f;
            for (int channel = 0; channel < 2; ++channel)
            {
                lowCutBuffer.setSample(channel, sample, 0.35f);
                highCutBuffer.setSample(channel, sample, alternating);
            }
        }

        SoraSleepMasterAudioProcessor lowCutProcessor;
        setParameterValue(lowCutProcessor.parameters, ParameterIDs::lowCutEnabled, 1.0f);
        lowCutProcessor.prepareToPlay(44100.0, 512);

        SoraSleepMasterAudioProcessor highCutProcessor;
        setParameterValue(highCutProcessor.parameters, ParameterIDs::highCutEnabled, 1.0f);
        highCutProcessor.prepareToPlay(44100.0, 512);

        juce::MidiBuffer midi;
        lowCutProcessor.processBlock(lowCutBuffer, midi);
        highCutProcessor.processBlock(highCutBuffer, midi);

        expect(std::abs(lowCutBuffer.getSample(0, lowCutBuffer.getNumSamples() - 1)) < 0.05f,
            "Low cut should remove steady DC by the end of the block");
        expect(calculateMeanAbsoluteValue(highCutBuffer) < 0.30f,
            "High cut should reduce fast alternating content");
    }

    void testExciterAndMonoControlsAffectSignal()
    {
        beginTest("Exciter and mono controls should affect signal");
        juce::AudioBuffer<float> excited(2, 512);
        juce::AudioBuffer<float> widened(2, 512);
        for (int sample = 0; sample < excited.getNumSamples(); ++sample)
        {
            excited.setSample(0, sample, 0.25f);
            excited.setSample(1, sample, -0.25f);
            widened.setSample(0, sample, 0.5f);
            widened.setSample(1, sample, -0.5f);
        }

        SoraSleepMasterAudioProcessor exciterProcessor;
        setParameterValue(exciterProcessor.parameters, ParameterIDs::analogLife, 1.0f);
        setParameterValue(exciterProcessor.parameters, ParameterIDs::oddExciter, 1.0f);
        setParameterValue(exciterProcessor.parameters, ParameterIDs::evenExciter, 1.0f);
        exciterProcessor.prepareToPlay(44100.0, 512);

        SoraSleepMasterAudioProcessor monoProcessor;
        setParameterValue(monoProcessor.parameters, ParameterIDs::monoLow, 1.0f);
        setParameterValue(monoProcessor.parameters, ParameterIDs::monoHigh, 1.0f);
        monoProcessor.prepareToPlay(44100.0, 512);

        juce::MidiBuffer midi;
        exciterProcessor.processBlock(excited, midi);
        monoProcessor.processBlock(widened, midi);

        const auto exciterSample = getSafeLatencySample(exciterProcessor, excited.getNumSamples());
        expect(std::abs(excited.getSample(0, exciterSample) - 0.25f) > 0.001f,
            "Exciter controls should alter the sample shape");
        expect(std::abs(widened.getSample(0, exciterSample) - widened.getSample(1, exciterSample)) < 1.0f,
            "Mono controls should reduce stereo difference");
    }

    void testTapeHissIsGatedOnSilence()
    {
        beginTest("Tape hiss should not create output on silence");
        SoraSleepMasterAudioProcessor processor;
        setParameterValue(processor.parameters, ParameterIDs::tapeHiss, 1.0f);
        processor.prepareToPlay(44100.0, 512);

        juce::AudioBuffer<float> buffer(2, 2048);
        buffer.clear();

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        expectWithinAbsoluteError(processor.getOutputPeakLevel(), 0.0f, 1.0e-8f,
            "Tape hiss must be gated when input is silent");
    }

    void testGlueCompressorAndLimiterControlDynamics()
    {
        beginTest("Glue compressor and limiter should control dynamics");
        juce::AudioBuffer<float> glued(2, 2048);
        juce::AudioBuffer<float> limited(2, 512);
        glued.clear();
        limited.clear();

        for (int sample = 0; sample < glued.getNumSamples(); ++sample)
        {
            const auto value = sample % 128 == 0 ? 1.0f : 0.12f;
            for (int channel = 0; channel < 2; ++channel)
                glued.setSample(channel, sample, value);
        }

        for (int sample = 0; sample < limited.getNumSamples(); ++sample)
            for (int channel = 0; channel < 2; ++channel)
                limited.setSample(channel, sample, 0.9f);

        SoraSleepMasterAudioProcessor glueProcessor;
        setParameterValue(glueProcessor.parameters, ParameterIDs::glueAmount, 1.0f);
        glueProcessor.prepareToPlay(44100.0, 512);

        SoraSleepMasterAudioProcessor limiterProcessor;
        setParameterValue(limiterProcessor.parameters, ParameterIDs::maximizerEnabled, 1.0f);
        setParameterValue(limiterProcessor.parameters, ParameterIDs::limiterDrive, 1.0f);
        setParameterValue(limiterProcessor.parameters, ParameterIDs::limiterCeilingDb, -1.0f);
        limiterProcessor.prepareToPlay(44100.0, 512);

        juce::MidiBuffer midi;
        glueProcessor.processBlock(glued, midi);
        limiterProcessor.processBlock(limited, midi);

        expect(std::abs(glued.getSample(0, 128)) < 1.0f, "Glue should reduce transient peaks");
        expect(limiterProcessor.getOutputPeakLevel() <= juce::Decibels::decibelsToGain(-1.0f) + 0.001f,
            "Limiter should keep output near ceiling");
        expect(limiterProcessor.getGainReductionDb() < -1.0f, "Limiter should report gain reduction");
    }

    void testStateRoundTrip()
    {
        beginTest("Complete state serialize/deserialize round trip");
        SoraSleepMasterAudioProcessor processor;
        setParameterValue(processor.parameters, ParameterIDs::inputGainDb, 3.0f);
        setParameterValue(processor.parameters, ParameterIDs::outputGainDb, -2.0f);
        setParameterValue(processor.parameters, ParameterIDs::selectedGenre, 2.0f);
        setParameterValue(processor.parameters, ParameterIDs::intensityMode, 0.0f);
        setParameterValue(processor.parameters, ParameterIDs::toneMacro, 0.5f);
        setParameterValue(processor.parameters, ParameterIDs::comparisonMode, 1.0f);
        setParameterValue(processor.parameters, ParameterIDs::previewEnabled, 1.0f);

        juce::MemoryBlock stateBlock;
        processor.getStateInformation(stateBlock);

        SoraSleepMasterAudioProcessor restoredProcessor;
        restoredProcessor.setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));

        expectWithinAbsoluteError(restoredProcessor.parameters.getRawParameterValue(ParameterIDs::inputGainDb)->load(), 3.0f, 1.0e-6f, "inputGainDb restored");
        expectWithinAbsoluteError(restoredProcessor.parameters.getRawParameterValue(ParameterIDs::outputGainDb)->load(), -2.0f, 1.0e-6f, "outputGainDb restored");
        expectWithinAbsoluteError(restoredProcessor.parameters.getRawParameterValue(ParameterIDs::selectedGenre)->load(), 2.0f, 1.0e-6f, "selectedGenre restored");
        expectWithinAbsoluteError(restoredProcessor.parameters.getRawParameterValue(ParameterIDs::intensityMode)->load(), 0.0f, 1.0e-6f, "intensityMode restored");
        expectWithinAbsoluteError(restoredProcessor.parameters.getRawParameterValue(ParameterIDs::toneMacro)->load(), 0.5f, 1.0e-6f, "toneMacro restored");
        expectWithinAbsoluteError(restoredProcessor.parameters.getRawParameterValue(ParameterIDs::comparisonMode)->load(), 1.0f, 1.0e-6f, "comparisonMode restored");
        expectWithinAbsoluteError(restoredProcessor.parameters.getRawParameterValue(ParameterIDs::previewEnabled)->load(), 1.0f, 1.0e-6f, "previewEnabled restored");
    }

    void testFactoryPresetsLoadAll()
    {
        beginTest("All 71 factory presets load successfully");
        SoraSleepMasterAudioProcessor processor;
        const auto ids = processor.getAvailablePresetIds();
        expectEquals(ids.size(), 71, "Should have 71 factory presets");

        for (const auto& presetId : ids)
        {
            const bool loaded = processor.loadPreset(presetId);
            expect(loaded, "Factory preset should load: " + presetId);
            expectEquals(processor.getCurrentPresetId(), presetId, "Current preset should match loaded id");
        }
    }

    void testFactoryPresetProfilesAreDistinct()
    {
        beginTest("Factory presets should have distinct mastering profiles");
        SoraSleepMasterAudioProcessor processor;

        expect(processor.loadPreset("factory.noir.safe"), "Noir Safe should load");
        const auto noirTone = processor.parameters.getRawParameterValue(ParameterIDs::toneMacro)->load();
        const auto noirWarmth = processor.parameters.getRawParameterValue(ParameterIDs::warmthMacro)->load();
        const auto noirLoudness = processor.parameters.getRawParameterValue(ParameterIDs::loudnessMacro)->load();

        expect(processor.loadPreset("factory.phonk.aggressive"), "Phonk Aggressive should load");
        const auto phonkPunch = processor.parameters.getRawParameterValue(ParameterIDs::punchMacro)->load();
        const auto phonkWarmth = processor.parameters.getRawParameterValue(ParameterIDs::warmthMacro)->load();
        const auto phonkLoudness = processor.parameters.getRawParameterValue(ParameterIDs::loudnessMacro)->load();
        const auto phonkOutputGain = processor.parameters.getRawParameterValue(ParameterIDs::outputGainDb)->load();

        expect(noirTone < 0.0f, "Noir profile should lean darker");
        expect(noirWarmth > 0.0f, "Noir profile should add warmth");
        expect(noirLoudness <= 0.0f, "Noir Safe should avoid loudness push");
        expect(phonkPunch > 0.12f, "Phonk Aggressive should push punch");
        expect(phonkWarmth >= noirWarmth, "Phonk Aggressive should keep controlled saturation");
        expect(phonkLoudness > 0.02f, "Phonk Aggressive should push loudness gently");
        expect(phonkOutputGain < 0.0f, "Aggressive presets should keep output headroom");

        expect(processor.loadPreset("factory.deepNightDriving.midiMapAssist"), "MIDI Map Assist should load");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::deChirp)->load() >= 0.06f,
            "MIDI Map Assist should include AI artifact cleanup");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::deEsser)->load() >= 0.06f,
            "MIDI Map Assist should tame extracted vocal/lead harshness");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::limiterCeilingDb)->load() <= -1.8f,
            "MIDI Map Assist should leave true-peak headroom");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::loudnessMacro)->load() <= 0.02f,
            "MIDI Map Assist should avoid heavy loudness before MIDI-informed Auto Master");

        expect(processor.loadPreset("factory.rnbLatin.rnbBalladVelvet"), "R&B Ballad Velvet should load");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::midTrim)->load() > 0.08f,
            "R&B Ballad should keep vocal mids forward");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::deEsser)->load() >= 0.08f,
            "R&B Ballad should protect vocal harshness");

        expect(processor.loadPreset("factory.deepNightDriving.rockGlue"), "Rock Glue should load");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::punchMacro)->load() > 0.08f,
            "Rock Glue should add punch");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::glueAmount)->load() > 0.09f,
            "Rock Glue should use bus glue");

        expect(processor.loadPreset("factory.phonk.trap808Safe"), "Trap 808 Safe should load");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::monoLow)->load() >= 0.45f,
            "Trap 808 Safe should keep subs mono-safe");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::mudTrim)->load() < -0.15f,
            "Trap 808 Safe should cut low-mid mud");

        expect(processor.loadPreset("factory.noir.lofiDust"), "Lo-Fi Dust should load");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::trebleTrim)->load() < -0.10f,
            "Lo-Fi Dust should darken the top end");
        expect(processor.parameters.getRawParameterValue(ParameterIDs::analogLife)->load() >= 0.05f,
            "Lo-Fi Dust should add analog life");
    }

    void testFactoryPresetCeilingsAndHeadroom()
    {
        beginTest("Factory presets should set streaming-safe ceilings and headroom");
        SoraSleepMasterAudioProcessor processor;

        expect(processor.loadPreset("factory.deepNightDriving.safe"), "Safe preset should load");
        const auto safeCeiling = processor.parameters.getRawParameterValue(ParameterIDs::limiterCeilingDb)->load();
        const auto safeOutput = processor.parameters.getRawParameterValue(ParameterIDs::outputGainDb)->load();

        expect(processor.loadPreset("factory.deepNightDriving.balanced"), "Balanced preset should load");
        const auto balancedCeiling = processor.parameters.getRawParameterValue(ParameterIDs::limiterCeilingDb)->load();
        const auto balancedOutput = processor.parameters.getRawParameterValue(ParameterIDs::outputGainDb)->load();

        expect(processor.loadPreset("factory.deepNightDriving.aggressive"), "Aggressive preset should load");
        const auto aggressiveCeiling = processor.parameters.getRawParameterValue(ParameterIDs::limiterCeilingDb)->load();
        const auto aggressiveOutput = processor.parameters.getRawParameterValue(ParameterIDs::outputGainDb)->load();

        expect(safeCeiling < balancedCeiling, "Safe mode should leave the deepest true-peak headroom");
        expect(balancedCeiling < aggressiveCeiling, "Balanced mode should sit between safe and aggressive ceilings");
        expect(aggressiveCeiling <= -1.0f, "Aggressive mode should still stay at or below -1 dBTP");
        expect(safeOutput <= -1.0f, "Safe mode should trim output for streaming headroom");
        expect(balancedOutput <= -1.0f, "Balanced mode should retain output headroom");
        expect(aggressiveOutput <= -1.6f, "Aggressive mode should offset stronger processing with output trim");
    }

    void testFactoryPresetsStayClean()
    {
        beginTest("Factory presets should keep clean mastering limits");
        SoraSleepMasterAudioProcessor processor;

        for (const auto& presetId : processor.getAvailablePresetIds())
        {
            expect(processor.loadPreset(presetId), "Preset should load: " + presetId);
            expect(processor.parameters.getRawParameterValue(ParameterIDs::warmthMacro)->load() <= 0.06f,
                "Factory preset warmth should stay subtle: " + presetId);
            expect(processor.parameters.getRawParameterValue(ParameterIDs::loudnessMacro)->load() <= 0.06f,
                "Factory preset loudness should stay subtle: " + presetId);
            expect(processor.parameters.getRawParameterValue(ParameterIDs::limiterDrive)->load() <= 0.06f,
                "Factory preset limiter drive should stay subtle: " + presetId);
            expect(processor.parameters.getRawParameterValue(ParameterIDs::tapeHiss)->load() <= 0.001f,
                "Factory preset should not add hiss by default: " + presetId);
            expect(processor.parameters.getRawParameterValue(ParameterIDs::maximizerEnabled)->load() < 0.5f,
                "Factory preset should not force maximizer before analysis: " + presetId);
        }
    }

    void testFactoryPresetsAvoidHotInputClipping()
    {
        beginTest("Factory presets should avoid clipping hot input");
        juce::MidiBuffer midi;

        for (const auto& presetId : SoraSleepMasterAudioProcessor().getAvailablePresetIds())
        {
            SoraSleepMasterAudioProcessor processor;
            expect(processor.loadPreset(presetId), "Preset should load: " + presetId);
            processor.prepareToPlay(44100.0, 512);

            juce::AudioBuffer<float> buffer(2, 2048);
            for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
            {
                const auto low = std::sin(2.0 * juce::MathConstants<double>::pi * 90.0 * sample / 44100.0);
                const auto high = std::sin(2.0 * juce::MathConstants<double>::pi * 3500.0 * sample / 44100.0);
                const auto value = static_cast<float>((low * 0.62 + high * 0.18) * 0.85);
                buffer.setSample(0, sample, value);
                buffer.setSample(1, sample, value * 0.92f);
            }

            processor.processBlock(buffer, midi);
            expect(processor.getOutputPeakLevel() < 0.99f, "Preset should retain headroom on hot input: " + presetId);
        }
    }

    void testFactoryPresetsKeepSilenceSilent()
    {
        beginTest("Factory presets should keep silence silent");
        juce::MidiBuffer midi;

        for (const auto& presetId : SoraSleepMasterAudioProcessor().getAvailablePresetIds())
        {
            SoraSleepMasterAudioProcessor processor;
            expect(processor.loadPreset(presetId), "Preset should load: " + presetId);
            processor.prepareToPlay(44100.0, 512);

            juce::AudioBuffer<float> buffer(2, 2048);
            buffer.clear();
            processor.processBlock(buffer, midi);

            expectWithinAbsoluteError(processor.getOutputPeakLevel(), 0.0f, 1.0e-8f,
                "Preset must not generate noise from silence: " + presetId);
        }
    }

    void testInvalidGenreIntensityRepair()
    {
        beginTest("Invalid genre and intensity values are repaired");
        SoraSleepMasterAudioProcessor processor;
        auto state = processor.parameters.copyState();
        state.setProperty(ParameterIDs::selectedGenre, "invalidGenre", nullptr);
        state.setProperty(ParameterIDs::intensityMode, "invalidIntensity", nullptr);

        juce::MemoryBlock stateBlock;
        {
            auto xml = state.createXml();
            juce::AudioProcessor::copyXmlToBinary(*xml, stateBlock);
        }

        processor.setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));
        expectWithinAbsoluteError(processor.parameters.getRawParameterValue(ParameterIDs::selectedGenre)->load(), ParameterIDs::getDefaultValue(ParameterIDs::selectedGenre), 0.0f, "invalid genre repaired to default");
        expectWithinAbsoluteError(processor.parameters.getRawParameterValue(ParameterIDs::intensityMode)->load(), ParameterIDs::getDefaultValue(ParameterIDs::intensityMode), 0.0f, "invalid intensity repaired to default");
    }

    void testOutOfRangeNaNInfinityRejection()
    {
        beginTest("Out-of-range, NaN, and infinity values are repaired");
        SoraSleepMasterAudioProcessor processor;
        auto state = processor.parameters.copyState();
        state.setProperty(ParameterIDs::inputGainDb, std::numeric_limits<double>::infinity(), nullptr);
        state.setProperty(ParameterIDs::outputGainDb, std::numeric_limits<double>::quiet_NaN(), nullptr);
        state.setProperty(ParameterIDs::toneMacro, 999.0, nullptr);
        state.setProperty(ParameterIDs::autoSwitchSeconds, -999.0, nullptr);

        juce::MemoryBlock stateBlock;
        {
            auto xml = state.createXml();
            juce::AudioProcessor::copyXmlToBinary(*xml, stateBlock);
        }

        processor.setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));
        expectWithinAbsoluteError(processor.parameters.getRawParameterValue(ParameterIDs::inputGainDb)->load(), ParameterIDs::getDefaultValue(ParameterIDs::inputGainDb), 1.0e-6f, "infinite inputGainDb repaired");
        expectWithinAbsoluteError(processor.parameters.getRawParameterValue(ParameterIDs::outputGainDb)->load(), ParameterIDs::getDefaultValue(ParameterIDs::outputGainDb), 1.0e-6f, "NaN outputGainDb repaired");
        expectWithinAbsoluteError(processor.parameters.getRawParameterValue(ParameterIDs::toneMacro)->load(), ParameterIDs::getDefaultValue(ParameterIDs::toneMacro), 1.0e-6f, "out-of-range toneMacro repaired");
        expectWithinAbsoluteError(processor.parameters.getRawParameterValue(ParameterIDs::autoSwitchSeconds)->load(), ParameterIDs::getDefaultValue(ParameterIDs::autoSwitchSeconds), 1.0e-6f, "out-of-range autoSwitchSeconds repaired");
    }

    void testMalformedStateRejectsAndRetainsPrevious()
    {
        beginTest("Malformed state rejects and retains previous valid state");
        SoraSleepMasterAudioProcessor processor;
        *processor.parameters.getRawParameterValue(ParameterIDs::inputGainDb) = 2.0f;

        const juce::MemoryBlock invalidState("not-xml", 7);
        processor.setStateInformation(invalidState.getData(), static_cast<int>(invalidState.getSize()));

        expectWithinAbsoluteError(processor.parameters.getRawParameterValue(ParameterIDs::inputGainDb)->load(), 2.0f, 1.0e-6f, "Previous valid state retained after malformed state");
    }

    void testUnknownFieldForwardCompatibility()
    {
        beginTest("Unknown fields are preserved for forward compatibility");
        SoraSleepMasterAudioProcessor processor;
        auto state = processor.parameters.copyState();
        state.setProperty("unknownField", "hello", nullptr);

        juce::MemoryBlock stateBlock;
        {
            auto xml = state.createXml();
            juce::AudioProcessor::copyXmlToBinary(*xml, stateBlock);
        }

        processor.setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));
        expect(processor.parameters.state.hasProperty("unknownField"), "Unknown field remains present in state");
        expectEquals(processor.parameters.state.getProperty("unknownField", {}).toString(), juce::String("hello"), "Unknown field value preserved");
    }

    void testUserPresetSaveLoadRenameDelete()
    {
        beginTest("User presets can save, load, rename, and delete");
        SoraSleepMasterAudioProcessor processor;
        processor.loadPreset(processor.getAvailablePresetIds()[0]);

        juce::String presetId;
        expect(processor.saveUserPreset("My Test Preset", presetId), "User preset should save");
        expect(processor.isUserPreset(presetId), "Saved preset must be a user preset");
        expect(processor.getAvailablePresetIds().contains(presetId), "Saved preset id should appear in available presets");

        expect(processor.loadPreset(presetId), "User preset should load");
        expectEquals(processor.getCurrentPresetId(), presetId, "Current preset id should match user preset");

        expect(processor.renameUserPreset(presetId, "My Renamed Preset"), "User preset should rename");
        expectEquals(processor.getCurrentPresetName(), juce::String("My Renamed Preset"), "Renamed preset should update name");

        expect(processor.deleteUserPreset(presetId), "User preset should delete");
        expect(!processor.getAvailablePresetIds().contains(presetId), "Deleted preset should be removed from list");
    }

    void testFactoryPresetOverwriteRejection()
    {
        beginTest("Factory presets cannot be renamed or deleted");
        SoraSleepMasterAudioProcessor processor;
        const auto factoryPresetId = processor.getAvailablePresetIds()[0];
        expect(!processor.renameUserPreset(factoryPresetId, "Illegal"), "Factory preset rename should fail");
        expect(!processor.deleteUserPreset(factoryPresetId), "Factory preset delete should fail");
    }

    void testPreviousNextPresetNavigation()
    {
        beginTest("Previous and next preset navigation works");
        SoraSleepMasterAudioProcessor processor;
        const auto ids = processor.getAvailablePresetIds();
        expect(ids.size() >= 2, "At least two presets should exist");

        expect(processor.loadPreset(ids[0]), "Load first preset");
        expect(processor.nextPreset(), "Next preset should work");
        expectEquals(processor.getCurrentPresetId(), ids[1], "Next preset should move forward");

        expect(processor.previousPreset(), "Previous preset should work");
        expectEquals(processor.getCurrentPresetId(), ids[0], "Previous preset should move backward");
    }

    void testSchemaVersionHandling()
    {
        beginTest("Schema version is stored in serialized state");
        SoraSleepMasterAudioProcessor processor;
        juce::MemoryBlock stateBlock;
        processor.getStateInformation(stateBlock);

        std::unique_ptr<juce::XmlElement> xmlState(juce::AudioProcessor::getXmlFromBinary(stateBlock.getData(), static_cast<int>(stateBlock.getSize())));
        expect(xmlState != nullptr, "Serialized XML should be valid");
        expectEquals(xmlState->getIntAttribute(StatePropertyIDs::presetSchemaVersion, 0), PluginInfo::presetSchemaVersion, "Schema version should be included");
    }
};

static SoraSleepMasterPluginTests sorasleepMasterPluginTests;

int main(int argc, char* argv[])
{
    juce::ignoreUnused(argc, argv);
    juce::UnitTestRunner runner;
    runner.runAllTests();
    int failureCount = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        if (const auto* result = runner.getResult(i))
        {
            failureCount += result->failures;
            std::cout << result->unitTestName << " / " << result->subcategoryName
                      << ": " << result->passes << " passed, " << result->failures << " failed\n";

            for (const auto& message : result->messages)
                std::cout << "  " << message << "\n";
        }
    }

    return failureCount > 0 ? 1 : 0;
}
