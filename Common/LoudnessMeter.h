#pragma once

// ============================================================================
//  Motor de medida de Caja Negra.
//
//  Sonoridad segun ITU-R BS.1770-4 / EBU R128 (EBU Tech 3341 y 3342):
//   - Ponderacion K: filtro de estanteria + paso alto RLB (coeficientes
//     calculados para cualquier frecuencia de muestreo, como libebur128).
//   - Momentanea: ventana de 400 ms. Corto plazo: 3 s. Ambas cada 100 ms.
//   - Integrada: bloques de 400 ms con 75 % de solape, puerta absoluta de
//     -70 LUFS y relativa de -10 LU.
//   - LRA (rango de sonoridad): valores de corto plazo, puerta absoluta
//     -70 LUFS y relativa -20 LU, percentiles 10 y 95.
//   - True peak: sobremuestreo x4 (x2 por encima de 192 kHz) con interpolador FIR.
//  Integrada y LRA usan histogramas de 0,01 LU, asi el hilo de audio nunca
//  reserva memoria por largo que sea el tema.
//
//  Ademas: correlacion de fase (total y solo graves), balance L/R,
//  continua (DC), historial para la grafica y muestras para el goniometro.
// ============================================================================

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace hs::meter
{
constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

// Histograma de sonoridad (-70 a +10 LUFS en pasos de 0,01 LU)
class LoudnessHistogram
{
public:
    static constexpr double lo = -70.0, step = 0.01;
    static constexpr int bins = 8000;

    void reset() { std::fill (counts.begin(), counts.end(), 0u); }

    void add (double lufs)
    {
        if (lufs < lo) return;
        counts[(size_t) juce::jlimit (0, bins - 1, (int) ((lufs - lo) / step))]++;
    }

    static double centre (int i) { return lo + (i + 0.5) * step; }

    // Sonoridad integrada con puerta relativa de "relGate" LU
    double gatedLoudness (double relGate) const
    {
        double e = 0; unsigned long n = 0;
        for (int i = 0; i < bins; ++i) if (counts[(size_t) i]) { e += counts[(size_t) i] * energy (centre (i)); n += counts[(size_t) i]; }
        if (n == 0) return -100.0;
        const double thr = loudness (e / n) + relGate;
        e = 0; n = 0;
        for (int i = 0; i < bins; ++i)
            if (counts[(size_t) i] && centre (i) >= thr) { e += counts[(size_t) i] * energy (centre (i)); n += counts[(size_t) i]; }
        return n == 0 ? -100.0 : loudness (e / n);
    }

    // LRA: percentiles 10 y 95 de los valores por encima de la puerta relativa
    double range (double relGate) const
    {
        double e = 0; unsigned long n = 0;
        for (int i = 0; i < bins; ++i) if (counts[(size_t) i]) { e += counts[(size_t) i] * energy (centre (i)); n += counts[(size_t) i]; }
        if (n == 0) return 0.0;
        const double thr = loudness (e / n) + relGate;
        unsigned long total = 0;
        for (int i = 0; i < bins; ++i) if (centre (i) >= thr) total += counts[(size_t) i];
        if (total < 2) return 0.0;
        auto percentile = [&] (double p)
        {
            const unsigned long target = (unsigned long) std::floor (p * (double) (total - 1));
            unsigned long acc = 0;
            for (int i = 0; i < bins; ++i)
            {
                if (centre (i) < thr) continue;
                acc += counts[(size_t) i];
                if (acc > target) return centre (i);
            }
            return centre (bins - 1);
        };
        return percentile (0.95) - percentile (0.10);
    }

    static double energy (double lufs)   { return std::pow (10.0, (lufs + 0.691) / 10.0); }
    static double loudness (double ms)   { return ms > 0 ? -0.691 + 10.0 * std::log10 (ms) : -100.0; }

private:
    std::vector<unsigned> counts = std::vector<unsigned> ((size_t) bins, 0u);
};

// Interpolador para true peak (FIR de fase lineal, ventana de Kaiser)
class TruePeak
{
public:
    void prepare (double fs)
    {
        factor = fs < 200000.0 ? 4 : 2;
        constexpr int tapsPerPhase = 48;
        taps = tapsPerPhase;
        coeffs.assign ((size_t) (factor * taps), 0.0f);
        const int N = factor * taps;
        const double beta = 8.0, fc = 0.5 / factor * 0.95;   // corte un poco por debajo de Nyquist
        auto bessel0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        for (int n = 0; n < N; ++n)
        {
            const double m = n - (N - 1) / 2.0;
            const double sinc = m == 0 ? 1.0 : std::sin (2 * kPi * fc * m) / (kPi * m * 2 * fc);
            const double w = bessel0 (beta * std::sqrt (1.0 - std::pow (2.0 * n / (N - 1) - 1.0, 2))) / bessel0 (beta);
            coeffs[(size_t) n] = (float) (sinc * w * 2 * fc * factor);
        }
        for (auto& h : hist) h.assign ((size_t) taps, 0.0f);
        pos = { 0, 0 };
    }

    void reset() { for (auto& h : hist) std::fill (h.begin(), h.end(), 0.0f); }

    // Devuelve el pico absoluto (lineal) entre muestras de este canal
    inline float process (int ch, float x) noexcept
    {
        auto& h = hist[(size_t) ch];
        h[(size_t) pos[ch]] = x;
        float peak = std::abs (x);
        if (factor > 1)
            for (int ph = 0; ph < factor; ++ph)
            {
                double acc = 0;
                int idx = pos[ch];
                for (int k = 0; k < taps; ++k)
                {
                    acc += coeffs[(size_t) (k * factor + ph)] * h[(size_t) idx];
                    idx = idx == 0 ? taps - 1 : idx - 1;
                }
                peak = std::max (peak, (float) std::abs (acc));
            }
        pos[ch] = (pos[ch] + 1) % taps;
        return peak;
    }

private:
    int factor = 4, taps = 16;
    std::vector<float> coeffs;
    std::array<std::vector<float>, 2> hist;
    std::array<int, 2> pos { 0, 0 };
};

// ----------------------------------------------------------------------------
class LoudnessMeter
{
public:
    static constexpr int historySize = 1200;   // 2 minutos a 10 valores por segundo
    static constexpr int scopeSize = 2048;     // muestras L/R para el goniometro

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        hop = juce::jmax (1, juce::roundToInt (fs * 0.1));
        designKWeighting();
        const double k = std::tan (kPi * 150.0 / fs);   // paso bajo de 150 Hz para la fase de graves
        for (auto& f : lowpass)
        {
            const double q = 0.7071, norm = 1.0 / (1.0 + k / q + k * k);
            f.b0 = k * k * norm; f.b1 = 2 * f.b0; f.b2 = f.b0; f.a1 = 2 * (k * k - 1) * norm; f.a2 = (1 - k / q + k * k) * norm;
        }
        auto lp2 = [this] (Biquad& f, double fc)
        {
            const double K = std::tan (kPi * fc / fs), q = 0.7071, n = 1.0 / (1.0 + K / q + K * K);
            f.b0 = K * K * n; f.b1 = 2 * f.b0; f.b2 = f.b0; f.a1 = 2 * (K * K - 1) * n; f.a2 = (1 - K / q + K * K) * n;
        };
        auto hp2 = [this] (Biquad& f, double fc)
        {
            const double K = std::tan (kPi * fc / fs), q = 0.7071, n = 1.0 / (1.0 + K / q + K * K);
            f.b0 = n; f.b1 = -2 * n; f.b2 = n; f.a1 = 2 * (K * K - 1) * n; f.a2 = (1 - K / q + K * K) * n;
        };
        for (int c = 0; c < 2; ++c) { lp2 (bandLow[(size_t) c], 250.0); hp2 (bandHigh[(size_t) c], 4000.0); }
        truePeak.prepare (fs);
        reset();
    }

    void reset()
    {
        for (auto& f : pre) f.reset();
        for (auto& f : rlb) f.reset();
        for (auto& f : lowpass) f.reset();
        for (auto& f : bandLow) f.reset();
        for (auto& f : bandHigh) f.reset();
        for (auto& b : bandAcc) b = {};
        for (auto& b : bandRecent) b = {};
        for (auto& b : bandCorr) b = 1.0;
        for (auto& h : historyCorr) h = 1.0f;
        ++resetCount;
        truePeak.reset();
        sub.fill (0.0);
        subCount = 0; subIndex = 0; subFilled = 0; acc = 0;
        integratedHist.reset();
        lraHist.reset();
        corrAcc = {}; lowCorrAcc = {}; corrTotal = {}; lowCorrTotal = {}; corrRecent = {}; lowRecent = {}; averageCorrelation = 1.0;
        energyL = energyR = dcSum = 0; totalSamples = 0;
        momentary = shortTerm = integrated = maxMomentary = maxShortTerm = -100.0;
        truePeakMax = samplePeakMax = -100.0;
        lra = 0.0; correlation = 1.0; lowCorrelation = 1.0;
        balanceDb = 0.0; dcOffset = 0.0;
        histWrite = 0; histCount = 0;
        for (auto& h : historyM) h = -100.0f;
        for (auto& h : historyS) h = -100.0f;
        resetPending = false;
    }

    void requestReset() { resetPending = true; }

    // Hilo de audio
    void process (const float* l, const float* r, int n)
    {
        if (resetPending.load()) reset();
        const bool stereo = r != nullptr;
        for (int i = 0; i < n; ++i)
        {
            const double xl = l[i], xr = stereo ? r[i] : l[i];

            // Picos
            const float tpL = truePeak.process (0, (float) xl);
            const float tpR = stereo ? truePeak.process (1, (float) xr) : tpL;
            tpBlock = std::max (tpBlock, std::max (tpL, tpR));
            spBlock = std::max (spBlock, (float) std::max (std::abs (xl), std::abs (xr)));

            // Ponderacion K
            const double kl = rlb[0].process (pre[0].process (xl));
            const double kr = stereo ? rlb[1].process (pre[1].process (xr)) : 0.0;
            acc += kl * kl + kr * kr;

            // Fase y balance
            corrAcc.add (xl, xr);
            const double ll = lowpass[0].process (xl), lr = lowpass[1].process (xr);
            lowCorrAcc.add (ll, lr);
            {
                const double bl = bandLow[0].process (xl), br = bandLow[1].process (xr);
                const double hl = bandHigh[0].process (xl), hr = bandHigh[1].process (xr);
                bandAcc[0].add (bl, br);
                bandAcc[1].add (xl - bl - hl, xr - br - hr);
                bandAcc[2].add (hl, hr);
            }
            energyL += xl * xl; energyR += xr * xr; dcSum += 0.5 * (xl + xr);
            ++totalSamples;

            // Goniometro
            const int w = scopeWrite.load (std::memory_order_relaxed);
            scopeL[(size_t) w] = (float) xl; scopeR[(size_t) w] = (float) xr;
            scopeWrite.store ((w + 1) % scopeSize, std::memory_order_relaxed);

            if (++subCount >= hop) finishSubBlock (stereo);
        }
    }

    // --- Lecturas (cualquier hilo) ---
    std::atomic<double> momentary { -100.0 }, shortTerm { -100.0 }, integrated { -100.0 }, lra { 0.0 },
                        maxMomentary { -100.0 }, maxShortTerm { -100.0 }, truePeakMax { -100.0 }, samplePeakMax { -100.0 },
                        correlation { 1.0 }, lowCorrelation { 1.0 }, balanceDb { 0.0 }, dcOffset { 0.0 }, measuredSeconds { 0.0 };
    std::array<std::atomic<float>, historySize> historyM {}, historyS {}, historyCorr {};
    std::array<std::atomic<double>, 3> bandCorr {};      // graves (<250 Hz), medios, agudos (>4 kHz)
    std::atomic<int> resetCount { 0 };                   // la interfaz lo usa para borrar pico y media
    std::atomic<int> histWrite { 0 }, histCount { 0 };
    std::array<float, scopeSize> scopeL {}, scopeR {};
    std::atomic<int> scopeWrite { 0 };

private:
    struct Corr
    {
        double lr = 0, ll = 0, rr = 0;
        void add (double a, double b) { lr += a * b; ll += a * a; rr += b * b; }
        void decay (double k) { lr *= k; ll *= k; rr *= k; }
        void accumulate (const Corr& o) { lr += o.lr; ll += o.ll; rr += o.rr; }
        double value() const { const double d = std::sqrt (ll * rr); return d > 1e-12 ? lr / d : 1.0; }
    };

    void designKWeighting()
    {
        // Estanteria de agudos (BS.1770, recalculada para fs)
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& f : pre)
            {
                f.b0 = (Vh + Vb * K / Q + K * K) / a0; f.b1 = 2.0 * (K * K - Vh) / a0; f.b2 = (Vh - Vb * K / Q + K * K) / a0;
                f.a1 = 2.0 * (K * K - 1.0) / a0; f.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
        // Paso alto RLB
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (kPi * f0 / fs), a0 = 1.0 + K / Q + K * K;
            for (auto& f : rlb)
            {
                f.b0 = 1.0; f.b1 = -2.0; f.b2 = 1.0;
                f.a1 = 2.0 * (K * K - 1.0) / a0; f.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
    }

    void finishSubBlock (bool)
    {
        sub[(size_t) subIndex] = acc / subCount;
        subIndex = (subIndex + 1) % 30;
        subFilled = std::min (subFilled + 1, 30);
        acc = 0; subCount = 0;

        auto meanOf = [&] (int count)
        {
            double e = 0;
            for (int k = 0; k < count; ++k) e += sub[(size_t) ((subIndex - 1 - k + 60) % 30)];
            return e / count;
        };

        if (subFilled >= 4)
        {
            const double m = LoudnessHistogram::loudness (meanOf (4));
            momentary = m;
            if (m > maxMomentary.load()) maxMomentary = m;
            integratedHist.add (m);                          // bloques de 400 ms cada 100 ms (75 % de solape)
            integrated = integratedHist.gatedLoudness (-10.0);
        }
        if (subFilled >= 30)
        {
            const double s = LoudnessHistogram::loudness (meanOf (30));
            shortTerm = s;
            if (s > maxShortTerm.load()) maxShortTerm = s;
            lraHist.add (s);
            lra = lraHist.range (-20.0);
        }

        // Picos (dB)
        auto db = [] (float x) { return x > 1e-9f ? 20.0 * std::log10 ((double) x) : -100.0; };
        if (db (tpBlock) > truePeakMax.load()) truePeakMax = db (tpBlock);
        if (db (spBlock) > samplePeakMax.load()) samplePeakMax = db (spBlock);
        tpBlock = spBlock = 0.0f;

        // Correlacion: lectura con memoria de ~300 ms y media de todo el tema
        corrTotal.accumulate (corrAcc);
        lowCorrTotal.accumulate (lowCorrAcc);
        corrRecent.decay (0.7); corrRecent.accumulate (corrAcc);
        lowRecent.decay (0.7); lowRecent.accumulate (lowCorrAcc);
        corrAcc = {}; lowCorrAcc = {};
        for (int b = 0; b < 3; ++b)
        {
            bandRecent[(size_t) b].decay (0.85); bandRecent[(size_t) b].accumulate (bandAcc[(size_t) b]);
            bandAcc[(size_t) b] = {};
            bandCorr[(size_t) b] = bandRecent[(size_t) b].value();
        }
        correlation = corrRecent.value();
        lowCorrelation = lowCorrTotal.value();
        averageCorrelation = corrTotal.value();

        if (energyL > 0 && energyR > 0) balanceDb = 10.0 * std::log10 (energyL / energyR);
        dcOffset = dcSum / (double) juce::jmax ((long long) 1, totalSamples);
        measuredSeconds = (double) totalSamples / fs;

        // Historial para la grafica
        const int w = histWrite.load();
        historyM[(size_t) w] = (float) momentary.load();
        historyS[(size_t) w] = (float) shortTerm.load();
        historyCorr[(size_t) w] = (float) correlation.load();
        histWrite = (w + 1) % historySize;
        histCount = std::min (histCount.load() + 1, historySize);
    }

public:
    std::atomic<double> averageCorrelation { 1.0 };

private:
    double fs = 48000.0;
    int hop = 4800;
    std::array<Biquad, 2> pre, rlb, lowpass, bandLow, bandHigh;
    TruePeak truePeak;
    std::array<double, 30> sub {};
    int subCount = 0, subIndex = 0, subFilled = 0;
    double acc = 0;
    float tpBlock = 0, spBlock = 0;
    LoudnessHistogram integratedHist, lraHist;
    Corr corrAcc, lowCorrAcc, corrTotal, lowCorrTotal, corrRecent, lowRecent;
    std::array<Corr, 3> bandAcc {}, bandRecent {};
    double energyL = 0, energyR = 0, dcSum = 0;
    long long totalSamples = 0;
    std::atomic<bool> resetPending { false };
};
} // namespace hs::meter
