#pragma once

// ============================================================================
//  BassDsp.h  -  Motores de audio de The Bass y The Sub (Hankins Studio)
//
//  HarmonicsEngine (The Bass)
//    Aisla el grave con un filtro Linkwitz-Riley de 24 dB/oct, normaliza la
//    señal por su envolvente y aplica polinomios de Chebyshev: para una
//    sinusoide cos(t), T_k(cos t) = cos(k t), es decir, el armonico k exacto.
//    Asi los armonicos tienen la misma proporcion a cualquier nivel (no
//    distorsiona mas al subir el volumen). El oido "reconstruye" la
//    fundamental a partir de ellos (fenomeno de la fundamental ausente).
//
//  SubEngine (The Sub)
//    Filtra el rango elegido, sigue el tono por cruces por cero (con
//    histeresis) y sintetiza senos limpios una y dos octavas por debajo,
//    enganchados en fase a la senal original y con su misma envolvente.
// ============================================================================

#include "FilterDesign.h"
#include <cmath>
#include <algorithm>
#include <atomic>

namespace hb
{
using heq::Biquad;
using heq::kPi;

// Linkwitz-Riley 4.º orden = dos Butterworth de 2.º orden en cascada
struct LR4
{
    Biquad a, b;
    void setLowPass (double f, double fs)  { const double w = 2 * kPi * f / fs; a.c = b.c = heq::designLowPass (w, 0.70710678); }
    void setHighPass (double f, double fs) { const double w = 2 * kPi * f / fs; a.c = b.c = heq::designHighPass (w, 0.70710678); }
    double process (double x) noexcept { return b.process (a.process (x)); }
    void reset() { a.reset(); b.reset(); }
};

inline double onePoleCoeff (double ms, double fs) { return std::exp (-1.0 / (std::max (ms, 0.01) * 0.001 * fs)); }

// ----------------------------------------------------------------------------
class HarmonicsEngine
{
public:
    struct Params
    {
        double freq = 80.0;        // Hz: por debajo se generan armonicos
        double intensity = 0.5;    // 0..1
        double color = 0.3;        // 0 = armonicos pares, 1 = impares
        bool original = true;      // mantener el grave original
        bool soloHarmonics = false;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        reset();
        smoothedFreq = -1.0;
    }

    void reset()
    {
        for (auto& f : lowFilter) f.reset();
        for (auto& f : highFilter) f.reset();
        harmHp.reset(); harmLp.reset();
        env = 0.0;
    }

