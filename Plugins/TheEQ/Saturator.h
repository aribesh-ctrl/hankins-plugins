#pragma once

// ============================================================================
//  Saturator: modos de "caracter" analogico.
//  Funciona sobremuestreado x2 para que los armonicos no generen aliasing.
//
//  Curva: f(x) = (tanh(d(x+b)) - tanh(db)) / (d (1 - tanh^2(db)))
//  La pendiente en 0 es exactamente 1, asi que con senales bajas no cambia el
//  nivel; al subir la senal aparecen armonicos. El "bias" (b) desplaza la curva
//  y genera armonicos pares (calidez); sin bias son impares (mas cinta).
// ============================================================================

#include <juce_dsp/juce_dsp.h>
#include <cmath>

namespace heq
{
class Saturator
{
public:
    void prepare (double oversampledRate)
    {
        fs = oversampledRate;
        reset();
    }

    void reset()
    {
        for (auto& s : dcX) s = 0.0;
        for (auto& s : dcY) s = 0.0;
        for (auto& s : lp)  s = 0.0;
    }

    // mode: 1 = Sutil, 2 = Calido, 3 = Cinta
    void setMode (int mode)
    {
        switch (mode)
        {
            case 1:  drive = 0.8; bias = 0.12; tapeLp = false; break;
            case 2:  drive = 1.6; bias = 0.30; tapeLp = false; break;
            case 3:  drive = 1.4; bias = 0.02; tapeLp = true;  break;
            default: drive = 1.0; bias = 0.0;  tapeLp = false; break;
        }

        const double t = std::tanh (drive * bias);
        offset = t;
        norm = 1.0 / (drive * (1.0 - t * t));
        lpCoeff = std::exp (-2.0 * 3.14159265358979 * 17000.0 / fs);
        dcCoeff = std::exp (-2.0 * 3.14159265358979 * 8.0 / fs);
    }

    void process (juce::dsp::AudioBlock<float>& block)
    {
        const auto nCh = juce::jmin ((size_t) 2, block.getNumChannels());
        for (size_t c = 0; c < nCh; ++c)
        {
            auto* x = block.getChannelPointer (c);
            for (size_t i = 0; i < block.getNumSamples(); ++i)
            {
                double v = (std::tanh (drive * ((double) x[i] + bias)) - offset) * norm;

                // Bloqueo de continua (la curva asimetrica genera DC)
                const double y = v - dcX[c] + dcCoeff * dcY[c];
                dcX[c] = v;
                dcY[c] = y;
                v = y;

                // "Cinta": ligera perdida de agudos
                if (tapeLp)
                {
                    lp[c] = v + lpCoeff * (lp[c] - v);
                    v = 0.6 * v + 0.4 * lp[c];
                }

                x[i] = (float) v;
            }
        }
    }

private:
    double fs = 88200.0;
    double drive = 1.0, bias = 0.0, offset = 0.0, norm = 1.0;
    double lpCoeff = 0.0, dcCoeff = 0.999;
    bool tapeLp = false;
    double dcX[2] {}, dcY[2] {}, lp[2] {};
};

} // namespace heq
