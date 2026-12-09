#pragma once

// ============================================================================
//  Motor de dinamica de la coleccion (Axial Compressor y los que vengan).
//
//  Cada modo calcula, muestra a muestra, la reduccion de ganancia (dB) a
//  partir de la senal de deteccion; el procesador la aplica, anade el color
//  del modo, la ganancia de salida y la mezcla en paralelo.
//
//   Cabina      compresor moderno con estilos (estilo Pro-C)
//   Nivelador   optico con release en dos etapas y memoria (LA-2 / Gray / Silver)
//   SesentaSiete FET con umbral fijo, tiempos del 1176 y revisiones
//   Mustang     variable-mu: ratio que crece con la reduccion, 6 constantes
//               de tiempo + "Constante 7 Hankins", control de transitorios
//   Formacion   bus VCA: tiempos fijos, release automatico
// ============================================================================

#include <cmath>
#include <algorithm>
#include <array>

namespace dyn
{
constexpr double kPi = 3.14159265358979323846;

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g)  { return g > 1e-10 ? 20.0 * std::log10 (g) : -200.0; }
inline double coefMs (double ms, double fs) { return ms <= 0.0 ? 0.0 : std::exp (-1.0 / (0.001 * ms * fs)); }

// Reduccion (dB, positiva) de un compresor de rodilla suave
inline double softKneeGR (double xDb, double thr, double ratio, double knee)
{
    const double over = xDb - thr;
    const double slope = 1.0 - 1.0 / std::max (1.0, ratio);
    if (knee > 0.0 && std::abs (over) <= 0.5 * knee)
        return slope * (over + 0.5 * knee) * (over + 0.5 * knee) / (2.0 * knee);
    return over > 0.0 ? slope * over : 0.0;
}

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double process (double x) noexcept { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void identity() { b0 = 1; b1 = b2 = a1 = a2 = 0; }
    void highPass (double fc, double fs, double q = 0.7071)
    {
        const double K = std::tan (kPi * fc / fs), n = 1.0 / (1.0 + K / q + K * K);
        b0 = n; b1 = -2 * n; b2 = n; a1 = 2 * (K * K - 1) * n; a2 = (1 - K / q + K * K) * n;
    }
    void lowPass (double fc, double fs, double q = 0.7071)
    {
        const double K = std::tan (kPi * fc / fs), n = 1.0 / (1.0 + K / q + K * K);
        b0 = K * K * n; b1 = 2 * b0; b2 = b0; a1 = 2 * (K * K - 1) * n; a2 = (1 - K / q + K * K) * n;
    }
    void highShelf (double fc, double fs, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * fc / fs, cw = std::cos (w), al = std::sin (w) / (2 * 0.7071), sA = 2 * std::sqrt (A) * al;
        const double a0 = (A + 1) - (A - 1) * cw + sA;
        b0 = A * ((A + 1) + (A - 1) * cw + sA) / a0; b1 = -2 * A * ((A - 1) + (A + 1) * cw) / a0; b2 = A * ((A + 1) + (A - 1) * cw - sA) / a0;
        a1 = 2 * ((A - 1) - (A + 1) * cw) / a0; a2 = ((A + 1) - (A - 1) * cw - sA) / a0;
    }
};

// Detector de nivel: pico o RMS (dB)
struct Detector
{
    double rmsState = 0, rmsCoef = 0, peakState = 0, peakCoef = 0.9995;
    void setRms (double ms, double fs) { rmsCoef = coefMs (ms, fs); peakCoef = coefMs (8.0, fs); }
    void setPeakRelease (double ms, double fs) { peakCoef = coefMs (ms, fs); }
    void reset() { rmsState = 0; peakState = 0; }
    // Pico con retencion breve (~8 ms): sigue la envolvente sin rizado de la onda
    inline double peakDb (double x) noexcept
    {
        const double a = std::abs (x);
        peakState = a > peakState ? a : peakCoef * peakState;
        return gainToDb (peakState);
    }
    inline double levelDb (double x, bool rms) noexcept
    {
        if (! rms) return peakDb (x);
        rmsState = rmsCoef * rmsState + (1.0 - rmsCoef) * x * x;
        return 10.0 * std::log10 (rmsState + 1e-20);
    }
};

