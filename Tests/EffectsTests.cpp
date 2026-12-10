// Pruebas numericas de Hangar RB (reverb) y Eco Charlie DL (delay)
#include <juce_gui_basics/juce_gui_basics.h>
#define HB_NO_PLUGIN_ENTRY 1
#include "PluginShell.h"
#include "Dynamics.h"
#include "VintageEQ.h"
#include "SpectrumPair.h"   // cabeceras comunes fuera de los espacios de nombres de cada plugin
#include "ScopeWindow.h"
#include <cstdio>

namespace hg {
#include "../Plugins/Hangar/Hangar.cpp"
}
namespace ec {
#include "../Plugins/Eco/Eco.cpp"
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new hg::HangarProcessor(); }

static int fails = 0;
static void check (const char* n, bool ok, double v) { std::printf ("%s %-70s %10.4g\n", ok ? "OK  " : "FALLO", n, v); if (! ok) ++fails; }
static constexpr double fs = 48000.0;

static void setP (hs::PluginBase& p, const juce::String& id, float v) { auto* x = p.apvts.getParameter (id); x->setValueNotifyingHost (x->convertTo0to1 (v)); }
template <typename P> static std::unique_ptr<P> make() { auto p = std::make_unique<P>(); p->setPlayConfigDetails (2, 2, fs, 480); p->prepareToPlay (fs, 480); return p; }
static void runAll (hs::PluginBase& p, std::vector<float>& l, std::vector<float>& r)
{
    juce::MidiBuffer m;
    for (int pos = 0; pos < (int) l.size(); pos += 480)
    {
        const int k = std::min (480, (int) l.size() - pos);
        float* ch[2] { l.data() + pos, r.data() + pos };
        juce::AudioBuffer<float> b (ch, 2, k); p.processBlock (b, m);
    }
}

// RT60 por integracion de Schroeder (T20: de -5 a -25 dB, x3)
static double rt60 (const std::vector<float>& l, const std::vector<float>& r)
{
    const size_t n = l.size();
    std::vector<double> e (n + 1, 0.0);
    for (size_t i = n; i-- > 0;) e[i] = e[i + 1] + (double) l[i] * l[i] + (double) r[i] * r[i];
    const double e0 = e[0];
    double t5 = -1, t25 = -1;
    for (size_t i = 0; i < n; ++i)
    {
        const double d = 10 * std::log10 (e[i] / e0 + 1e-30);
        if (t5 < 0 && d <= -5) t5 = i / fs;
        if (t25 < 0 && d <= -25) { t25 = i / fs; break; }
    }
    return (t25 - t5) * 3.0;
}

