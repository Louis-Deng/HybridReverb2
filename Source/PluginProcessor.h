#pragma once

#include <JuceHeader.h>
#include "ConvolutionManager.h"
#include "LateReverbManager.h"
#include "DWmixer.h"
#include "ParameterManager.h"
#include "StereoBleed.h"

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
    void updateRoomTransition(float bleedDelayPercent);

    std::unique_ptr<ConvolutionManager<float>> mConMan;
    std::unique_ptr<LateReverbManager<double>> mLatRev[2];
    std::unique_ptr<DWmixer<double>> mDWM[2];
    ReverbMeterState reverbMeters;
    DWmixer<double> earlyReflectionsMix[2];
    DWmixer<double> lateReverbMix[2];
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

