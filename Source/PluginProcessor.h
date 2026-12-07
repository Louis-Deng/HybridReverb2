#pragma once

#include <JuceHeader.h>
#include "ConvolutionManager.h"
#include "LateReverbManager.h"
#include "DWmixer.h"
#include "ParameterManager.h"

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
    void updateRoomTransition();

    std::unique_ptr<ConvolutionManager<float>> mConMan;
    std::unique_ptr<LateReverbManager<double>> mLatRev[2];
    std::unique_ptr<DWmixer<double>> mDWM[2];
    juce::AudioBuffer<float> drySamples;
    juce::SmoothedValue<float> roomWetGain { 1.0f };
    int roomFadeHalfSamples = 1;
    int roomFadeRemaining = 0;
    juce::AudioProcessorValueTreeState parameters;
    std::unique_ptr<ParameterManager> parameterManager;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HybridrevjoAudioProcessor)
};

