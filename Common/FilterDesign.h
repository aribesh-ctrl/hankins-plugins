#pragma once

// ============================================================================
//  FilterDesign.h
//  Diseno de filtros del Hankins EQ.
//
//  Las bandas se construyen con biquads "matched" (metodo de Martin Vicanek,
//  "Matched Second Order Digital Filters", 2016): los polos se colocan igual
//  que en el filtro analogico y los ceros se calculan para que la magnitud
//  coincida con la analogica en 0 Hz, en Nyquist y en la frecuencia central.
//  Asi evitamos el "cramping" (curvas que se estrechan cerca de Nyquist) de los
//  EQ digitales clasicos con transformada bilineal.
// ============================================================================

#include <array>
#include <cmath>
#include <complex>
#include <algorithm>

namespace heq
{
constexpr double kPi    = 3.14159265358979323846;
constexpr int kNumBands = 8;
constexpr int kMaxSections = 16;  // cortes: 96 dB/oct = 8 biquads; meseta: hasta 16

enum class BandType { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, TiltShelf, BandShelf };
enum class Placement { Stereo = 0, Mid, Side, Left, Right };

inline bool typeHasGain (BandType t)
{
    return t == BandType::Bell || t == BandType::LowShelf || t == BandType::HighShelf || t == BandType::TiltShelf || t == BandType::BandShelf;
}

inline bool typeSupportsDynamics (BandType t) { return typeHasGain (t); }

inline bool typeUsesSlope (BandType t) { return t == BandType::LowCut || t == BandType::HighCut || t == BandType::BandShelf; }

// Pendientes disponibles para los filtros de corte (dB/octava)
constexpr std::array<int, 6> kSlopesDb { 12, 24, 36, 48, 72, 96 };

// ----------------------------------------------------------------------------
struct BiquadCoeffs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

inline std::complex<double> responseAt (const BiquadCoeffs& c, double w)
{
    const auto z1 = std::polar (1.0, -w);
    const auto z2 = z1 * z1;
    return (c.b0 + c.b1 * z1 + c.b2 * z2) / (1.0 + c.a1 * z1 + c.a2 * z2);
}

// Biquad en forma directa transpuesta II con estado en doble precision.
struct Biquad
{
    BiquadCoeffs c;
    double s1 = 0.0, s2 = 0.0;

