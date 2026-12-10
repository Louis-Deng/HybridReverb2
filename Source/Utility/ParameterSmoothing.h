#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace ParameterSmoothing
{
inline constexpr double seconds = 0.02;

template <typename Value> void setTarget(juce::SmoothedValue<Value>& smoother, Value target, bool immediate) noexcept
{
    if (immediate)
        smoother.setCurrentAndTargetValue(target);
    else
        smoother.setTargetValue(target);
}
} // namespace ParameterSmoothing