// ---------------------------------------------------------------------------
//  Balistica generica en dB con release dependiente del programa:
//  si la reduccion se mantiene, el release se alarga (como los opticos,
//  el 1176 o el release "auto" de los compresores de bus).
// ---------------------------------------------------------------------------
struct Ballistics
{
    double gr = 0, sustain = 0, holdCount = 0;
    void reset() { gr = 0; sustain = 0; holdCount = 0; }

    inline double process (double target, double attMs, double relMs, double fs, double programAmount = 0.0,
                           double holdMs = 0.0, double relSlowMs = 0.0) noexcept
    {
        // Memoria: fraccion de tiempo reciente comprimiendo mas de 1 dB (constante ~1,5 s)
        const double sc = coefMs (1500.0, fs);
        sustain = sc * sustain + (1.0 - sc) * (target > 1.0 ? 1.0 : 0.0);

        if (target > gr)
        {
            gr = target + coefMs (attMs, fs) * (gr - target);
            holdCount = holdMs * 0.001 * fs;
        }
        else if (holdCount > 0) { holdCount -= 1.0; }
        else
        {
            double rel = relMs;
            if (relSlowMs > relMs) rel = relMs + (relSlowMs - relMs) * sustain;        // dos velocidades
            rel *= 1.0 + 3.0 * programAmount * sustain;                                   // memoria
            gr = target + coefMs (rel, fs) * (gr - target);
        }
        return gr;
    }
};

// ============================================================================
//  Cabina: compresor moderno
// ============================================================================
namespace cabina
{
enum Style { Limpio = 0, Clasico, Opto, Vocal, Bus, Punch, Bombeo };

struct Params
{
    double thr = 0, ratio = 4, knee = 6, attMs = 10, relMs = 100, holdMs = 0, range = 60;
    bool autoRel = false;
    int style = 0;
};

struct StyleInfo { bool rms; double rmsMs; bool feedback; double program; double kneeAdd; double attMul; };
inline StyleInfo styleInfo (int s)
{
    switch (s)
    {
        case Clasico: return { false, 0,  true,  0.2, 0,  1.0 };
        case Opto:    return { true,  10, false, 0.8, 6,  1.4 };
        case Vocal:   return { true,  5,  false, 0.4, 8,  1.0 };
        case Bus:     return { true,  30, false, 0.6, 4,  1.0 };
        case Punch:   return { false, 0,  true,  0.1, 0,  1.6 };
        case Bombeo:  return { false, 0,  false, 0.0, 0,  0.6 };
        default:      return { false, 0,  false, 0.0, 0,  1.0 };
    }
}

// Curva estatica (para la pantalla)
inline double staticGR (double xDb, const Params& p)
{
    const auto si = styleInfo (p.style);
    return std::min (p.range, softKneeGR (xDb, p.thr, p.ratio, p.knee + si.kneeAdd));
}

class Engine
{
public:
    void prepare (double f) { fs = f; for (auto& d : det) d.setPeakRelease (8.0, fs); rmsMsSet = -1.0; reset(); }
    void reset() { for (auto& d : det) d.reset(); bal.reset(); lastGain = 1.0; }

