/*
  ==============================================================================

    BiquadCombChannel.h
 
    a channel consisting a delay and a biquad filter, when incorporated into a feedback network, this act as a damped comb filter.
 
    Created: 4 Feb 2024 3:11:39pm
    Author:  Louis Deng

  ==============================================================================
*/

#pragma once
#include "../Utility/AmpMod.h"

template <typename SignalType>
class BiquadCombChannel
{
public:
    BiquadCombChannel(float iSamplingRate = 48000.0)
    : fs_(iSamplingRate)
    {
        init();
    }
    ~BiquadCombChannel()
    {
    }
    
    void setSamplingRate(float inputFs) // this MUST be called before setting delay lengths (fs-related calc) etc. make sure sampling rate changes are done before. in plugin processor.
    {
        fs_ = inputFs;
        
        delayDefaultProcess_.sampleRate = fs_;
        delayDefaultProcess_.maximumBlockSize = 2;   //2 samples long buffer due to only using sample-wise processing
        delayDefaultProcess_.numChannels = 1;
        delayComb_->prepare(delayDefaultProcess_);
        delayComb_->setMaximumDelayInSamples( ((int)fs_) << 1 );
        delayComb_->reset();
        biquadFilter_->reset();

        combLMod_->setSR(fs_);
        combLength.reset(fs_, ParameterSmoothing::seconds);
        combGain.reset(fs_, ParameterSmoothing::seconds);
        dampingBlend.reset(fs_, ParameterSmoothing::seconds);
    }
    
    void setLowPassCutoff(float frequency, bool immediate)
    {
        dampingTarget = juce::IIRCoefficients::makeLowPass(fs_, frequency);
        if (immediate)
        {
            biquadFilter_->setCoefficients(dampingTarget);
            dampingBlend.setCurrentAndTargetValue(1.0f);
            return;
        }

        dampingStart = biquadFilter_->getCoefficients();
        dampingBlend.setCurrentAndTargetValue(0.0f);
        dampingBlend.setTargetValue(1.0f);
    }

    void injectComb(float inputLength, float gain, bool immediate)
    {
        ParameterSmoothing::setTarget(combLength, inputLength, immediate);
        ParameterSmoothing::setTarget(combGain, gain, immediate);
    }

    void injectModAmp(float amount, bool immediate)
    {
        combLMod_->setAmount(amount, immediate);
    }

    void injectModSpd(float rate, bool immediate)
    {
        combLMod_->setRate(rate, immediate);
    }

    template<bool Meter = false>
    SignalType tick(SignalType input, float* tap = nullptr)
    {
        delayComb_->pushSample(0, input);
        const auto delay = juce::jlimit(1.0f, static_cast<float>(delayComb_->getMaximumDelayInSamples()),
                                       combLength.getNextValue() + combLMod_->tick());
        const auto delayOutput = delayComb_->popSample(0, delay);
        if constexpr (Meter)
            *tap = static_cast<float>(delayOutput);
        const auto delayed = static_cast<float>(delayOutput * combGain.getNextValue());

        if (dampingBlend.isSmoothing())
        {
            const auto mix = dampingBlend.getNextValue();
            juce::IIRCoefficients coefficients;
            for (size_t i = 0; i < std::size(coefficients.coefficients); ++i)
                coefficients.coefficients[i] = (1.0f - mix) * dampingStart.coefficients[i]
                                             + mix * dampingTarget.coefficients[i];
            biquadFilter_->setCoefficients(coefficients);
        }

        oSamp_ = static_cast<SignalType>(biquadFilter_->processSingleSampleRaw(delayed));
        return oSamp_;
    }

    /// Returns last output sample
    SignalType lastOut() const
    {
        return oSamp_;
    }
    
    /// clears all internal states
    void clearLBCF()
    {
        delayComb_->reset();
        biquadFilter_->reset();
        oSamp_ = 0;
    }
    
    /// int channel id
    unsigned int channel_id;
    
private:
    /// Sampleate information
    float fs_;
    
    /// AP(?) interpolative DelayLine for Comb in the channel - less LP artifact, for delay modulation
    std::unique_ptr< juce::dsp::DelayLine<SignalType,juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> > delayComb_;
    juce::dsp::ProcessSpec delayDefaultProcess_;
    
    /// Biquad Filter
    std::unique_ptr<juce::SingleThreadedIIRFilter> biquadFilter_;
    juce::IIRCoefficients dampingStart;
    juce::IIRCoefficients dampingTarget;
    juce::SmoothedValue<float> dampingBlend { 1.0f };

    juce::SmoothedValue<float> combLength { 0.0f };
    juce::SmoothedValue<float> combGain { 0.0f };
    std::unique_ptr< AmplitudeModulationCurve> combLMod_;
    
    /// last output sample
    SignalType oSamp_ = 0;
    
    /// initialize LBCF once when created
    void init()
    {
        delayComb_.reset( new juce::dsp::DelayLine<SignalType,juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> );
                
        biquadFilter_ = std::make_unique<juce::SingleThreadedIIRFilter>();
        biquadFilter_->reset();
        
        combLMod_.reset( new AmplitudeModulationCurve );
    }
    
};