    void process (float* l, float* r, int n, const Params& p)
    {
        // Suavizado de la frecuencia por bloque
        smoothedFreq = smoothedFreq < 0 ? p.freq : smoothedFreq + (p.freq - smoothedFreq) * 0.3;
        if (std::abs (smoothedFreq - designedFreq) > 0.01)
        {
            designedFreq = smoothedFreq;
            for (auto& f : lowFilter)  f.setLowPass (designedFreq, fs);
            for (auto& f : highFilter) f.setHighPass (designedFreq, fs);
            harmHp.setHighPass (designedFreq, fs);
            harmLp.c = heq::designLowPass (2 * kPi * std::min (designedFreq * 6.0, 0.45 * fs) / fs, 0.7071);
        }

        const double att = onePoleCoeff (1.0, fs);
        const double rel = onePoleCoeff (std::max (12.0, 3000.0 / designedFreq), fs);
        const double we = 1.0 - p.color, wo = p.color;
        const double targetGain = 2.0 * p.intensity;
        const bool stereo = (r != nullptr);

        for (int i = 0; i < n; ++i)
        {
            const double xl = l[i], xr = stereo ? (double) r[i] : xl;
            const double lowL = lowFilter[0].process (xl);
            const double lowR = stereo ? lowFilter[1].process (xr) : lowL;
            const double hiL = highFilter[0].process (xl);
            const double hiR = stereo ? highFilter[1].process (xr) : hiL;
            const double low = 0.5 * (lowL + lowR);

            const double a = std::abs (low);
            env = a > env ? att * env + (1 - att) * a : rel * env + (1 - rel) * a;
            const double u = std::clamp (low / (env + 1.0e-9), -1.0, 1.0);

            const double u2 = u * u, u3 = u2 * u;
            const double t2 = 2 * u2 - 1;
            const double t3 = 4 * u3 - 3 * u;
            const double t4 = 8 * u2 * u2 - 8 * u2 + 1;
            const double t5 = 16 * u3 * u2 - 20 * u3 + 5 * u;

            double h = env * (we * (0.9 * t2 + 0.35 * t4) + wo * (0.8 * t3 + 0.3 * t5));
            h = harmLp.process (harmHp.process (h));

            gain += (targetGain - gain) * 0.002;
            h *= gain;
            lastHarm = h;

            double outL, outR;
            if (p.soloHarmonics)  { outL = outR = h; }
            else if (p.original)  { outL = xl + h; outR = xr + h; }
            else                  { outL = hiL + h; outR = hiR + h; }

            l[i] = (float) outL;
            if (stereo) r[i] = (float) outR;
        }
    }

private:
    double fs = 48000.0, smoothedFreq = -1.0, designedFreq = -1.0;
    LR4 lowFilter[2], highFilter[2], harmHp;
    Biquad harmLp;
    double env = 0.0, gain = 0.0, lastHarm = 0.0;
};

// ----------------------------------------------------------------------------
class SubEngine
{
public:
    struct Params
    {
        double rangeLo = 40.0, rangeHi = 120.0;   // Hz
        double sub1 = 0.6, sub2 = 0.0;            // 0..1
        double drive = 0.0;                       // 0..1
        double dynamics = 0.3;                    // 0 = corto/transitorio, 1 = largo/comprimido
        double mix = 0.5;                         // 0 = seco, 0.5 = seco + sub, 1 = solo sub
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        reset();
        designedLo = designedHi = -1.0;
    }

    void reset()
    {
        bandHp.reset(); bandLp.reset(); outHp.reset(); outLp.reset();
        detEnv = ampEnv = 0.0; schmittHigh = false;
        samplesSinceCross = 0; period = 0.0; crossCount = 0;
        phase1 = phase2 = 0.0; gate = 0.0; sinceValid = 1LL << 40;
        detectedHz.store (0.0f);
    }

