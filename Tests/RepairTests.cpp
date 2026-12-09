// Pruebas del bloque de reparacion: STFT, Niebla, Brisa, Techo y Cleaner
#include <juce_gui_basics/juce_gui_basics.h>
#include "Spectral.h"
#include <cstdio>
static int fails = 0;
static void check (const char* n, bool ok, double v) { std::printf ("%s %-66s %10.4g\n", ok ? "OK  " : "FALLO", n, v); if (! ok) ++fails; }

#ifdef HS_REPAIR_PLUGINS
#include "RepairPluginTests.inc"
#endif

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    for (int order : { 9, 11 })
    {
        spec::Stft s; s.prepare (order, 2, [] (std::complex<float>**, int, int) {});
        const int N = 1 << order;
        std::vector<float> l (20000), r (20000), ol, orr;
        juce::Random rng (1);
        for (size_t i = 0; i < l.size(); ++i) { l[i] = rng.nextFloat() * 2 - 1; r[i] = std::sin (i * 0.01f); }
        ol = l; orr = r;
        float* ch[2] { ol.data(), orr.data() };
        for (int pos = 0; pos < 20000; pos += 333) { float* c2[2] { ch[0] + pos, ch[1] + pos }; s.process (c2, 2, std::min (333, 20000 - pos)); }
        double err = 0;
        for (int i = N * 2; i < 20000; ++i) err = std::max (err, (double) std::abs (ol[(size_t) i] - l[(size_t) (i - N)]) + std::abs (orr[(size_t) i] - r[(size_t) (i - N)]));
        check (order == 9 ? "STFT 512: reconstruccion perfecta (latencia N)" : "STFT 2048: reconstruccion perfecta (latencia N)", err < 1e-4, err);
    }
#ifdef HS_REPAIR_PLUGINS
    runPluginTests();
#endif
    std::printf (fails == 0 ? "TODAS LAS PRUEBAS SUPERADAS\n" : "HAY FALLOS\n");
    return fails;
}