    inline double process (double x) noexcept
    {
        const double y = c.b0 * x + s1;
        s1 = c.b1 * x - c.a1 * y + s2;
        s2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void reset() noexcept { s1 = s2 = 0.0; }
};

// ----------------------------------------------------------------------------
//  Diseno "matched".
//  w0   : frecuencia de los polos (rad/muestra)
//  zeta : amortiguamiento de los polos (1 / 2Q)
//  wm   : frecuencia donde se ajusta la magnitud (rad/muestra)
//  mag2 : funcion |H_analog(j w)|^2 evaluada en rad/muestra
// ----------------------------------------------------------------------------
template <typename Mag2Fn>
inline BiquadCoeffs designMatched (double w0, double zeta, double wm, Mag2Fn&& mag2)
{
    w0 = std::clamp (w0, 1.0e-5, 0.97 * kPi);
    zeta = std::max (zeta, 1.0e-4);

    BiquadCoeffs c;
    const double e = std::exp (-zeta * w0);

    if (zeta <= 1.0)
        c.a1 = -2.0 * e * std::cos (w0 * std::sqrt (1.0 - zeta * zeta));
    else
        c.a1 = -2.0 * e * std::cosh (w0 * std::sqrt (zeta * zeta - 1.0));

    c.a2 = e * e;

    const double A0 = (1.0 + c.a1 + c.a2) * (1.0 + c.a1 + c.a2);
    const double A1 = (1.0 - c.a1 + c.a2) * (1.0 - c.a1 + c.a2);
    const double A2 = -4.0 * c.a2;

    const double s  = std::sin (0.5 * wm);
    const double p1 = s * s;
    const double p0 = 1.0 - p1;
    const double p2 = 4.0 * p0 * p1;

    const double B0 = A0 * mag2 (0.0);
    const double B1 = A1 * mag2 (kPi);
    const double B2 = ((A0 * p0 + A1 * p1 + A2 * p2) * mag2 (wm) - B0 * p0 - B1 * p1) / std::max (p2, 1.0e-12);

    const double sB0 = std::sqrt (std::max (B0, 0.0));
    const double sB1 = std::sqrt (std::max (B1, 0.0));
    const double W   = 0.5 * (sB0 + sB1);

    c.b0 = 0.5 * (W + std::sqrt (std::max (W * W + B2, 0.0)));
    c.b1 = 0.5 * (sB0 - sB1);
    c.b2 = (std::abs (c.b0) > 1.0e-300) ? -B2 / (4.0 * c.b0) : 0.0;
    return c;
}

// --- Prototipos analogicos (|H|^2), normalizados con x = w / w0 -------------

inline BiquadCoeffs designBell (double w0, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    auto mag2 = [=] (double w)
    {
        const double x = w / w0, d = 1.0 - x * x;
        return (d * d + (x * A / q) * (x * A / q)) / (d * d + (x / (A * q)) * (x / (A * q)));
    };
    return designMatched (w0, 1.0 / (2.0 * A * q), w0, mag2);
}

// Estantes y filtros de corte: transformada bilineal con pre-warping
// (formulas RBJ). Aqui el cramping apenas se nota (el corte agudo solo se
// vuelve algo mas empinado cerca de Nyquist) y la bilineal es la opcion mas
// estable cuando los polos caen cerca de Nyquist.
inline BiquadCoeffs normalise (double b0, double b1, double b2, double a0, double a1, double a2)
{
    BiquadCoeffs c;
    c.b0 = b0 / a0; c.b1 = b1 / a0; c.b2 = b2 / a0; c.a1 = a1 / a0; c.a2 = a2 / a0;
    return c;
}

inline BiquadCoeffs designLowShelf (double w0, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q), sA = 2.0 * std::sqrt (A) * alpha;
    return normalise (A * ((A + 1) - (A - 1) * cw + sA),
                      2 * A * ((A - 1) - (A + 1) * cw),
                      A * ((A + 1) - (A - 1) * cw - sA),
                      (A + 1) + (A - 1) * cw + sA,
                      -2 * ((A - 1) + (A + 1) * cw),
                      (A + 1) + (A - 1) * cw - sA);
}

inline BiquadCoeffs designHighShelf (double w0, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q), sA = 2.0 * std::sqrt (A) * alpha;
    return normalise (A * ((A + 1) + (A - 1) * cw + sA),
                      -2 * A * ((A - 1) + (A + 1) * cw),
                      A * ((A + 1) + (A - 1) * cw - sA),
                      (A + 1) - (A - 1) * cw + sA,
                      2 * ((A - 1) - (A + 1) * cw),
                      (A + 1) - (A - 1) * cw - sA);
}

inline BiquadCoeffs designLowPass (double w0, double q)
{
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    return normalise ((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + alpha, -2 * cw, 1 - alpha);
}

inline BiquadCoeffs designHighPass (double w0, double q)
{
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    return normalise ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + alpha, -2 * cw, 1 - alpha);
}

inline BiquadCoeffs designBandPass (double w0, double q)
{
    auto mag2 = [=] (double w)
    {
        const double x = w / w0, d = 1.0 - x * x;
        return ((x / q) * (x / q)) / (d * d + (x / q) * (x / q));
    };
    return designMatched (w0, 1.0 / (2.0 * q), w0, mag2);
}

inline BiquadCoeffs designNotch (double w0, double q)
{
    auto mag2 = [=] (double w)
    {
        const double x = w / w0, d = 1.0 - x * x;
        return (d * d) / (d * d + (x / q) * (x / q));
    };
    return designMatched (w0, 1.0 / (2.0 * q), w0, mag2);
}

// ----------------------------------------------------------------------------
//  Una banda completa = cascada de hasta 8 biquads
// ----------------------------------------------------------------------------
struct BandSettings
{
    BandType type   = BandType::Bell;
    double freqHz   = 1000.0;
    double gainDb   = 0.0;
    double q        = 0.707;
    int slopeIndex  = 1;       // indice en kSlopesDb
    bool analogQ    = false;   // Q proporcional (estilo consola analogica)
};

struct BandDesign
{
    std::array<BiquadCoeffs, kMaxSections> sections {};
    int numSections = 0;
};

// Q proporcional: la campana se estrecha al subir la ganancia (como muchas
// consolas analogicas). A +-6 dB el Q es el que marca el usuario.
inline double effectiveQ (const BandSettings& s)
{
    if (! s.analogQ || s.type != BandType::Bell)
        return s.q;

    return s.q * std::pow (2.0, (std::abs (s.gainDb) - 6.0) / 12.0);
}

