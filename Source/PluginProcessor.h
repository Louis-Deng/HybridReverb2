#pragma once

#include <JuceHeader.h>
#include "ConvolutionManager.h"
#include "LateReverbManager.h"
#include "DWmixer.h"
#include "ParameterManager.h"
#include "StereoBleed.h"
#include "SignalMeterState.h"

//==============================================================================
/**
*/
class HybridrevjoAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    HybridrevjoAudioProcessor();
    ~HybridrevjoAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;
    ReverbMeterState& getReverbMeters() noexcept { return reverbMeters; }
    SignalMeterState& getSignalMeters() noexcept { return signalMeters; }

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    
    //==============================================================================
    
private:
    void processorLayoutsChanged() override;
    void updateRoomTransition(float bleedDelayPercent);

    ParameterManager::RoomBank rooms;
    ParameterManager::LateBank mLatRev;
    ParameterManager::MixerBank mDWM;
    static constexpr int lfeChannel = 3;
    static constexpr int surroundChannels = 6;
    int preparedInputs = 0, preparedOutputs = 0;
    ReverbMeterState reverbMeters;
    SignalMeterState signalMeters;
    ParameterManager::MixerBank earlyReflectionsMix, lateReverbMix;
    juce::AudioBuffer<float> lateBypassSamples;
    juce::AudioBuffer<float> drySamples;
    StereoBleed stereoBleed;
    juce::SmoothedValue<float> roomWetGain { 1.0f };
    int roomFadeHalfSamples = 1;
    int roomFadeRemaining = 0;
    juce::AudioProcessorValueTreeState parameters;
    std::unique_ptr<ParameterManager> parameterManager;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HybridrevjoAudioProcessor)
};

