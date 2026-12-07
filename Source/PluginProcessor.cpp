#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const juce::Identifier parameterStateType("PVT");
}

HybridrevjoAudioProcessor::HybridrevjoAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
    , parameters (*this, nullptr, parameterStateType,
      {
        std::make_unique<juce::AudioParameterFloat>     (juce::ParameterID{"00-allmix",1},// {parameterID,parameterVersionHint>0: for AU}
                                                         "Dry/Wet Mix",       // parameter name
                                                         //min,max,increment,*skew
                                                         juce::NormalisableRange(0.000f,1.000f,0.001f),
                                                         1.000f,              // default value
                                                         juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (auto x, auto) { return juce::String(x*100.0f)+" %";
                                                        })  //lambda function parenthesis
                                                         ), //parameter float parenthesis
        
        std::make_unique<juce::AudioParameterInt>       (juce::ParameterID{"de-menuitem",1},
                                                         "Menu Item",
                                                         1, 5, 1),
        std::make_unique<juce::AudioParameterBool>      (juce::ParameterID{"01-prefilt",2},
                                                         "PreFiltering",
                                                         false),
        std::make_unique<juce::AudioParameterFloat>     (juce::ParameterID{"02-t60",3},
                                                         "Decay Time t60",
                                                         juce::NormalisableRange(0.170f,10.0f,0.0001f,0.425f),
                                                         3.200f,
                                                         juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (auto x, auto) {
                                                            if(x<1.0f) {return juce::String(x*1000.0f)+" ms";}
                                                            else {return juce::String(x)+" s";}
                                                        })
                                                         ),
        std::make_unique<juce::AudioParameterFloat>     (juce::ParameterID{"03-modamp",4},
                                                         "Modulation Amt",
                                                         juce::NormalisableRange(0.000f,20.000f,0.0001f,0.432f),
                                                         14.30f,
                                                         juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (auto x, auto) { return juce::String(x)+" samps";
                                                        })
                                                         ),
        std::make_unique<juce::AudioParameterFloat>     (juce::ParameterID{"04-modspd",4},
                                                         "Modulation Rate",
                                                         juce::NormalisableRange(0.000f,2.000f,0.0001f,0.5f),
                                                         1.470f,
                                                         juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (auto x, auto) { return juce::String(x)+" Hz";
                                                        })
                                                         ),
        std::make_unique<juce::AudioParameterFloat>     (juce::ParameterID{"05-damping",5},
                                                         "Damping",
                                                         juce::NormalisableRange(0.0f,10.0f,0.01f),
                                                         8.5f,
                                                         juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (auto x, auto) { return juce::String(x)+" atten";
                                                        })
                                                         ),
        std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { ParameterManager::matrixRotationSpeedID, 6 },
            "Matrix Rotation Speed",
            juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
            ParameterManager::defaultMatrixRotationSpeed,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " %"; }))
      }//4th item parenthesis
                  )//parameters parenthesis
{
    mConMan = std::make_unique<ConvolutionManager<float>>();
    for (int channel = 0; channel < 2; ++channel)
    {
        mLatRev[channel] = std::make_unique<LateReverbManager<double>>();
        mDWM[channel] = std::make_unique<DWmixer<double>>();
    }

    parameterManager = std::make_unique<ParameterManager>(
        parameters, *mDWM[0], *mDWM[1], *mLatRev[0], *mLatRev[1], *mConMan);
}

HybridrevjoAudioProcessor::~HybridrevjoAudioProcessor()
{
}

//==============================================================================
const juce::String HybridrevjoAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool HybridrevjoAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool HybridrevjoAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool HybridrevjoAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double HybridrevjoAudioProcessor::getTailLengthSeconds() const
{
    // Allow for both the feedback network and the cascaded all-pass decay.
    return mConMan->getLongestIRSeconds() + 2.0 * parameterManager->getDecayTime();
}

int HybridrevjoAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
                // so this should be at least 1, even if you're not really implementing programs.
}

int HybridrevjoAudioProcessor::getCurrentProgram()
{
    return 0;
}

void HybridrevjoAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String HybridrevjoAudioProcessor::getProgramName (int index)
{
    return {};
}

void HybridrevjoAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
void HybridrevjoAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto blockSize = juce::jmax(1, samplesPerBlock);
    drySamples.setSize(2, blockSize);
    roomFadeHalfSamples = juce::jmax(1, juce::roundToInt(sampleRate * ParameterSmoothing::seconds * 0.5));
    roomWetGain.reset(roomFadeHalfSamples);
    roomWetGain.setCurrentAndTargetValue(1.0f);
    roomFadeRemaining = 0;
    for (auto& mixer : mDWM)
        mixer->prepare(sampleRate);
    for (auto& late : mLatRev)
        late->setSamplingRate(static_cast<float>(sampleRate));

    // Apply the restored settings immediately before processing begins.
    parameterManager->applyParametersToDSP(true);
    mConMan->prepare(sampleRate, blockSize, getTotalNumOutputChannels());
}

void HybridrevjoAudioProcessor::releaseResources()
{
    drySamples.setSize(0, 0);
}

bool HybridrevjoAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();
    return (input == juce::AudioChannelSet::mono() && output == juce::AudioChannelSet::mono())
        || ((input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo())
            && output == juce::AudioChannelSet::stereo());
}

void HybridrevjoAudioProcessor::updateRoomTransition()
{
    if (roomFadeRemaining > 0)
        return;

    if (roomWetGain.getTargetValue() == 0.0f)
    {
        // Replace the IR and clear the old reverb state at the silent midpoint.
        if (mConMan->applyPendingRoomChange())
            for (auto& late : mLatRev)
                late->clear();

        roomWetGain.setTargetValue(1.0f);
        roomFadeRemaining = roomFadeHalfSamples;
    }
    else if (mConMan->hasPendingRoomChange())
    {
        roomWetGain.setTargetValue(0.0f);
        roomFadeRemaining = roomFadeHalfSamples;
    }
}

void HybridrevjoAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto inputChannels = getTotalNumInputChannels();
    const auto outputChannels = getTotalNumOutputChannels();
    const auto blockSize = drySamples.getNumSamples();
    if (blockSize == 0 || inputChannels == 0 || outputChannels == 0)
    {
        buffer.clear();
        return;
    }

    parameterManager->applyParametersToDSP();
    auto wet = juce::dsp::AudioBlock<float>(buffer).getSubsetChannelBlock(0, outputChannels);
    for (int offset = 0; offset < buffer.getNumSamples();)
    {
        updateRoomTransition();
        auto count = juce::jmin(blockSize, buffer.getNumSamples() - offset);
        if (roomFadeRemaining > 0)
            count = juce::jmin(count, roomFadeRemaining);
        for (int channel = 0; channel < inputChannels; ++channel)
            drySamples.copyFrom(channel, 0, buffer, channel, offset, count);

        // A mono send drives both sides of the stereo room impulse response.
        if (inputChannels == 1 && outputChannels == 2)
            buffer.copyFrom(1, offset, drySamples, 0, 0, count);

        auto wetChunk = wet.getSubBlock(offset, count);
        mConMan->processBlock(wetChunk);

        for (int channel = 0; channel < outputChannels; ++channel)
            mLatRev[channel]->processBuffer(wetChunk.getChannelPointer(channel), count);

        if (roomFadeRemaining > 0)
        {
            wetChunk.multiplyBy(roomWetGain);
            roomFadeRemaining -= count;
        }

        for (int channel = 0; channel < outputChannels; ++channel)
        {
            const auto* dry = drySamples.getReadPointer(inputChannels == 1 ? 0 : channel);
            mDWM[channel]->processBuffer(dry, wetChunk.getChannelPointer(channel), count);
        }
        offset += count;
    }
}

//==============================================================================
bool HybridrevjoAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* HybridrevjoAudioProcessor::createEditor()
{
    return new HybridrevjoAudioProcessorEditor (*this, parameters);
}

//==============================================================================
void HybridrevjoAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
    //DBG("SAVED STATE INFO IN" << "..." << "! ");
}

void HybridrevjoAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(parameterStateType))
        {
            auto state = juce::ValueTree::fromXml(*xml);
            if (!state.getChildWithProperty("id", ParameterManager::matrixRotationSpeedID).isValid())
            {
                // Presets saved before this parameter used the full feedback matrix.
                juce::ValueTree matrixState("PARAM");
                matrixState.setProperty("id", ParameterManager::matrixRotationSpeedID, nullptr);
                matrixState.setProperty("value", ParameterManager::defaultMatrixRotationSpeed, nullptr);
                state.appendChild(matrixState, nullptr);
            }
            parameters.replaceState(state);
        }
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HybridrevjoAudioProcessor();
}
