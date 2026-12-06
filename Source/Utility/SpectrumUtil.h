/*
  ==============================================================================

    SpectrumUtil.h
    Created: 26 Sep 2024 12:35:54pm
    Author:  Louis Deng

  ==============================================================================
*/

#pragma once

#include <cmath>
#include <cstdint>

namespace SpectrumUtil
{
    inline float amp2db(float amp)
    {
        float dbNegative;
        dbNegative = 20.0f * std::log10(amp);
        
        return dbNegative;
    }
    
    /// fft bin to frequency conversion - probably won't use this one in spectrometer
    inline float bin2freq(float sr, std::uint32_t maxBin, std::uint32_t bin)
    {
        float freqInterval = sr / static_cast<float>(maxBin - 1);
        float frequency;
        frequency = freqInterval * static_cast<float>(bin);
        return frequency;
    }
}