    // l, r: senal de deteccion (ya filtrada). Devuelve la reduccion en dB
    inline double process (double l, double r, const Params& p) noexcept
    {
        const auto si = styleInfo (p.style);
        if (si.rms && si.rmsMs != rmsMsSet) { for (auto& d : det) d.setRms (si.rmsMs, fs); rmsMsSet = si.rmsMs; }
        double xl = l, xr = r;
        if (si.feedback) { xl *= lastGain; xr *= lastGain; }
        const double lvl = std::max (det[0].levelDb (xl, si.rms), det[1].levelDb (xr, si.rms)) + (si.rms ? 3.0 : 0.0);
        double target = staticGR (lvl, p);
        if (si.feedback) target *= 1.3;     // la realimentacion necesita un poco mas para llegar a la misma reduccion
        double rel = p.relMs, relSlow = 0.0;
        if (p.autoRel) { rel = std::min (p.relMs, 60.0); relSlow = std::max (p.relMs, 600.0); }
        const double gr = std::min (p.range, bal.process (target, p.attMs * si.attMul, rel, fs, si.program, p.holdMs, relSlow));
        lastGain = dbToGain (-gr);
        return gr;
    }

private:
    double fs = 48000.0, lastGain = 1.0, rmsMsSet = -1.0;
    std::array<Detector, 2> det;
    Ballistics bal;
};
} // namespace cabina

// ============================================================================
//  Nivelador: optico (celda T4). Ataque de ~10 ms; release en dos etapas
//  (la mitad en 40-90 ms, el resto en segundos) con memoria.
// ============================================================================
namespace nivelador
{
enum Model { LA2 = 0, Gray, Silver };
struct Params { double peak = 0; bool limit = false; double emphasis = 0; int model = Gray; };

struct ModelInfo { double attMs, fastMs, slowMs, colour; };
inline ModelInfo info (int m)
{
    // LA-2: el mas lento y apagado. Gray: el clasico. Silver: el mas rapido y directo.
    // segunda etapa: de "slowMs" (poca compresion) hasta x15 con compresion larga y fuerte
    // (UA: 60 ms el primer 50 %, luego 1-15 s segun lo que se haya comprimido)
    if (m == LA2)    return { 15.0, 90.0, 1500.0, 0.35 };
    if (m == Silver) return { 6.0, 40.0, 500.0, 0.0 };
    return { 10.0, 60.0, 1000.0, 0.15 };
}

inline double threshold (const Params& p) { return 6.0 - 0.46 * p.peak; }   // Peak Reduction 0..100 -> +6..-40 dBFS
inline double staticGR (double xDb, const Params& p)
{
    return p.limit ? softKneeGR (xDb, threshold (p), 12.0, 4.0) : softKneeGR (xDb, threshold (p), 3.0, 12.0);
}

class Engine
{
public:
    void prepare (double f) { fs = f; det.setRms (5.0, fs); reset(); }
    void reset() { det.reset(); fast = slow = 0; memory = 0; }

    inline double process (double l, double r, const Params& p) noexcept
    {
        const auto mi = info (p.model);
        const double x = 0.5 * (l + r);
        const double target = staticGR (det.levelDb (x, true) + 3.0, p);
        const double a = coefMs (mi.attMs, fs);
        // memoria: cuanto mas tiempo y mas fuerte comprime, mas tarda en soltar la segunda etapa
        const double mc = coefMs (3000.0, fs);
        memory = mc * memory + (1.0 - mc) * std::min (1.0, target / 10.0);
        if (target > fast) fast = target + a * (fast - target); else fast = target + coefMs (mi.fastMs, fs) * (fast - target);
        if (target > slow) slow = target + a * (slow - target); else slow = target + coefMs (mi.slowMs * (1.0 + 14.0 * memory), fs) * (slow - target);
        return 0.5 * (fast + slow);
    }

private:
    double fs = 48000.0, fast = 0, slow = 0, memory = 0;
    Detector det;
};
} // namespace nivelador

