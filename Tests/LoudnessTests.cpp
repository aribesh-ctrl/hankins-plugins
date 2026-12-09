// Pruebas del motor de medida con senales de EBU Tech 3341 / 3342
#include "LoudnessMeter.h"
#include "LoudnessProfiles.h"
#include <cstdio>

using namespace hs::meter;
static int fails = 0;
static void check (const char* name, double got, double want, double tol)
{
    const bool ok = std::abs (got - want) <= tol;
    std::printf ("%s %-55s %8.2f (esperado %.2f +-%.2f)\n", ok ? "OK  " : "FALLO", name, got, want, tol);
    if (! ok) ++fails;
}

struct Seg { double dbfs, seconds, freq; };
static void run (LoudnessMeter& m, double fs, std::vector<Seg> segs, double phaseOffset = 0.0, bool antiphase = false)
{
    std::vector<float> l (4800), r (4800);
    double ph = phaseOffset;
    for (auto& s : segs)
    {
        const double a = std::pow (10.0, s.dbfs / 20.0);
        long long total = (long long) (s.seconds * fs);
        while (total > 0)
        {
            const int n = (int) std::min<long long> (4800, total);
            for (int i = 0; i < n; ++i) { const float v = (float) (a * std::sin (ph)); l[(size_t) i] = v; r[(size_t) i] = antiphase ? -v : v; ph += 2 * kPi * s.freq / fs; }
            m.process (l.data(), r.data(), n);
            total -= n;
        }
    }
}

int main()
{
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("--- %.0f Hz ---\n", fs);
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -23, 20, 1000 } });
          check ("3341 caso 1: seno 1 kHz -23 dBFS -> integrada", m.integrated.load(), -23.0, 0.1);
          check ("  momentanea", m.momentary.load(), -23.0, 0.1);
          check ("  corto plazo", m.shortTerm.load(), -23.0, 0.1); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -33, 20, 1000 } });
          check ("3341 caso 2: -33 dBFS -> integrada", m.integrated.load(), -33.0, 0.1); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -36, 10, 1000 }, { -23, 60, 1000 }, { -36, 10, 1000 } });
          check ("3341 caso 3: -36/-23/-36 -> integrada (puerta relativa)", m.integrated.load(), -23.0, 0.1); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -72, 10, 1000 }, { -36, 10, 1000 }, { -23, 60, 1000 }, { -36, 10, 1000 }, { -72, 10, 1000 } });
          check ("3341 caso 4: con silencio bajo -70 -> integrada", m.integrated.load(), -23.0, 0.1); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -20, 20, 1000 }, { -30, 20, 1000 } });
          check ("3342 caso 1: -20/-30 -> LRA", m.lra.load(), 10.0, 1.0); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -20, 20, 1000 }, { -15, 20, 1000 } });
          check ("3342 caso 2: -20/-15 -> LRA", m.lra.load(), 5.0, 1.0); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { 0, 3, fs / 4 } }, kPi / 4);
          check ("True peak: fs/4 a 45 grados (muestras a -3 dB)", m.truePeakMax.load(), 0.0, 0.5);
          check ("  pico de muestra", m.samplePeakMax.load(), -3.01, 0.05); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -6, 3, 997 } });
          check ("True peak: seno 997 Hz a -6 dBFS", m.truePeakMax.load(), -6.0, 0.2); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -12, 3, 500 } }, 0, true);
          check ("Fase: L y R en contrafase -> correlacion", m.averageCorrelation.load(), -1.0, 0.02); }
        { LoudnessMeter m; m.prepare (fs); run (m, fs, { { -12, 3, 500 } });
          check ("Fase: mono -> correlacion", m.averageCorrelation.load(), 1.0, 0.02); }
    }
    // Perfiles: comprobacion de textos con acentos
    auto ps = hs::loudness::profiles();
    std::printf ("Perfiles: %d. Ejemplo: %s\n", (int) ps.size(), ps.back().name.toRawUTF8());
    std::printf (fails == 0 ? "TODAS LAS PRUEBAS SUPERADAS\n" : "HAY FALLOS\n");
    return fails == 0 ? 0 : 1;
}
