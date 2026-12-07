/*
  ==============================================================================

    SchroederAPLine.h
 
    a Schroeder allpass filter line
 
    Created: 14 Mar 2024 5:21:38pm
    Author:  Louis Deng

  ==============================================================================
*/

#pragma once

#include "../Utility/AmpMod.h"

template <typename SignalType>
class SchroederAPLine
{
public:
    SchroederAPLine(float iSamplingRate = 48000.0)
    : fs_(iSamplingRate)
    {
        init();
    }
    ~SchroederAPLine()
    {
    }
    
    void setSamplingRate(float inputFs) // this MUST be called before setting delay lengths (fs-related calc) etc. make sure sampling rate changes are done before. in plugin processor.
    {
        fs_ = inputFs;
        
        delayDefaultProcess_.sampleRate = fs_;
        delayDefaultProcess_.maximumBlockSize = 2;   //2 samples long buffer due to only using sample-wise processing
        delayDefaultProcess_.numChannels = 1;
        delayAP_->prepare(delayDefaultProcess_);
        delayAP_->setMaximumDelayInSamples( ((int)fs_) << 1 );
        delayAP_->reset();
        apLMod_->setSR(fs_);
        apLength.reset(fs_, ParameterSmoothing::seconds);
    }
    /// AP inject gain ga
    void injectGain(float ga)
    {
        ga_ = ga;
    }
    /// AP inject delay length in samples
    void injectLength(float inputLength, bool immediate)
    {
        ParameterSmoothing::setTarget(apLength, inputLength, immediate);
    }

    SignalType tick(SignalType input)
    {/**
      < code snippet from Louis's MA thesis project >
      inline StkFloat APF :: tick( StkFloat input )
      {
          //TF: H(z) = [-ga+z^-n] / [1 - ga*z^-n]
          // tmp is v[n] -> the input right before the delay unit
          
          //StkFloat tmp = input + ga_ * apdelayline_.lastOut();
          //lastoutsample_ = apdelayline_.lastOut() - ga_ * tmp;
          
          lastoutsample_ = apdelayline_.lastOut() - ga_*input;
          StkFloat tmp = ga_*lastoutsample_ + input;
          
          apdelayline_.tick(tmp);
          return lastoutsample_;
      }
      */
        const auto delay = juce::jlimit(1.0f, static_cast<float>(delayAP_->getMaximumDelayInSamples()),
                                       apLength.getNextValue() + apLMod_->tick());
        oSamp_ = delayAP_->popSample(0, delay) - ga_ * input;
        vn_ = ga_*oSamp_ + input;
        delayAP_->pushSample(0,vn_);
        
        return oSamp_;
    }
    
    /// Returns last output sample
    SignalType lastOut() const
    {
        return oSamp_;
    }
    
    void clear()
    {
        delayAP_->reset();
        vn_ = 0;
        oSamp_ = 0;
    }

    unsigned int pipe_id;
    
private:
    /// Sampleate information
    float fs_;
    
    /// interpolative DelayLine for All-pass filter in the channel
    std::unique_ptr< juce::dsp::DelayLine<SignalType,juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> > delayAP_;
    juce::dsp::ProcessSpec delayDefaultProcess_;
    
    std::unique_ptr< AmplitudeModulationCurve> apLMod_;
    
    /// internal params
    float ga_ = 0.0f;
    juce::SmoothedValue<float> apLength { 0.0f };
    
    /// register
    SignalType vn_ = 0;
    
    /// lastout sample
    SignalType oSamp_ = 0.0f;
    
    /// initialize once when created
    void init()
    {
        delayAP_.reset( new juce::dsp::DelayLine<SignalType,juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> );
        
        apLMod_.reset( new AmplitudeModulationCurve );
        apLMod_->setAmount(3.521f, true);
        apLMod_->setRate(1.337f, true);
    }
};


