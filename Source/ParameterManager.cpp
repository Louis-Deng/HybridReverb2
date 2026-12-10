#include "ParameterManager.h"

ParameterManager::ParameterManager(juce::AudioProcessorValueTreeState& state, MixerBank& mixBank, LateBank& lateBank,
                                   RoomBank& roomBank)
    : mixers(mixBank), lateReverbs(lateBank), convolutions(roomBank), mix(state.getRawParameterValue("00-allmix")),
      room(state.getRawParameterValue("de-menuitem")), decay(state.getRawParameterValue("02-t60")),
      modulationAmount(state.getRawParameterValue("03-modamp")),
      modulationRate(state.getRawParameterValue("04-modspd")), damping(state.getRawParameterValue("05-damping")),
      matrixRotationSpeed(state.getRawParameterValue(matrixRotationSpeedID)),
      stereoBleed(state.getRawParameterValue(stereoBleedID)), bleedDelay(state.getRawParameterValue(bleedDelayID)),
      earlyReflectionsMix(state.getRawParameterValue(earlyReflectionsMixID)),
      lateReverbMix(state.getRawParameterValue(lateReverbMixID))
{
}

void ParameterManager::applyParametersToDSP(int channels, bool force)
{
    const Values current{mix->load(std::memory_order_relaxed),
                         static_cast<int>(room->load(std::memory_order_relaxed)),
                         static_cast<float>(getDecayTime()),
                         modulationAmount->load(std::memory_order_relaxed),
                         modulationRate->load(std::memory_order_relaxed),
                         damping->load(std::memory_order_relaxed),
                         matrixRotationSpeed->load(std::memory_order_relaxed)};

    for (int channel = 0; channel < channels; ++channel)
    {
        if (lateReverbs[channel] == nullptr)
            continue;
        auto& late = *lateReverbs[channel];
        if (force || current.mix != applied.mix)
            mixers[channel].injectProportion(current.mix, force);
        if (force || current.decay != applied.decay)
        {
            late.t60ToLBCFLength(current.decay, force);
            late.t60ToAPLength(current.decay, force);
        }
        if (force || current.modulationAmount != applied.modulationAmount)
            late.changeModulationAmp(current.modulationAmount, force);
        if (force || current.modulationRate != applied.modulationRate)
            late.changeModulationSpd(current.modulationRate, force);
        if (force || current.damping != applied.damping)
            late.changeDamping(current.damping, force);
        if (force || current.matrixRotationSpeed != applied.matrixRotationSpeed)
            late.setMatrixBlend(current.matrixRotationSpeed / 100.0, force);
    }

    if (force || current.room != applied.room)
        for (auto& convolution : convolutions)
            if (convolution != nullptr)
                convolution->changeIR(current.room);

    applied = current;
}

double ParameterManager::getDecayTime() const noexcept
{
    return decay->load(std::memory_order_relaxed);
}