inline BandDesign designBand (const BandSettings& s, double sampleRate)
{
    BandDesign d;
    const double nyquistSafe = 0.485 * sampleRate;
    const double f  = std::clamp (s.freqHz, 5.0, nyquistSafe);
    const double w0 = 2.0 * kPi * f / sampleRate;
    const double q  = std::clamp (effectiveQ (s), 0.025, 40.0);

    switch (s.type)
    {
        case BandType::Bell:      d.sections[0] = designBell (w0, q, s.gainDb);      d.numSections = 1; break;
        case BandType::LowShelf:  d.sections[0] = designLowShelf (w0, q, s.gainDb);  d.numSections = 1; break;
        case BandType::HighShelf: d.sections[0] = designHighShelf (w0, q, s.gainDb); d.numSections = 1; break;
        case BandType::Notch:     d.sections[0] = designNotch (w0, q);              d.numSections = 1; break;
        case BandType::BandPass:  d.sections[0] = designBandPass (w0, q);           d.numSections = 1; break;

        case BandType::TiltShelf:
        {
            // Tilt: estante agudo de +g con la ganancia global bajada g/2
            auto c = designHighShelf (w0, q, s.gainDb);
            const double k = std::pow (10.0, -s.gainDb / 40.0);
            c.b0 *= k; c.b1 *= k; c.b2 *= k;
            d.sections[0] = c;
            d.numSections = 1;
            break;
        }

        case BandType::BandShelf:
        {
            // Meseta (como la "band shelf" de Kirchhoff-EQ y Pro-Q): ganancia plana entre dos
            // frecuencias y flancos con pendiente elegible. La Q marca el ancho (en octavas, como
            // una campana) y cada flanco es un estante de orden alto (estantes de Butterworth en
            // cascada, Holters y Zolzer 2006): 12 dB/oct = orden 2 ... 96 dB/oct = orden 16.
            const int slope = kSlopesDb[(size_t) std::clamp (s.slopeIndex, 0, (int) kSlopesDb.size() - 1)];
            const int order = std::max (2, slope / 6);
            const int half = order / 2;                       // secciones por flanco
            const double bwOct = 2.0 * std::asinh (1.0 / (2.0 * q)) / std::log (2.0);
            const double f1 = std::clamp (f / std::pow (2.0, 0.5 * bwOct), 5.0, nyquistSafe);
            const double f2 = std::clamp (f * std::pow (2.0, 0.5 * bwOct), 5.0, nyquistSafe);
            const double w1 = 2.0 * kPi * f1 / sampleRate, w2 = 2.0 * kPi * f2 / sampleRate;
            const double gPer = s.gainDb / half;
            int n = 0;
            for (int k = 0; k < half && n < kMaxSections - 1; ++k)
            {
                const double secQ = 1.0 / (2.0 * std::cos ((2.0 * (k + 1) - 1.0) * kPi / (2.0 * order)));
                d.sections[(size_t) n++] = designHighShelf (w1, secQ, gPer);    // sube (o baja) a partir de f1
                d.sections[(size_t) n++] = designHighShelf (w2, secQ, -gPer);   // y vuelve a 0 a partir de f2
            }
            d.numSections = n;
            break;
        }

        case BandType::LowCut:
        case BandType::HighCut:
        {
            // Butterworth de orden n = pendiente / 6. La Q del usuario escala
            // la seccion mas resonante (0.707 = Butterworth puro).
            const int slope = kSlopesDb[(size_t) std::clamp (s.slopeIndex, 0, (int) kSlopesDb.size() - 1)];
            const int order = slope / 6;
            const int nSec  = order / 2;
            const double qScale = q / 0.70710678118654752;

            for (int k = 0; k < nSec; ++k)
            {
                double secQ = 1.0 / (2.0 * std::cos ((2.0 * (k + 1) - 1.0) * kPi / (2.0 * order)));
                if (k == nSec - 1)
                    secQ *= qScale;

                d.sections[(size_t) k] = (s.type == BandType::LowCut) ? designHighPass (w0, secQ)
                                                                      : designLowPass (w0, secQ);
            }
            d.numSections = nSec;
            break;
        }
    }

    return d;
}

inline double bandMagnitude (const BandDesign& d, double w)
{
    double m = 1.0;
    for (int i = 0; i < d.numSections; ++i)
        m *= std::abs (responseAt (d.sections[(size_t) i], w));
    return m;
}

inline double gainToDb (double g) { return 20.0 * std::log10 (std::max (g, 1.0e-9)); }

} // namespace heq
