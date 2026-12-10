#pragma once

// ============================================================================
//  SpectrumPair.h
//  Espectro de entrada y de salida para los visores de curva (Vuelo EQ en
//  Pulso y Lancaster, Canal...), y el relleno de "lo que se suma y lo que se
//  resta": entre la curva de entrada y la de salida, calido donde la salida
//  tiene mas energia y frio donde tiene menos. Asi se ve el efecto real de los
//  mandos sobre la senal, no solo la curva teorica.
// ============================================================================

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <functional>
#include "Analyzer.h"

namespace hs
{
// Colores de suma y resta, iguales en toda la coleccion
inline juce::Colour addColour()    { return juce::Colour (0xffe8963a); }
inline juce::Colour removeColour() { return juce::Colour (0xff3f9bd8); }

// Rellena franjas verticales entre dos curvas de nivel (dB por x). Solo donde la
// senal esta por encima del suelo, para que el ruido de fondo no pinte nada.
inline void paintSpectrumDiff (juce::Graphics& g, juce::Rectangle<float> plot,
                               const std::function<double (float)>& preDbAtX,
                               const std::function<double (float)>& postDbAtX,
                               const std::function<float (double)>& yOfDb,
                               double floorDb = -96.0, float alpha = 0.42f)
{
    juce::Path add, rem;
    const float step = 2.0f;
    std::vector<double> xs, A, B;
    for (float x = plot.getX(); x < plot.getRight(); x += step) { xs.push_back (x); A.push_back (preDbAtX (x)); B.push_back (postDbAtX (x)); }
    // suavizado (~1/6 de octava en pantalla) para que se lea la tendencia y no el ruido del analizador
    auto smooth = [] (const std::vector<double>& v, int h)
    {
        std::vector<double> o (v.size());
        for (int i = 0; i < (int) v.size(); ++i)
        {
            double sum = 0; int n = 0;
            for (int k = std::max (0, i - h); k <= std::min ((int) v.size() - 1, i + h); ++k) { sum += v[(size_t) k]; ++n; }
            o[(size_t) i] = sum / n;
        }
        return o;
    };
    const auto As = smooth (A, 4), Bs = smooth (B, 4);
    for (size_t i = 0; i < xs.size(); ++i)
    {
        const double a = As[i], b = Bs[i];
        if (std::max (A[i], B[i]) < floorDb) continue;
        const double d = b - a;
        if (std::abs (d) < 0.75) continue;
        const float y0 = juce::jlimit (plot.getY(), plot.getBottom(), yOfDb (a));
        const float y1 = juce::jlimit (plot.getY(), plot.getBottom(), yOfDb (b));
        (d > 0 ? add : rem).addRectangle ((float) xs[i], std::min (y0, y1), step, std::abs (y1 - y0));
    }
    g.setColour (addColour().withAlpha (alpha));    g.fillPath (add);
    g.setColour (removeColour().withAlpha (alpha)); g.fillPath (rem);
}

// Pequena leyenda "+ SUMA  − RESTA"
inline void paintDiffLegend (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour ink)
{
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    auto r = area;
    auto chip = [&] (juce::Colour c, const juce::String& t)
    {
        g.setColour (c.withAlpha (0.8f));
        g.fillRect (r.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 8.0f));
        r.removeFromLeft (4.0f);
        g.setColour (ink);
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 10.0f;
        g.drawText (t, r.removeFromLeft (w), juce::Justification::centredLeft);
    };
    chip (addColour(), juce::String::fromUTF8 ("SUMA"));
    chip (removeColour(), juce::String::fromUTF8 ("RESTA"));
}

// Analizador de dos canales (entrada y salida) alimentado por AnalyzerFifo
class SpectrumPair
{
public:
    static constexpr int order = 12, size = 1 << order;
    static constexpr double tilt = 4.5;   // dB/oct, como en los EQ profesionales

    SpectrumPair()
    {
        for (auto* v : { &histPre, &histPost }) v->assign ((size_t) size, 0.0f);
        fftData.assign ((size_t) size * 2, 0.0f);
        scratch.assign ((size_t) AnalyzerFifo::size, 0.0f);
        for (auto* v : { &specPre, &specPost }) v->assign ((size_t) size / 2 + 1, -120.0f);
    }

