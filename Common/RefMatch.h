#pragma once

// ============================================================================
//  RefMatch.h - "EQ por referencia" de Vuelo EQ.
//  1) Se carga un tema de referencia (wav, aiff, flac, mp3...) y se calcula su
//     espectro medio a largo plazo, suavizado por tercios de octava.
//  2) Mientras suena la pista, se acumula su espectro medio igual.
//  3) La diferencia (sin contar el volumen) se convierte en una propuesta de
//     pocas bandas anchas: estanterias en los extremos y campanas suaves donde
//     mas se nota. Se aplica a un 70 % para que sea un punto de partida.
// ============================================================================

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "FilterDesign.h"

namespace heq::refmatch
{
constexpr int kPoints = 96;
constexpr double kFmin = 25.0, kFmax = 18000.0;
inline double pointFreq (int i) { return kFmin * std::pow (kFmax / kFmin, i / (double) (kPoints - 1)); }

// Acumulador de espectro medio (potencia por bin) de una FFT de 8192
class Ltas
{
public:
    static constexpr int order = 13, size = 1 << order;
    void reset() { std::fill (power.begin(), power.end(), 0.0); frames = 0; }
    int numFrames() const { return frames; }
    double seconds (double fs) const { return frames * (size / 2) / fs; }

    // Un trozo de "size" muestras (mono)
    void addFrame (const float* x)
    {
        std::copy (x, x + size, buf.begin());
        std::fill (buf.begin() + size, buf.end(), 0.0f);
        win.multiplyWithWindowingTable (buf.data(), (size_t) size);
        fft.performFrequencyOnlyForwardTransform (buf.data());
        double e = 0; for (int k = 0; k <= size / 2; ++k) e += (double) buf[(size_t) k] * buf[(size_t) k];
        if (e < 1e-10) return;   // silencio: no cuenta
        for (int k = 0; k <= size / 2; ++k) power[(size_t) k] += (double) buf[(size_t) k] * buf[(size_t) k];
        ++frames;
    }

    // Curva en dB en la rejilla logaritmica, suavizada por tercios de octava
    std::array<double, kPoints> curve (double fs) const
    {
        std::array<double, kPoints> c {};
        for (int i = 0; i < kPoints; ++i)
        {
            const double f = pointFreq (i), lo = f / std::pow (2.0, 1.0 / 6.0), hi = f * std::pow (2.0, 1.0 / 6.0);
            const int k0 = juce::jmax (1, (int) std::floor (lo / fs * size)), k1 = juce::jmin (size / 2, juce::jmax (k0, (int) std::ceil (hi / fs * size)));
            double s = 0; for (int k = k0; k <= k1; ++k) s += power[(size_t) k];
            c[(size_t) i] = 10.0 * std::log10 (s / (k1 - k0 + 1) / juce::jmax (1, frames) + 1e-20);
        }
        return c;
    }

private:
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> win { (size_t) size, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> buf = std::vector<float> ((size_t) size * 2, 0.0f);
    std::vector<double> power = std::vector<double> ((size_t) size / 2 + 1, 0.0);
    int frames = 0;
};

// Espectro medio de un archivo (hasta 12 minutos, mezcla a mono)
inline bool analyseFile (const juce::File& f, std::array<double, kPoints>& out, juce::String& error)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { error = juce::String::fromUTF8 ("No se puede leer el archivo"); return false; }
    Ltas l;
    const int hop = Ltas::size / 2;
    const juce::int64 total = juce::jmin (r->lengthInSamples, (juce::int64) (r->sampleRate * 720));
    juce::AudioBuffer<float> b ((int) juce::jmax (1u, r->numChannels), Ltas::size);
    std::vector<float> mono ((size_t) Ltas::size);
    for (juce::int64 pos = 0; pos + Ltas::size <= total; pos += hop)
    {
        r->read (&b, 0, Ltas::size, pos, true, true);
        for (int i = 0; i < Ltas::size; ++i)
        {
            float s = 0; for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i);
            mono[(size_t) i] = s / (float) b.getNumChannels();
        }
        l.addFrame (mono.data());
    }
    if (l.numFrames() < 4) { error = juce::String::fromUTF8 ("El archivo es demasiado corto"); return false; }
    out = l.curve (r->sampleRate);
    return true;
}

