#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const juce::Identifier parameterStateType("PVT");
constexpr int defaultProgram = 0;
constexpr float defaultBleedDelay = 3.0f;
constexpr float defaultStageMix = 100.0f;

float getMissingStateValue(const juce::RangedAudioParameter& parameter)
{
    // Keep the original signal path for sessions saved before these controls existed.
    if (parameter.paramID == ParameterManager::stereoBleedID)
        return 0.0f;
    if (parameter.paramID == ParameterManager::earlyReflectionsMixID
        || parameter.paramID == ParameterManager::lateReverbMixID)
        return 100.0f;

    return parameter.convertFrom0to1(parameter.getDefaultValue());
}

auto makePercentParameter(const char* id, const char* name,
                          juce::NormalisableRange<float> range, float defaultValue, int version = 7)
{
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, version }, name,
        range, defaultValue,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(
            [](float value, int) { return juce::String(value, 1) + " %"; }));
}

juce::NormalisableRange<float> makeBleedDelayRange()
{
    juce::NormalisableRange<float> range { 0.0f, StereoBleed::maxDelayPercent, 0.1f };
    range.setSkewForCentre(defaultBleedDelay);
    return range;
}

juce::NormalisableRange<float> makeStageMixRange()
{
    juce::NormalisableRange<float> range { 0.0f, 150.0f, 0.1f };
    // Keep the normalized mapping used by existing host automation.
    range.setSkewForCentre(50.0f);
    return range;
}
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
                                                         0.500f,              // default value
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
            100.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction(
                [](float value, int) { return juce::String(value, 1) + " %"; })),
        makePercentParameter(ParameterManager::stereoBleedID, "Stereo Bleed", { 0.0f, 50.0f, 0.1f },
                             35.0f),
        makePercentParameter(ParameterManager::bleedDelayID, "Bleed Delay", makeBleedDelayRange(),
                             defaultBleedDelay),
        makePercentParameter(ParameterManager::earlyReflectionsMixID, "Early Reflections Mix",
                             makeStageMixRange(), defaultStageMix, 8),
        makePercentParameter(ParameterManager::lateReverbMixID, "Late Reverb Mix",
                             makeStageMixRange(), defaultStageMix, 9)
      }//4th item parenthesis
                  )//parameters parenthesis
{
    rooms[0] = std::make_unique<ConvolutionManager<float>>();
    parameterManager = std::make_unique<ParameterManager>(parameters, mDWM, mLatRev, rooms);
    signalMeters.setLayout(getTotalNumInputChannels(), getTotalNumOutputChannels());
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
    const auto maxBleedDelay = rooms[0]->getLongestRT60Seconds() * StereoBleed::maxDelayPercent / 100.0;
    return rooms[0]->getLongestIRSeconds() + 2.0 * parameterManager->getDecayTime() + maxBleedDelay;
}

int HybridrevjoAudioProcessor::getNumPrograms()
{
    return 1;
}

int HybridrevjoAudioProcessor::getCurrentProgram()
{
    return defaultProgram;
}

void HybridrevjoAudioProcessor::setCurrentProgram (int index)
{
    if (index != defaultProgram)
        return;

    for (auto* parameter : getParameters())
    {
        const auto value = parameter->getDefaultValue();
        if (parameter->getValue() != value)
            parameter->setValueNotifyingHost(value);
    }
}

const juce::String HybridrevjoAudioProcessor::getProgramName (int index)
{
    return index == defaultProgram ? juce::String("Default") : juce::String();
}

void HybridrevjoAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
void HybridrevjoAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto blockSize = juce::jmax(1, samplesPerBlock);
    preparedInputs = getTotalNumInputChannels();
    preparedOutputs = getTotalNumOutputChannels();
    const bool surround = preparedOutputs == surroundChannels;
    drySamples.setSize(preparedInputs, blockSize);
    reverbMeters.prepare(sampleRate, juce::jmin(preparedOutputs, ReverbMeterState::maxChannels));
    signalMeters.prepare(sampleRate, preparedInputs, preparedOutputs);
    lateBypassSamples.setSize(preparedOutputs, blockSize);
    roomFadeHalfSamples = juce::jmax(1, juce::roundToInt(sampleRate * ParameterSmoothing::seconds * 0.5));
    roomWetGain.reset(roomFadeHalfSamples);
    roomWetGain.setCurrentAndTargetValue(1.0f);
    roomFadeRemaining = 0;
    for (int channel = 0; channel < preparedOutputs; ++channel)
    {
        if (surround && channel == lfeChannel)
            continue;
        mDWM[channel].prepare(sampleRate);
        if (mLatRev[channel] == nullptr)
            mLatRev[channel] = std::make_unique<LateReverbManager<double>>();
        mLatRev[channel]->setSamplingRate(static_cast<float>(sampleRate));
    }
    for (size_t group = 1; group < rooms.size(); ++group)
    {
        if (surround && rooms[group] == nullptr)
            rooms[group] = std::make_unique<ConvolutionManager<float>>();
        else if (!surround)
            rooms[group].reset();
    }

    // Apply the restored settings immediately before processing begins.
    parameterManager->applyParametersToDSP(preparedOutputs, true);
    rooms[0]->prepare(sampleRate, blockSize, juce::jmin(preparedOutputs, 2));
    if (surround)
    {
        rooms[1]->prepare(sampleRate, blockSize, 1);
        rooms[2]->prepare(sampleRate, blockSize, 2);
    }
    for (auto& mixer : earlyReflectionsMix)
    {
        mixer.prepare(sampleRate);
        mixer.injectProportion(parameterManager->getEarlyReflectionsMix(), true);
    }
    for (auto& mixer : lateReverbMix)
    {
        mixer.prepare(sampleRate);
        mixer.injectProportion(parameterManager->getLateReverbMix(), true);
    }
    stereoBleed.prepare(sampleRate, rooms[0]->getLongestRT60Seconds(), parameterManager->getStereoBleedGain(),
                        rooms[0]->getActiveRT60Seconds(), parameterManager->getBleedDelayPercent());
}

void HybridrevjoAudioProcessor::releaseResources()
{
    drySamples.setSize(0, 0);
    lateBypassSamples.setSize(0, 0);
    reverbMeters.reset();
    signalMeters.reset();
}

bool HybridrevjoAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();
    const auto surround = juce::AudioChannelSet::create5point1();
    return (input == surround && output == surround)
        || (input == juce::AudioChannelSet::mono() && output == juce::AudioChannelSet::mono())
        || ((input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo())
            && output == juce::AudioChannelSet::stereo());
}

void HybridrevjoAudioProcessor::processorLayoutsChanged()
{
    signalMeters.setLayout(getTotalNumInputChannels(), getTotalNumOutputChannels());
}

