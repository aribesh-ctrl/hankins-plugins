#include "LinearPhaseEngine.h"

namespace heq
{
LinearPhaseEngine::LinearPhaseEngine() = default;

LinearPhaseEngine::~LinearPhaseEngine()
{
    delete pending.exchange (nullptr);
    for (auto& g : retired) delete g.exchange (nullptr);
    delete current;
    delete fadingOut;
}

void LinearPhaseEngine::freeRetired() { for (auto& g : retired) delete g.exchange (nullptr); }

void LinearPhaseEngine::retire (Kernels* k) noexcept
{
    if (k == nullptr) return;
    for (auto& g : retired) { Kernels* empty = nullptr; if (g.compare_exchange_strong (empty, k)) return; }
    // 32 cambios sin que el temporizador haya vaciado el cajon: no deberia ocurrir; se libera aqui antes que perder memoria
    delete k;
}

int LinearPhaseEngine::kernelSizeFor (int resolutionIndex, double fs)
{
    static const int base[] { 2048, 4096, 8192, 16384 };
    int k = base[juce::jlimit (0, 3, resolutionIndex)];
    if (fs > 50000.0)  k *= 2;   // 88.2 / 96 kHz
    if (fs > 100000.0) k *= 2;   // 176.4 / 192 kHz
    return k;
}

void LinearPhaseEngine::prepare (double fs, int maxBlockSize, int nCh)
{
    sampleRate = fs;
    numChannels = juce::jlimit (1, 2, nCh);

    juce::ignoreUnused (maxBlockSize);
    maxP = kernelSizeFor (3, fs) / B + 1;
    for (int c = 0; c < 2; ++c)
    {
        fdl[(size_t) c].assign ((size_t) (maxP * Bins), Cpx());
        inPrev[(size_t) c].assign ((size_t) B, 0.0f);
        inCur[(size_t) c].assign ((size_t) B, 0.0f);
        outBuf[(size_t) c].assign ((size_t) B, 0.0f);
    }
    work.assign ((size_t) (2 * N), 0.0f);
    acc.assign ((size_t) Bins, Cpx());
    acc2.assign ((size_t) Bins, Cpx());
    reset();
}

void LinearPhaseEngine::reset()
{
    for (auto& f : fdl) std::fill (f.begin(), f.end(), Cpx());
    for (auto* v : { &inPrev, &inCur, &outBuf }) for (auto& x : *v) std::fill (x.begin(), x.end(), 0.0f);
    fdlPos = 0; fifoPos = 0;
    // un filtro que estaba en fundido pasa a ser el actual
    if (auto* p = pending.exchange (nullptr)) { delete current; current = p; }
    delete fadingOut; fadingOut = nullptr;
}

void LinearPhaseEngine::rebuild (const std::array<BandSnapshot, kNumBands>& bands, int resolutionIndex)
{
    const int K = kernelSizeFor (resolutionIndex, sampleRate);
    const int bins = K / 2 + 1;

    std::array<BandDesign, kNumBands> designs;
    for (int b = 0; b < kNumBands; ++b)
        if (bands[(size_t) b].active)
            designs[(size_t) b] = designBand (bands[(size_t) b].settings, sampleRate);

    std::vector<double> t00 ((size_t) bins), t01 ((size_t) bins), t10 ((size_t) bins), t11 ((size_t) bins);
    bool hasCross = false;

    for (int k = 0; k < bins; ++k)
    {
        const double w = 2.0 * kPi * k / K;
        double hl = 1.0, hr = 1.0, hm = 1.0, hs = 1.0;

        for (int b = 0; b < kNumBands; ++b)
        {
            const auto& snap = bands[(size_t) b];
            if (! snap.active)
                continue;

            const double m = bandMagnitude (designs[(size_t) b], w);

            if (numChannels == 1) { hl *= m; continue; }

            switch (snap.placement)
            {
                case Placement::Stereo: hl *= m; hr *= m; break;
                case Placement::Left:   hl *= m; break;
                case Placement::Right:  hr *= m; break;
                case Placement::Mid:    hm *= m; break;
                case Placement::Side:   hs *= m; break;
            }
        }

        const double sum = 0.5 * (hm + hs), diff = 0.5 * (hm - hs);
        t00[(size_t) k] = hl * sum;
        t01[(size_t) k] = hr * diff;
        t10[(size_t) k] = hl * diff;
        t11[(size_t) k] = hr * sum;

        if (std::abs (diff) > 1.0e-6)
            hasCross = true;
    }

    // Los filtros cruzados solo se usan si hay bandas Mid/Side (y un rato
    // despues, para que el fundido hacia el filtro nulo termine limpio).
    if (hasCross) crossHoldTicks = 30;
    else if (crossHoldTicks > 0) --crossHoldTicks;
    crossWasActive = numChannels > 1 && (hasCross || crossHoldTicks > 0);

    freeRetired();
    auto k = makeKernels ({ t00, t01, t10, t11 }, K, crossWasActive);
    delete pending.exchange (k.release());   // si habia uno sin estrenar, se sustituye
    latency.store (K / 2 + B);               // el FIR centrado mas un bloque de la convolucion
}

std::unique_ptr<LinearPhaseEngine::Kernels> LinearPhaseEngine::makeKernels (const std::array<std::vector<double>, 4>& resp, int K, bool cross)
{
    auto kr = std::make_unique<Kernels>();
    kr->K = K; kr->P = (K + B - 1) / B; kr->cross = cross;
    const int order = juce::roundToInt (std::log2 ((double) K));
    if (fft == nullptr || fftOrder != order)
    {
        fft = std::make_unique<juce::dsp::FFT> (order);
        fftOrder = order;
    }
    fftBuffer.assign ((size_t) (2 * K), 0.0f);
    std::vector<float> ir ((size_t) K), part ((size_t) (2 * N));
    for (int idx = 0; idx < 4; ++idx)
    {
        if ((idx == 1 || idx == 2) && ! cross) continue;
        if (numChannels == 1 && idx != 0) continue;
        // Espectro real (fase cero) -> impulso centrado en K/2 con ventana de Hann
        std::fill (fftBuffer.begin(), fftBuffer.end(), 0.0f);
        const int bins = K / 2 + 1;
        for (int k = 0; k < bins; ++k) fftBuffer[(size_t) (2 * k)] = (float) resp[(size_t) idx][(size_t) k];
        fft->performRealOnlyInverseTransform (fftBuffer.data());
        for (int n = 0; n < K; ++n)
        {
            const int src = (n + K / 2) % K;
            const double win = 0.5 - 0.5 * std::cos (2.0 * kPi * n / K);
            ir[(size_t) n] = (float) (fftBuffer[(size_t) src] * win);
        }
        // Particiones de B muestras, cada una transformada a N = 2B
        auto& H = kr->H[(size_t) idx];
        H.assign ((size_t) (kr->P * Bins), Cpx());
        for (int p = 0; p < kr->P; ++p)
        {
            std::fill (part.begin(), part.end(), 0.0f);
            for (int n = 0; n < B && p * B + n < K; ++n) part[(size_t) n] = ir[(size_t) (p * B + n)];
            fftN.performRealOnlyForwardTransform (part.data());
            for (int b = 0; b < Bins; ++b) H[(size_t) (p * Bins + b)] = Cpx (part[(size_t) (2 * b)], part[(size_t) (2 * b + 1)]);
        }
    }
    return kr;
}

// Un bloque de B muestras: espectro de la entrada al historial y suma de particiones
void LinearPhaseEngine::computeBlock()
{
    // filtro nuevo pendiente: el actual pasa a fundirse durante este bloque
    if (auto* p = pending.exchange (nullptr))
    {
        retire (fadingOut);
        fadingOut = current; current = p;
    }
    const int nIn = numChannels;
    fdlPos = (fdlPos + maxP - 1) % maxP;
    for (int c = 0; c < nIn; ++c)
    {
        std::fill (work.begin(), work.end(), 0.0f);
        std::copy (inPrev[(size_t) c].begin(), inPrev[(size_t) c].end(), work.begin());
        std::copy (inCur[(size_t) c].begin(), inCur[(size_t) c].end(), work.begin() + B);
        fftN.performRealOnlyForwardTransform (work.data());
        auto* slot = fdl[(size_t) c].data() + fdlPos * Bins;
        for (int b = 0; b < Bins; ++b) slot[b] = Cpx (work[(size_t) (2 * b)], work[(size_t) (2 * b + 1)]);
        inPrev[(size_t) c] = inCur[(size_t) c];
    }

    auto convolve = [&] (const Kernels& kr, int outCh, std::vector<Cpx>& a)
    {
        std::fill (a.begin(), a.end(), Cpx());
        if (kr.K == 0) return false;
        for (int inC = 0; inC < nIn; ++inC)
        {
            const int idx = nIn == 1 ? 0 : outCh * 2 + inC;   // 00 01 / 10 11
            if ((idx == 1 || idx == 2) && ! kr.cross) continue;
            const auto& H = kr.H[(size_t) idx];
            if (H.empty()) continue;
            const int P = juce::jmin (kr.P, maxP);
            for (int p = 0; p < P; ++p)
            {
                const auto* x = fdl[(size_t) inC].data() + ((fdlPos + p) % maxP) * Bins;
                const auto* h = H.data() + p * Bins;
                for (int b = 0; b < Bins; ++b) a[(size_t) b] += x[b] * h[b];
            }
        }
        return true;
    };
    auto toTime = [&] (const std::vector<Cpx>& a, float* out, float gainStart, float gainEnd, bool add)
    {
        for (int b = 0; b < Bins; ++b) { work[(size_t) (2 * b)] = a[(size_t) b].real(); work[(size_t) (2 * b + 1)] = a[(size_t) b].imag(); }
        fftN.performRealOnlyInverseTransform (work.data());
        for (int n = 0; n < B; ++n)
        {
            const float g = gainStart + (gainEnd - gainStart) * (n + 1) / (float) B;
            const float y = work[(size_t) (B + n)] * g;   // solapamiento-descarte: la segunda mitad es valida
            out[n] = add ? out[n] + y : y;
        }
    };
    for (int oc = 0; oc < nIn; ++oc)
    {
        auto* out = outBuf[(size_t) oc].data();
        if (current != nullptr && convolve (*current, oc, acc)) toTime (acc, out, fadingOut != nullptr ? 0.0f : 1.0f, 1.0f, false);
        else std::fill (out, out + B, 0.0f);
        if (fadingOut != nullptr && convolve (*fadingOut, oc, acc2)) toTime (acc2, out, 1.0f, 0.0f, true);
    }
    if (fadingOut != nullptr) { retire (fadingOut); fadingOut = nullptr; }
}

void LinearPhaseEngine::process (juce::dsp::AudioBlock<float>& block)
{
    const int n = (int) block.getNumSamples();
    const int nCh = juce::jmin ((int) block.getNumChannels(), numChannels);
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < nCh; ++c)
        {
            auto* x = block.getChannelPointer ((size_t) c);
            inCur[(size_t) c][(size_t) fifoPos] = x[i];
            x[i] = outBuf[(size_t) c][(size_t) fifoPos];   // salida con un bloque de retraso
        }
        if (++fifoPos == B) { fifoPos = 0; computeBlock(); }
    }
}

} // namespace heq
