// Bateria sintetica para probar la puerta (Pista Libre GT):
// un microfono cercano (bombo o caja) con el sangrado del resto del kit.
// Patron de 2 s a 120 BPM: bombo en 1 y 3 (y la "y" del 4), caja en 2 y 4,
// notas fantasma de caja suaves, charles en corcheas, y un poco de ruido de sala.
#pragma once
#include <cmath>
#include <cstdint>

namespace drumsig
{
struct Hit { double t; int kind; double gain; };   // kind: 0 bombo, 1 caja, 2 charles
static const Hit kPattern[] = {
    { 0.000, 0, 1.0 }, { 0.500, 1, 1.0 }, { 1.000, 0, 1.0 }, { 1.375, 0, 0.8 }, { 1.500, 1, 1.0 },
    { 0.875, 1, 0.16 }, { 1.875, 1, 0.14 },                                     // fantasmas (unos -16 dB)
    { 0.000, 2, 1.0 }, { 0.250, 2, 0.7 }, { 0.500, 2, 1.0 }, { 0.750, 2, 0.7 }, { 1.000, 2, 1.0 }, { 1.250, 2, 0.7 }, { 1.500, 2, 1.0 }, { 1.750, 2, 0.7 },
};
static constexpr double kLoop = 2.0;

// ruido blanco determinista (para que todas las pruebas oigan lo mismo)
inline double noise (uint32_t k) { k ^= k << 13; k ^= k >> 17; k ^= k << 5; k *= 0x9E3779B1u; return ((k >> 8) & 0xFFFF) / 32768.0 - 1.0; }

inline double kick (double t, uint32_t n)
{
    if (t < 0 || t > 0.6) return 0;
    const double f = 50.0 + 110.0 * std::exp (-t / 0.012);   // barrido del parche
    const double ph = 2 * 3.141592653589793 * (50.0 * t + 110.0 * 0.012 * (1 - std::exp (-t / 0.012)));
    (void) f;
    return 0.9 * std::sin (ph) * std::exp (-t / 0.11) + 0.25 * noise (n) * std::exp (-t / 0.002);   // + el golpe del mazo
}
inline double snare (double t, uint32_t n)
{
    if (t < 0 || t > 0.5) return 0;
    return 0.45 * std::sin (2 * 3.141592653589793 * 190.0 * t) * std::exp (-t / 0.05) + 0.5 * noise (n * 3 + 7) * std::exp (-t / 0.09);
}
inline double hat (double t, uint32_t n)
{
    if (t < 0 || t > 0.12) return 0;
    const double y = 0.5 * (noise (n * 5 + 11) - noise ((n - 1) * 5 + 11));   // ruido brillante
    return 0.6 * y * std::exp (-t / 0.025);
}

// mic: 0 = bombo (caja a -18 dB, charles a -26 dB), 1 = caja (bombo a -14 dB, charles a -12 dB)
inline double sample (long n, double fs, int mic)
{
    const double tl = std::fmod (n / fs, kLoop);
    const double lev[2][3] = { { 1.0, 0.126, 0.05 }, { 0.2, 1.0, 0.25 } };
    double s = 0;
    for (const auto& h : kPattern)
    {
        double t = tl - h.t; if (t < 0) t += kLoop;
        const uint32_t k = (uint32_t) (t * fs) + 977u * (uint32_t) h.kind;
        if (h.kind == 0) s += lev[mic][0] * h.gain * kick (t, k);
        else if (h.kind == 1) s += lev[mic][1] * h.gain * snare (t, k);
        else s += lev[mic][2] * h.gain * hat (t, k);
    }
    return 0.7 * s + 0.0015 * noise ((uint32_t) n * 13u + 5u);
}
} // namespace drumsig