void HybridrevjoAudioProcessor::updateRoomTransition(float bleedDelayPercent)
{
    if (roomFadeRemaining > 0)
        return;

    if (roomWetGain.getTargetValue() == 0.0f)
    {
        // Replace the IR and clear the old reverb state at the silent midpoint.
        if (rooms[0]->applyPendingRoomChange())
        {
            for (size_t group = 1; group < rooms.size(); ++group)
                if (rooms[group] != nullptr)
                    rooms[group]->applyPendingRoomChange();
            for (auto& late : mLatRev)
                if (late != nullptr)
                    late->clear();
            stereoBleed.reset(stereoBleed.delayInSamples(rooms[0]->getActiveRT60Seconds(), bleedDelayPercent));
        }

        roomWetGain.setTargetValue(1.0f);
        roomFadeRemaining = roomFadeHalfSamples;
    }
    else if (rooms[0]->hasPendingRoomChange())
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
    const bool surround = outputChannels == surroundChannels;
    if (blockSize == 0 || inputChannels == 0 || outputChannels == 0
        || inputChannels != preparedInputs || outputChannels != preparedOutputs)
    {
        buffer.clear();
        return;
    }

    parameterManager->applyParametersToDSP(outputChannels);
    const auto earlyMix = parameterManager->getEarlyReflectionsMix();
    const auto lateMix = parameterManager->getLateReverbMix();
    for (int channel = 0; channel < outputChannels; ++channel)
    {
        earlyReflectionsMix[channel].injectProportion(earlyMix, false);
        lateReverbMix[channel].injectProportion(lateMix, false);
    }
    const bool meter = reverbMeters.beginBlock(earlyMix, lateMix);
    const bool meterIO = signalMeters.beginBlock();
    if (meterIO)
        signalMeters.measure(SignalMeterState::Port::input, buffer);
    const auto bleedGain = parameterManager->getStereoBleedGain();
    const auto bleedDelayPercent = parameterManager->getBleedDelayPercent();
    auto wet = juce::dsp::AudioBlock<float>(buffer).getSubsetChannelBlock(0, outputChannels);
    for (int offset = 0; offset < buffer.getNumSamples();)
    {
        updateRoomTransition(bleedDelayPercent);
        auto count = juce::jmin(blockSize, buffer.getNumSamples() - offset);
        if (meter)
            count = juce::jmin(count, reverbMeters.samplesRemaining());
        if (roomFadeRemaining > 0)
            count = juce::jmin(count, roomFadeRemaining);
        for (int channel = 0; channel < inputChannels; ++channel)
            drySamples.copyFrom(channel, 0, buffer, channel, offset, count);

        // A mono send drives both sides of the stereo room impulse response.
        if (inputChannels == 1 && outputChannels == 2)
            buffer.copyFrom(1, offset, drySamples, 0, 0, count);

        auto wetChunk = wet.getSubBlock(offset, count);
        auto front = wetChunk.getSubsetChannelBlock(0, juce::jmin(outputChannels, 2));
        rooms[0]->processBlock(front);
        if (surround)
        {
            auto centre = wetChunk.getSubsetChannelBlock(2, 1);
            auto surrounds = wetChunk.getSubsetChannelBlock(4, 2);
            rooms[1]->processBlock(centre);
            rooms[2]->processBlock(surrounds);
        }

        for (int channel = 0; channel < outputChannels; ++channel)
        {
            const auto* dry = drySamples.getReadPointer(inputChannels == 1 ? 0 : channel);
            if (surround && channel == lfeChannel)
                continue;
            auto* early = wetChunk.getChannelPointer(channel);
            const bool meterChannel = meter && channel < ReverbMeterState::maxChannels;
            if (meterChannel)
            {
                auto& accumulator = reverbMeters.accumulator(channel);
                auto gain = earlyReflectionsMix[channel].wetGainSmoother();
                for (int i = 0; i < count; ++i)
                {
                    accumulator.add(ReverbMeterState::dry, dry[i]);
                    accumulator.add(ReverbMeterState::early, early[i] * gain.getNextValue());
                }
            }
            earlyReflectionsMix[channel].processBuffer(dry, early, count);
            lateBypassSamples.copyFrom(channel, 0, early, count);
            if (meterChannel)
                mLatRev[channel]->processMeteredBuffer(early, count, reverbMeters.accumulator(channel),
                                                      lateReverbMix[channel].wetGainSmoother());
            else
                mLatRev[channel]->processBuffer(early, count);
        }
        if (meter)
            reverbMeters.finishChunk(count, juce::jmin(outputChannels, ReverbMeterState::maxChannels));

        if (outputChannels >= 2)
            stereoBleed.process(front, bleedGain,
                                stereoBleed.delayInSamples(rooms[0]->getActiveRT60Seconds(), bleedDelayPercent));

        for (int channel = 0; channel < outputChannels; ++channel)
            if (!surround || channel != lfeChannel)
                lateReverbMix[channel].processBuffer(lateBypassSamples.getReadPointer(channel),
                                                   wetChunk.getChannelPointer(channel), count);

        if (roomFadeRemaining > 0)
        {
            wetChunk.multiplyBy(roomWetGain);
            roomFadeRemaining -= count;
        }

        for (int channel = 0; channel < outputChannels; ++channel)
        {
            const auto* dry = drySamples.getReadPointer(inputChannels == 1 ? 0 : channel);
            // The LFE channel is carried through without room processing or crossfeed.
            if (surround && channel == lfeChannel)
                buffer.copyFrom(channel, offset, dry, count);
            else
                mDWM[channel].processBuffer(dry, wetChunk.getChannelPointer(channel), count);
        }
        offset += count;
    }
    if (meterIO)
        signalMeters.measure(SignalMeterState::Port::output, buffer);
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
            for (auto* processorParameter : getParameters())
            {
                const auto* parameter = dynamic_cast<const juce::RangedAudioParameter*>(processorParameter);
                if (parameter == nullptr)
                    continue;

                auto entry = state.getChildWithProperty("id", parameter->paramID);
                if (!entry.isValid())
                {
                    entry = juce::ValueTree("PARAM");
                    entry.setProperty("id", parameter->paramID, nullptr);
                    state.appendChild(entry, nullptr);
                }

                if (!entry.hasProperty("value"))
                    entry.setProperty("value", getMissingStateValue(*parameter), nullptr);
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
