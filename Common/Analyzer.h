#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include <algorithm>

// FIFO sin bloqueos para enviar audio del hilo de audio al analizador
struct AnalyzerFifo
{
    static constexpr int size = 1 << 15;
    juce::AbstractFifo fifo { size };
    std::vector<float> data = std::vector<float> ((size_t) size, 0.0f);

    void push (const float* samples, int n)
    {
        const auto scope = fifo.write (juce::jmin (n, fifo.getFreeSpace()));
        if (scope.blockSize1 > 0) std::copy (samples, samples + scope.blockSize1, data.begin() + scope.startIndex1);
        if (scope.blockSize2 > 0) std::copy (samples + scope.blockSize1, samples + scope.blockSize1 + scope.blockSize2, data.begin() + scope.startIndex2);
    }

    int pull (float* dest, int maxN)
    {
        const auto scope = fifo.read (juce::jmin (maxN, fifo.getNumReady()));
        if (scope.blockSize1 > 0) std::copy (data.begin() + scope.startIndex1, data.begin() + scope.startIndex1 + scope.blockSize1, dest);
        if (scope.blockSize2 > 0) std::copy (data.begin() + scope.startIndex2, data.begin() + scope.startIndex2 + scope.blockSize2, dest + scope.blockSize1);
        return scope.blockSize1 + scope.blockSize2;
    }
};