// ============================================================================
//  Sesenta y Siete: FET. Umbral fijo; se comprime subiendo la entrada.
//  Ataque 20-800 us, release 50 ms - 1,1 s; 4, 8, 12, 20:1 y "todos".
// ============================================================================
namespace fet
{
enum Revision { RevA = 0, RevE, RevF, RevH };
struct Params { double inputDb = 0; int attack = 4, release = 4, ratio = 0; int revision = RevE; };

inline double attackMs (int k)  { return 0.8 * std::pow (0.02 / 0.8, (std::clamp (k, 1, 7) - 1) / 6.0); }   // 1 = 800 us, 7 = 20 us
inline double releaseMs (int k) { return 1100.0 * std::pow (50.0 / 1100.0, (std::clamp (k, 1, 7) - 1) / 6.0); }
inline double ratioValue (int r) { const double v[] { 4, 8, 12, 20, 16 }; return v[std::clamp (r, 0, 4)]; }
inline bool allButtons (int r) { return r == 4; }
constexpr double kThreshold = -10.0;   // dBFS, despues de la entrada (calibrado a 0 VU = -20 dBFS: con la entrada a +10 comprime una pista normal)

struct RevInfo { double distortion, programRel, attMul; };
inline RevInfo revInfo (int r)
{
    if (r == RevA) return { 0.45, 0.6, 1.2 };   // Bluestripe: agresivo, mas distorsion
    if (r == RevF) return { 0.10, 0.3, 1.0 };   // F: el mas limpio
    if (r == RevH) return { 0.30, 0.3, 1.0 };   // Silverface: mas mordida en medios
    return { 0.22, 0.4, 1.0 };                  // C/D/E Blackface LN: el clasico
}

inline double staticGR (double xDb, const Params& p)
{
    const double knee = allButtons (p.ratio) ? 10.0 : (p.ratio == 0 ? 6.0 : 3.0);
    return softKneeGR (xDb + p.inputDb, kThreshold, ratioValue (p.ratio), knee);
}

class Engine
{
public:
    void prepare (double f) { fs = f; det.setPeakRelease (5.0, fs); reset(); }
    void reset() { bal.reset(); det.reset(); over = 0; }

    inline double process (double l, double r, const Params& p) noexcept
    {
        const auto ri = revInfo (p.revision);
        const double lvl = det.peakDb (std::max (std::abs (l), std::abs (r)));
        double target = staticGR (lvl, p);
        double att = attackMs (p.attack) * ri.attMul;
        if (allButtons (p.ratio))
        {
            // "Todos los botones": ataque con retraso y sobrecompresion en los golpes
            att *= 3.0;
            const double oc = coefMs (30.0, fs);
            over = oc * over + (1.0 - oc) * target;
            target += 0.6 * std::max (0.0, target - over);
        }
        return bal.process (target, att, releaseMs (p.release), fs, ri.programRel);
    }

private:
    double fs = 48000.0, over = 0;
    Detector det;
    Ballistics bal;
};
} // namespace fet

// ============================================================================
//  Mustang: variable-mu. La ratio crece con la reduccion (rodilla muy suave),
//  seis constantes de tiempo + Constante 7 Hankins y control de transitorios.
// ============================================================================
namespace mu
{
struct Params { double inputDb = 0, threshold = 0; int timeConst = 2; double transientMs = 0; bool ms = false; };

struct TC { double attMs, relMs, relSlowMs; bool rms; };
inline TC timeConstant (int i)
{
    switch (std::clamp (i, 1, 7))
    {
        case 1: return { 0.2, 300, 0, false };        // Punch
        case 2: return { 0.2, 800, 0, false };        // Pulso
        case 3: return { 0.4, 2000, 0, true };        // Voz
        case 4: return { 0.8, 5000, 0, true };        // Pegamento (ataque 0,8 ms segun la hoja del 670)
        case 5: return { 0.4, 2000, 10000, true };    // Auto lento
        case 6: return { 0.2, 300, 25000, true };     // Auto profundo
        default: return { 6.0, 1200, 8000, true };    // 7 Hankins: ataque lento que respeta el golpe, pegamento que respira
    }
}

inline double thresholdDb (const Params& p) { return -3.0 * p.threshold; }   // 0..10 -> 0..-30 dBFS

// Rodilla variable-mu: la ratio va de ~1,3:1 a ~8:1 segun lo que se pasa
inline double staticGR (double xDb, const Params& p)
{
    const double over = xDb + p.inputDb - thresholdDb (p);
    const double ov = 0.5 * (over + std::sqrt (over * over + 10.0));   // rampa suave (rodilla de unos 6 dB)
    const double ratio = std::min (8.0, 1.3 + ov / 4.0);
    return ov * (1.0 - 1.0 / ratio);
}

class Engine
{
public:
    void prepare (double f) { fs = f; for (auto& d : det) d.setRms (40.0, fs); reset(); }
    void reset() { for (auto& d : det) d.reset(); for (auto& b : bal) b.reset(); for (auto& t : trans) t = 0; }

