#pragma once

// ============================================================================
//  STFT en tiempo real con reconstruccion perfecta (Hann de analisis y de
//  sintesis, solape del 75 %). Lo usan Niebla NR, Brissa (modo espectral)
//  y Loud&Clear.
//
//  Latencia: N muestras (tamano de la FFT). Si el callback no toca los bins,
//  la salida es la entrada retrasada N muestras (error ~1e-7).
// ============================================================================

#include <juce_dsp/juce_dsp.h>
#include <complex>
#include <functional>
#include <vector>

namespace spec
{
class Stft
{
public:
    // bins[c] apunta a numBins valores complejos del canal c (de 0 a N/2)
    using FrameFn = std::function<void (std::complex<float>** bins, int nCh, int numBins)>;

    void prepare (int fftOrder, int numChannels, FrameFn fn)
    {
        order = fftOrder; N = 1 << order; hop = N / 4; nCh = juce::jlimit (1, 2, numChannels);
        fft = std::make_unique<juce::dsp::FFT> (order);
        window.resize ((size_t) N);
        for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
        for (int c = 0; c < 2; ++c)
        {
            hist[(size_t) c].assign ((size_t) N, 0.0f);
            ola[(size_t) c].assign ((size_t) N, 0.0f);
            work[(size_t) c].assign ((size_t) N * 2, 0.0f);
            bins[(size_t) c].assign ((size_t) N / 2 + 1, {});
        }
        onFrame = std::move (fn);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { std::fill (hist[(size_t) c].begin(), hist[(size_t) c].end(), 0.0f); std::fill (ola[(size_t) c].begin(), ola[(size_t) c].end(), 0.0f); }
        writePos = 0; k = 0;
    }

    int latency() const { return N; }
    int size() const { return N; }
    int hopSize() const { return hop; }

    // Procesa en el sitio
    void process (float* const* chans, int numCh, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < nCh; ++c)
            {
                const float x = c < numCh ? chans[c][i] : chans[0][i];
                hist[(size_t) c][(size_t) writePos] = x;
                const float y = ola[(size_t) c][(size_t) k];
                if (c < numCh) chans[c][i] = y;
            }
            writePos = (writePos + 1) % N;
            if (++k == hop) { k = 0; frame(); }
        }
    }

private:
    void frame()
    {
        std::complex<float>* ptrs[2] {};
        for (int c = 0; c < nCh; ++c)
        {
            auto& w = work[(size_t) c];
            const auto& h = hist[(size_t) c];
            for (int i = 0; i < N; ++i) w[(size_t) i] = h[(size_t) ((writePos + i) % N)] * window[(size_t) i];   // del mas antiguo al mas nuevo
            std::fill (w.begin() + N, w.end(), 0.0f);
            fft->performRealOnlyForwardTransform (w.data(), true);
            auto& b = bins[(size_t) c];
            for (int j = 0; j <= N / 2; ++j) b[(size_t) j] = { w[(size_t) (2 * j)], w[(size_t) (2 * j + 1)] };
            ptrs[c] = b.data();
        }
        if (onFrame) onFrame (ptrs, nCh, N / 2 + 1);
        const float norm = 1.0f / 1.5f;   // suma de Hann^2 con solape del 75 %
        for (int c = 0; c < nCh; ++c)
        {
            auto& w = work[(size_t) c];
            const auto& b = bins[(size_t) c];
            for (int j = 0; j <= N / 2; ++j) { w[(size_t) (2 * j)] = b[(size_t) j].real(); w[(size_t) (2 * j + 1)] = b[(size_t) j].imag(); }
            for (int j = N / 2 + 1; j < N; ++j) { w[(size_t) (2 * j)] = b[(size_t) (N - j)].real(); w[(size_t) (2 * j + 1)] = -b[(size_t) (N - j)].imag(); }
            fft->performRealOnlyInverseTransform (w.data());
            auto& o = ola[(size_t) c];
            // desplazar la salida un salto y sumar la nueva trama
            std::copy (o.begin() + hop, o.end(), o.begin());
            std::fill (o.end() - hop, o.end(), 0.0f);
            for (int i = 0; i < N; ++i) o[(size_t) i] += w[(size_t) i] * window[(size_t) i] * norm;
        }
    }

    int order = 10, N = 1024, hop = 256, nCh = 2, writePos = 0, k = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window;
    std::array<std::vector<float>, 2> hist, ola, work;
    std::array<std::vector<std::complex<float>>, 2> bins;
    FrameFn onFrame;
};
} // namespace spec
