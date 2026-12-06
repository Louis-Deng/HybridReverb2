/*
  ==============================================================================

    PrimeUtil.h
    Created: 29 Jul 2024 10:21:11am
    Author:  Louis Deng

  ==============================================================================
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

class primeArray
{
public:
    // Build the catalogue before processing so decay automation can look up delays without allocating.
    void prepare(unsigned int maximumSample)
    {
        if (maximumSample <= preparedMaximum)
            return;

        std::vector<bool> composite(static_cast<size_t>(maximumSample) + 1);
        primes.clear();
        for (unsigned int candidate = 2; candidate <= maximumSample; ++candidate)
        {
            if (composite[candidate])
                continue;

            primes.push_back(candidate);
            if (candidate <= maximumSample / candidate)
                for (auto multiple = candidate * candidate; multiple <= maximumSample; multiple += candidate)
                    composite[multiple] = true;
        }
        preparedMaximum = maximumSample;
    }

    unsigned int closestPrime(float target) const
    {
        if (primes.empty())
            return 2;

        const auto upper = std::lower_bound(primes.begin(), primes.end(), target);
        if (upper == primes.begin())
            return *upper;
        if (upper == primes.end())
            return primes.back();

        const auto lower = *(upper - 1);
        return target - lower <= *upper - target ? lower : *upper;
    }

private:
    unsigned int preparedMaximum = 0;
    std::vector<unsigned int> primes;
};