    void update (AnalyzerFifo& pre, AnalyzerFifo& post)
    {
        pull (pre, histPre, posPre, specPre);
        pull (post, histPost, posPost, specPost);
    }

    // Nivel (dB, con inclinacion) del espectro en la banda que ocupa [f0, f1]
    double dbAt (bool post, double f0, double f1, double fs) const
    {
        const auto& spec = post ? specPost : specPre;
        const double binHz = fs / size;
        const double b0 = f0 / binHz, b1 = f1 / binHz;
        double db;
        if ((int) b1 > (int) b0 + 1)
        {
            db = -200.0;
            for (int k = (int) b0; k <= (int) b1 && k < (int) spec.size(); ++k)
                db = std::max (db, (double) spec[(size_t) k]);
        }
        else
        {
            const int k = juce::jlimit (0, (int) spec.size() - 2, (int) b0);
            const double t = juce::jlimit (0.0, 1.0, b0 - k);
            db = spec[(size_t) k] * (1.0 - t) + spec[(size_t) k + 1] * t;
        }
        return db + tilt * std::log2 (std::max (f0, 1.0) / 1000.0);
    }

    // Dibuja: salida como relieve relleno, entrada como linea, y la diferencia
    void paint (juce::Graphics& g, juce::Rectangle<float> plot, double fs,
                const std::function<double (float)>& freqOfX, juce::Colour fillCol, juce::Colour lineCol,
                double topDb = 0.0, double bottomDb = -96.0, bool diff = true) const
    {
        auto yOf = [=] (double db) { return plot.getY() + (float) ((topDb - db) / (topDb - bottomDb)) * plot.getHeight(); };
        auto at = [&] (bool post, float x) { return dbAt (post, freqOfX (x), freqOfX (x + 2.0f), fs); };
        auto path = [&] (bool post, bool closed)
        {
            juce::Path p;
            bool started = false;
            for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
            {
                const float y = juce::jlimit (plot.getY(), plot.getBottom(), yOf (at (post, x)));
                if (! started) { p.startNewSubPath (x, closed ? plot.getBottom() : y); if (closed) p.lineTo (x, y); started = true; }
                else p.lineTo (x, y);
            }
            if (closed) { p.lineTo (plot.getRight(), plot.getBottom()); p.closeSubPath(); }
            return p;
        };
        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());
        g.setColour (fillCol.withAlpha (0.22f));
        g.fillPath (path (true, true));
        g.setColour (lineCol.withAlpha (0.45f));
        g.strokePath (path (false, false), juce::PathStrokeType (0.9f));
        if (diff)
            paintSpectrumDiff (g, plot, [&] (float x) { return at (false, x); }, [&] (float x) { return at (true, x); }, yOf, bottomDb + 6.0);
        g.restoreState();
    }

    bool hasSignal() const
    {
        for (auto v : specPost) if (v > -100.0f) return true;
        return false;
    }

private:
    void pull (AnalyzerFifo& fifo, std::vector<float>& history, int& writePos, std::vector<float>& spectrumDb)
    {
        const int got = fifo.pull (scratch.data(), (int) scratch.size());
        for (int i = 0; i < got; ++i)
        {
            history[(size_t) writePos] = scratch[(size_t) i];
            writePos = (writePos + 1) % size;
        }
        if (got == 0)
        {
            for (auto& v : spectrumDb) v = juce::jmax (-120.0f, v - 1.5f);
            return;
        }
        std::fill (fftData.begin(), fftData.end(), 0.0f);
        for (int i = 0; i < size; ++i)
            fftData[(size_t) i] = history[(size_t) ((writePos + i) % size)];
        window.multiplyWithWindowingTable (fftData.data(), (size_t) size);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        const float norm = 4.0f / (float) size;
        for (size_t k = 0; k < spectrumDb.size(); ++k)
        {
            const float db = juce::Decibels::gainToDecibels (fftData[k] * norm, -120.0f);
            auto& s = spectrumDb[k];
            s = db > s ? 0.5f * s + 0.5f * db : juce::jmax (db, s - 1.2f);
        }
    }

    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> histPre, histPost, fftData, scratch, specPre, specPost;
    int posPre = 0, posPost = 0;
};
} // namespace hs