    // Devuelve la reduccion de cada canal (en M/S: canal 0 = M, 1 = S)
    inline void process (double a, double b, const Params& p, double& grA, double& grB) noexcept
    {
        const auto tc = timeConstant (p.timeConst);
        const double in[2] { a, b };
        double out[2];
        double linked = 0;
        for (int c = 0; c < 2; ++c)
        {
            const double lvl = det[(size_t) c].levelDb (in[c], tc.rms) + (tc.rms ? 3.0 : 0.0);
            out[c] = bal[(size_t) c].process (staticGR (lvl, p), tc.attMs, tc.relMs, fs, 0.0, 0.0, tc.relSlowMs);
            linked = std::max (linked, out[c]);
        }
        if (! p.ms) out[0] = out[1] = linked;   // estereo enlazado; en M/S cada parte va por su cuenta
        // Transitorios: la reduccion entra con retraso, asi el golpe pasa
        for (int c = 0; c < 2; ++c)
        {
            auto& t = trans[(size_t) c];
            if (out[c] > t) t = out[c] + coefMs (p.transientMs, fs) * (t - out[c]); else t = out[c];
        }
        grA = trans[0]; grB = trans[1];
    }

private:
    double fs = 48000.0;
    std::array<Detector, 2> det;
    std::array<Ballistics, 2> bal;
    std::array<double, 2> trans {};
};
} // namespace mu

// ============================================================================
//  Formacion: compresor de bus VCA
// ============================================================================
namespace bus
{
struct Params { double thr = 0; int ratio = 0, attack = 4, release = 4; };
inline double ratioValue (int i)  { const double v[] { 2, 4, 10 }; return v[std::clamp (i, 0, 2)]; }
inline double attackMs (int i)    { const double v[] { 0.1, 0.3, 1, 3, 10, 30 }; return v[std::clamp (i, 0, 5)]; }
inline bool autoRelease (int i)   { return i >= 4; }
inline double releaseMs (int i)   { const double v[] { 100, 300, 600, 1200 }; return v[std::clamp (i, 0, 3)]; }

inline double staticGR (double xDb, const Params& p) { return softKneeGR (xDb, p.thr, ratioValue (p.ratio), 2.0); }

class Engine
{
public:
    void prepare (double f) { fs = f; det.setPeakRelease (8.0, fs); reset(); }
    void reset() { bal.reset(); det.reset(); }
    inline double process (double l, double r, const Params& p) noexcept
    {
        const double lvl = det.peakDb (std::max (std::abs (l), std::abs (r)));
        const double target = staticGR (lvl, p);
        if (autoRelease (p.release)) return bal.process (target, attackMs (p.attack), 100.0, fs, 0.0, 0.0, 1200.0);   // auto: 0,1 s a 1,2 s
        return bal.process (target, attackMs (p.attack), releaseMs (p.release), fs);
    }

private:
    double fs = 48000.0;
    Detector det;
    Ballistics bal;
};
} // namespace bus
} // namespace dyn