// Diferencia referencia - pista, sin el nivel (media ponderada 100 Hz - 8 kHz = 0) y suavizada
inline std::array<double, kPoints> difference (const std::array<double, kPoints>& ref, const std::array<double, kPoints>& track)
{
    std::array<double, kPoints> d {};
    double mean = 0; int cnt = 0;
    for (int i = 0; i < kPoints; ++i) { d[(size_t) i] = ref[(size_t) i] - track[(size_t) i]; const double f = pointFreq (i); if (f > 100 && f < 8000) { mean += d[(size_t) i]; ++cnt; } }
    mean /= juce::jmax (1, cnt);
    std::array<double, kPoints> s {};
    for (int i = 0; i < kPoints; ++i)
    {
        double a = 0; int n = 0;
        for (int k = i - 3; k <= i + 3; ++k) if (k >= 0 && k < kPoints) { a += d[(size_t) k] - mean; ++n; }
        s[(size_t) i] = juce::jlimit (-12.0, 12.0, a / n);
    }
    return s;
}

// Propuesta de bandas (como mucho "maxBands"), al "amount" de la diferencia
inline std::vector<BandSettings> propose (const std::array<double, kPoints>& diff, double fs, int maxBands = 6, double amount = 0.7)
{
    std::array<double, kPoints> res {};
    for (int i = 0; i < kPoints; ++i) res[(size_t) i] = diff[(size_t) i] * amount;
    std::vector<BandSettings> out;
    auto subtract = [&] (const BandSettings& b)
    {
        const auto d = designBand (b, fs);
        for (int i = 0; i < kPoints; ++i) res[(size_t) i] -= 20.0 * std::log10 (bandMagnitude (d, 2.0 * 3.14159265358979 * pointFreq (i) / fs));
    };
    auto avg = [&] (double f0, double f1) { double a = 0; int n = 0; for (int i = 0; i < kPoints; ++i) { const double f = pointFreq (i); if (f >= f0 && f <= f1) { a += res[(size_t) i]; ++n; } } return n ? a / n : 0.0; };
    // estanterias en los extremos, si hace falta
    if (const double lo = avg (25, 90); std::abs (lo) > 1.0)
    { BandSettings b; b.type = BandType::LowShelf; b.freqHz = 110; b.gainDb = juce::jlimit (-9.0, 9.0, lo); b.q = 0.7; out.push_back (b); subtract (b); }
    if (const double hi = avg (9000, 18000); std::abs (hi) > 1.0)
    { BandSettings b; b.type = BandType::HighShelf; b.freqHz = 7500; b.gainDb = juce::jlimit (-9.0, 9.0, hi); b.q = 0.7; out.push_back (b); subtract (b); }
    // campanas anchas donde mas se nota
    while ((int) out.size() < maxBands)
    {
        int best = -1; double bv = 0;
        for (int i = 0; i < kPoints; ++i) { const double f = pointFreq (i); if (f < 60 || f > 12000) continue; if (std::abs (res[(size_t) i]) > bv) { bv = std::abs (res[(size_t) i]); best = i; } }
        if (best < 0 || bv < 1.0) break;
        // ancho: hasta donde la diferencia cae a la mitad
        int l = best, r = best;
        while (l > 0 && std::abs (res[(size_t) l - 1]) > bv * 0.5 && res[(size_t) l - 1] * res[(size_t) best] > 0) --l;
        while (r < kPoints - 1 && std::abs (res[(size_t) r + 1]) > bv * 0.5 && res[(size_t) r + 1] * res[(size_t) best] > 0) ++r;
        const double octaves = juce::jmax (0.3, std::log2 (pointFreq (r) / pointFreq (l)));
        BandSettings b; b.type = BandType::Bell; b.freqHz = pointFreq (best);
        b.gainDb = juce::jlimit (-9.0, 9.0, res[(size_t) best]);
        b.q = juce::jlimit (0.4, 2.5, 1.4 / octaves);
        out.push_back (b); subtract (b);
    }
    return out;
}
} // namespace heq::refmatch