    void process (float* l, float* r, int n, const Params& pIn)
    {
        Params p = pIn;
        if (p.rangeHi < p.rangeLo) std::swap (p.rangeLo, p.rangeHi);
        p.rangeHi = std::max (p.rangeHi, p.rangeLo * 1.2);

        if (std::abs (p.rangeLo - designedLo) > 0.01 || std::abs (p.rangeHi - designedHi) > 0.01)
        {
            designedLo = p.rangeLo; designedHi = p.rangeHi;
            bandHp.setHighPass (designedLo, fs);
            bandLp.setLowPass (designedHi, fs);
            outHp.c = heq::designHighPass (2 * kPi * 16.0 / fs, 0.7071);
            outLp.c = heq::designLowPass (2 * kPi * std::clamp (designedHi * 3.0, 150.0, 1200.0) / fs, 0.7071);
        }

        const double minPeriod = fs / (designedHi * 1.6);
        const double maxPeriod = fs / (designedLo / 1.6);
        const double detAtt = onePoleCoeff (1.0, fs), detRel = onePoleCoeff (25.0, fs);
        const double ampAtt = onePoleCoeff (4.0, fs);
        const double ampRel = onePoleCoeff (30.0 * std::pow (10.0, p.dynamics * 1.2), fs);
        const double shape = 1.0 - 0.5 * p.dynamics;   // compresion de la envolvente
        const double gateCoeff = onePoleCoeff (10.0, fs);
        const double g = 1.0 + 9.0 * p.drive;
        const double driveNorm = 0.5 / std::tanh (g * 0.5);
        const double dryGain = std::min (1.0, 2.0 * (1.0 - p.mix));
        const double wetGain = std::min (1.0, 2.0 * p.mix);
        const bool stereo = (r != nullptr);

        for (int i = 0; i < n; ++i)
        {
            const double xl = l[i], xr = stereo ? (double) r[i] : xl;
            const double band = bandLp.process (bandHp.process (0.5 * (xl + xr)));
            const double a = std::abs (band);

            // --- Seguimiento de tono --------------------------------------
            detEnv = a > detEnv ? detAtt * detEnv + (1 - detAtt) * a : detRel * detEnv + (1 - detRel) * a;
            const double thr = 0.15 * detEnv + 1.0e-4;   // suelo de -80 dBFS: ignora residuos y ruido
            ++samplesSinceCross;
            ++sinceValid;

            if (! schmittHigh && band > thr)
            {
                schmittHigh = true;
                const double T = (double) samplesSinceCross;
                if (T >= minPeriod && T <= maxPeriod)
                {
                    // Cambios grandes de nota se aceptan al momento
                    period = (period <= 0.0 || std::abs (T - period) > 0.25 * period) ? T : 0.7 * period + 0.3 * T;
                    sinceValid = 0;
                    ++crossCount;

                    // Re-enganche suave de fase: el sub -1 da media vuelta por
                    // cada ciclo de entrada; el sub -2, un cuarto de vuelta.
                    const double t1 = std::fmod ((double) (crossCount % 2) * kPi, 2 * kPi);
                    const double t2 = (double) (crossCount % 4) * kPi * 0.5;
                    phase1 += 0.35 * wrap (t1 - phase1);
                    phase2 += 0.35 * wrap (t2 - phase2);
                }
                samplesSinceCross = 0;
            }
            else if (schmittHigh && band < -thr)
            {
                schmittHigh = false;
            }

            // --- Osciladores -------------------------------------------------
            const bool valid = period > 0.0 && sinceValid < (long long) (2.0 * maxPeriod);
            gate = gateCoeff * gate + (1 - gateCoeff) * (valid ? 1.0 : 0.0);

            if (period > 0.0)
            {
                phase1 = std::fmod (phase1 + kPi / period, 2 * kPi);
                phase2 = std::fmod (phase2 + 0.5 * kPi / period, 2 * kPi);
            }

            ampEnv = a > ampEnv ? ampAtt * ampEnv + (1 - ampAtt) * a : ampRel * ampEnv + (1 - ampRel) * a;
            const double amp = 0.25 * std::pow (ampEnv / 0.25 + 1.0e-12, shape);

            double sub = amp * gate * (1.4 * p.sub1 * std::sin (phase1) + 1.4 * p.sub2 * std::sin (phase2));

            if (p.drive > 0.001)
                sub = std::tanh (g * sub) * driveNorm;

            sub = outLp.process (outHp.process (sub));

            l[i] = (float) (dryGain * xl + wetGain * sub);
            if (stereo) r[i] = (float) (dryGain * xr + wetGain * sub);
        }

        detectedHz.store (gate > 0.5 && period > 0.0 ? (float) (fs / period) : 0.0f);
    }

    std::atomic<float> detectedHz { 0.0f };

private:
    static double wrap (double x)
    {
        while (x > kPi)  x -= 2 * kPi;
        while (x < -kPi) x += 2 * kPi;
        return x;
    }

    double fs = 48000.0, designedLo = -1.0, designedHi = -1.0;
    LR4 bandHp, bandLp;
    Biquad outHp, outLp;
    double detEnv = 0.0, ampEnv = 0.0, period = 0.0, phase1 = 0.0, phase2 = 0.0, gate = 0.0;
    bool schmittHigh = false;
    long samplesSinceCross = 0, crossCount = 0;
    long long sinceValid = 1LL << 40;
};

} // namespace hb