static void hangar()
{
    const char* names[] = { "Sala", "Habitacion", "Placa", "Hangar" };
    for (int m = 0; m < 4; ++m)
        for (float rt : { 1.0f, 2.5f, 6.0f })
        {
            auto p = make<hg::HangarProcessor>();
            setP (*p, "rb_mode", (float) m); setP (*p, "rb_decay", rt); setP (*p, "rb_damp", 100); setP (*p, "rb_mod", 0);
            setP (*p, "rb_er", 0); setP (*p, "rb_predelay", 0); setP (*p, "rb_lowcut", 20); setP (*p, "rb_highcut", 20000);
            setP (*p, "rb_wetonly", 1);
            const int n = (int) (fs * rt * 1.6 + fs);
            std::vector<float> l (n, 0.0f), r (n, 0.0f);
            juce::Random rng (5); for (int i = 0; i < 2400; ++i) { l[(size_t) i] = rng.nextFloat() - 0.5f; r[(size_t) i] = rng.nextFloat() - 0.5f; }
            runAll (*p, l, r);
            const double meas = rt60 (l, r);
            const double ratio = meas / rt;
            char buf[128]; std::snprintf (buf, sizeof buf, "Hangar %s: RT60 medido / pedido con %.1f s (0,85-1,15)", names[m], rt);
            check (buf, ratio > 0.85 && ratio < 1.15, ratio);
        }
    {   // Estabilidad con caida maxima, modulacion y congelado
        auto p = make<hg::HangarProcessor>();
        setP (*p, "rb_mode", 3); setP (*p, "rb_decay", 20); setP (*p, "rb_mod", 100); setP (*p, "rb_wetonly", 1); setP (*p, "rb_damp", 100);
        const int n = (int) (fs * 20);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        for (int i = 0; i < (int) fs; ++i) l[(size_t) i] = r[(size_t) i] = (float) (0.5 * std::sin (i * 0.05));
        runAll (*p, l, r);
        double pk = 0; for (int i = 0; i < n; ++i) pk = std::max (pk, (double) std::abs (l[(size_t) i]));
        check ("Hangar: 20 s con caida de 20 s y modulacion maxima, sin desbocarse (pico)", pk < 4.0 && std::isfinite (pk), pk);
        setP (*p, "rb_freeze", 1);
        std::vector<float> a (n, 0.0f), b (n, 0.0f);
        runAll (*p, a, b);
        double e1 = 0, e2 = 0;
        for (int i = 0; i < (int) fs; ++i) { e1 += (double) a[(size_t) i] * a[(size_t) i]; e2 += (double) a[(size_t) (n - (int) fs + i)] * a[(size_t) (n - (int) fs + i)]; }
        const double drop = 10 * std::log10 (e1 / (e2 + 1e-30));
        check ("Hangar congelado: la cola se mantiene 20 s (caida en dB < 3)", drop < 3.0 && drop > -3.0, drop);
    }
    {   // Mezcla 0: intacto
        auto p = make<hg::HangarProcessor>(); setP (*p, "rb_decay", 4);
        std::vector<float> l (48000), r (48000); for (int i = 0; i < 48000; ++i) l[(size_t) i] = r[(size_t) i] = (float) std::sin (i * 0.03);
        auto l0 = l; runAll (*p, l, r);
        double d = 0; for (int i = 0; i < 48000; ++i) d = std::max (d, (double) std::abs (l[(size_t) i] - l0[(size_t) i]));
        check ("Hangar con mezcla a 0: la senal no cambia", d == 0.0, d);
    }
}

static int peakIndex (const std::vector<float>& x, int a, int b) { int bi = a; for (int i = a; i < b; ++i) if (std::abs (x[(size_t) i]) > std::abs (x[(size_t) bi])) bi = i; return bi; }
static double energy (const std::vector<float>& x, int c, int w) { double e = 0; for (int i = std::max (0, c - w); i < std::min ((int) x.size(), c + w); ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return e; }

static void eco()
{
    {   // Digital: tiempo exacto y repeticiones con la proporcion pedida
        auto p = make<ec::EcoProcessor>();
        setP (*p, "dl_sync", 0); setP (*p, "dl_time", 250); setP (*p, "dl_feedback", 50); setP (*p, "dl_wetonly", 1);
        setP (*p, "dl_lowcut", 20); setP (*p, "dl_highcut", 20000);
        std::vector<float> l (60000, 0.0f), r (60000, 0.0f); l[100] = r[100] = 1.0f;
        runAll (*p, l, r);
        const int p1 = peakIndex (l, 1000, 18000), p2 = peakIndex (l, 18000, 30000), p3 = peakIndex (l, 30000, 42000);
        check ("Eco digital: primer eco a 250 ms exactos (muestras de error)", std::abs (p1 - 12100) <= 1, p1 - 12100);
        check ("Eco digital: segundo eco a 500 ms (muestras de error)", std::abs (p2 - 24100) <= 1, p2 - 24100);
        const double g12 = std::sqrt (energy (l, p2, 200) / energy (l, p1, 200)), g23 = std::sqrt (energy (l, p3, 200) / energy (l, p2, 200));
        // Repeticiones al 50 %: curva de cinta (raiz) -> ~0,71 por pasada, menos lo poco que quitan los filtros suaves del bucle
        check ("Eco digital: repeticiones al 50 % -> cada eco ~0,7 del anterior (2.a/1.a)", g12 > 0.6 && g12 < 0.75, g12);
        check ("Eco digital: caida progresiva y constante (3.a/2.a igual que 2.a/1.a)", std::abs (g23 - g12) < 0.03, g23);
    }
    {   // Sincronia: a 120 BPM una negra = 500 ms; con puntillo de corchea = 375 ms
        auto p = make<ec::EcoProcessor>();
        setP (*p, "dl_sync", 1); setP (*p, "dl_note", 8); setP (*p, "dl_feedback", 0); setP (*p, "dl_wetonly", 1);
        std::vector<float> l (40000, 0.0f), r (40000, 0.0f); l[0] = r[0] = 1.0f;
        runAll (*p, l, r);
        check ("Eco sincronizado: negra a 120 BPM = 500 ms (muestras de error)", std::abs (peakIndex (l, 1000, 39000) - 24000) <= 2, peakIndex (l, 1000, 39000) - 24000);
        auto q = make<ec::EcoProcessor>();
        setP (*q, "dl_sync", 1); setP (*q, "dl_note", 6); setP (*q, "dl_feedback", 0); setP (*q, "dl_wetonly", 1);
        std::vector<float> a (40000, 0.0f), b (40000, 0.0f); a[0] = b[0] = 1.0f;
        runAll (*q, a, b);
        check ("Eco sincronizado: corchea con puntillo = 375 ms (muestras de error)", std::abs (peakIndex (a, 1000, 39000) - 18000) <= 2, peakIndex (a, 1000, 39000) - 18000);
    }
    {   // Ping-pong: el primer eco a la izquierda, el segundo a la derecha
        auto p = make<ec::EcoProcessor>();
        setP (*p, "dl_sync", 0); setP (*p, "dl_time", 200); setP (*p, "dl_feedback", 60); setP (*p, "dl_routing", 1); setP (*p, "dl_wetonly", 1);
        std::vector<float> l (40000, 0.0f), r (40000, 0.0f); l[0] = r[0] = 1.0f;
        runAll (*p, l, r);
        const double e1l = energy (l, 9600, 300), e1r = energy (r, 9600, 300), e2l = energy (l, 19200, 300), e2r = energy (r, 19200, 300);
        check ("Eco ping-pong: primer eco a la izquierda (dB izq - der)", 10 * std::log10 (e1l / (e1r + 1e-30)) > 40, 10 * std::log10 (e1l / (e1r + 1e-30)));
        check ("Eco ping-pong: segundo eco a la derecha (dB der - izq)", 10 * std::log10 (e2r / (e2l + 1e-30)) > 40, 10 * std::log10 (e2r / (e2l + 1e-30)));
    }
    {   // Cinta al 100 %: se mantiene acotado (saturacion)
        auto p = make<ec::EcoProcessor>();
        setP (*p, "dl_mode", 1); setP (*p, "dl_sync", 0); setP (*p, "dl_time", 120); setP (*p, "dl_feedback", 100); setP (*p, "dl_drive", 80); setP (*p, "dl_wow", 100);
        setP (*p, "dl_lowcut", 20); setP (*p, "dl_highcut", 20000); setP (*p, "dl_wetonly", 1);
        const int n = (int) (fs * 20);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        for (int i = 0; i < 4800; ++i) l[(size_t) i] = r[(size_t) i] = (float) (0.9 * std::sin (i * 0.04));
        runAll (*p, l, r);
        double pk = 0; bool fin = true; for (int i = 0; i < n; ++i) { pk = std::max (pk, (double) std::abs (l[(size_t) i])); fin &= std::isfinite (l[(size_t) i]); }
        check ("Eco cinta con repeticiones al 100 %: 20 s acotado (pico)", fin && pk < 4.5, pk);
    }
    {   // Mezcla 0: intacto
        auto p = make<ec::EcoProcessor>();
        std::vector<float> l (48000), r (48000); for (int i = 0; i < 48000; ++i) l[(size_t) i] = r[(size_t) i] = (float) std::sin (i * 0.03);
        auto l0 = l; runAll (*p, l, r);
        double d = 0; for (int i = 0; i < 48000; ++i) d = std::max (d, (double) std::abs (l[(size_t) i] - l0[(size_t) i]));
        check ("Eco con mezcla a 0: la senal no cambia", d == 0.0, d);
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    hangar();
    eco();
    std::printf (fails == 0 ? "TODAS LAS PRUEBAS SUPERADAS\n" : "HAY FALLOS\n");
    return fails;
}
