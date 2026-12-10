// Pruebas numericas de Carga Pesada FT, Chispa XC, Tuning, Sonrisa RS y Damper Resonances
#include <juce_gui_basics/juce_gui_basics.h>
#define HB_NO_PLUGIN_ENTRY 1
#include "PluginShell.h"
#include "Spectral.h"
#include "Dynamics.h"
#include "VintageEQ.h"
#include "SpectrumPair.h"   // cabeceras comunes fuera de los espacios de nombres de cada plugin
#include "ScopeWindow.h"
#include <cstdio>

namespace cg {
#include "../Plugins/Carga/Carga.cpp"
}
namespace ch {
#include "../Plugins/Chispa/Chispa.cpp"
}
namespace dp {
#include "../Plugins/Diapason/Diapason.cpp"
}
namespace sr {
#include "../Plugins/Sonrisa/Sonrisa.cpp"
}
namespace tb {
#include "../Plugins/Turbulencia/Turbulencia.cpp"
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new cg::CargaProcessor(); }

static int fails = 0;
static void check (const char* n, bool ok, double v) { std::printf ("%s %-72s %10.4g\n", ok ? "OK  " : "FALLO", n, v); if (! ok) ++fails; }
static constexpr double fs = 48000.0, twoPi = 2 * juce::MathConstants<double>::pi;
static void setP (hs::PluginBase& p, const juce::String& id, float v) { auto* x = p.apvts.getParameter (id); x->setValueNotifyingHost (x->convertTo0to1 (v)); }
template <typename P> static std::unique_ptr<P> make() { auto p = std::make_unique<P>(); p->setPlayConfigDetails (2, 2, fs, 480); p->prepareToPlay (fs, 480); return p; }
static void runAll (hs::PluginBase& p, std::vector<float>& l, std::vector<float>& r)
{
    juce::MidiBuffer m;
    for (int pos = 0; pos < (int) l.size(); pos += 480)
    {
        const int k = std::min (480, (int) l.size() - pos);
        float* chs[2] { l.data() + pos, r.data() + pos };
        juce::AudioBuffer<float> b (chs, 2, k); p.processBlock (b, m);
    }
}
static double tone (const std::vector<float>& x, int a, int b, double f)
{
    double c = 0, s = 0;
    for (int i = a; i < b; ++i) { c += x[(size_t) i] * std::cos (twoPi * f * i / fs); s += x[(size_t) i] * std::sin (twoPi * f * i / fs); }
    return 2.0 * std::sqrt (c * c + s * s) / (b - a);
}
static double rmsDb (const std::vector<float>& x, int a, int b) { double e = 0; for (int i = a; i < b; ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return 10 * std::log10 (e / (b - a) + 1e-30); }
static double db (double g) { return 20 * std::log10 (g + 1e-20); }
static std::vector<float> sine (int n, double f, double a) { std::vector<float> v ((size_t) n); for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (a * std::sin (twoPi * f * i / fs)); return v; }

static void carga()
{
    const int n = (int) (3 * fs);
    // musica sencilla: 110 Hz + 440 Hz con envolvente
    std::vector<float> s ((size_t) n);
    for (int i = 0; i < n; ++i) s[(size_t) i] = (float) ((0.3 * std::sin (twoPi * 110 * i / fs) + 0.15 * std::sin (twoPi * 440 * i / fs)) * (0.6 + 0.4 * std::sin (twoPi * 2 * i / fs)));
    auto p = make<cg::CargaProcessor>(); setP (*p, "ft_fat", 60);
    auto l = s, r = s; runAll (*p, l, r);
    const double lvl = rmsDb (l, (int) fs, n) - rmsDb (s, (int) fs, n);
    check ("Carga: con carga al 60 % el volumen queda compensado (dB)", std::abs (lvl) < 1.5, lvl);
    const double h3 = db (tone (l, (int) fs, n, 330) / tone (l, (int) fs, n, 110));
    check ("Carga: aparecen armonicos (3.er armonico del grave, dB)", h3 > -45, h3);
    // proteger graves: un 50 Hz pasa casi limpio
    auto q = make<cg::CargaProcessor>(); setP (*q, "ft_fat", 70); setP (*q, "ft_protect", 1); setP (*q, "ft_comp", 1);
    auto a = sine (n, 50, 0.4), b = a; runAll (*q, a, b);
    const double h = db (tone (a, (int) fs, n, 150) / tone (a, (int) fs, n, 50));
    check ("Carga: con 'proteger graves' un 50 Hz casi no distorsiona (3.er arm., dB)", h < -35, h);
    // mezcla en paralelo alineada: sin peine (un ruido con mezcla 50 % no pierde agudos)
    auto m = make<cg::CargaProcessor>(); setP (*m, "ft_fat", 1); setP (*m, "ft_mix", 50); setP (*m, "ft_comp", 0);
    auto w = sine (n, 9000, 0.05), w2 = w; runAll (*m, w, w2);
    const double lossHf = db (tone (w, (int) fs, n, 9000) / 0.05);
    check ("Carga: mezcla en paralelo alineada, 9 kHz sin cancelacion (dB)", lossHf > -1.5, lossHf);
}

static void chispa()
{
    const int n = (int) (2 * fs);
    auto p = make<ch::ChispaProcessor>(); setP (*p, "xc_amount", 60); setP (*p, "xc_freq", 3000);
    auto l = sine (n, 500, 0.3), r = l; auto ref = l; runAll (*p, l, r);
    const int lat = p->getLatencySamples();   // el sobremuestreo x4 retrasa la salida
    double dmax = 0; for (int i = (int) fs; i < n; ++i) dmax = std::max (dmax, (double) std::abs (l[(size_t) i] - ref[(size_t) (i - lat)]));
    check ("Chispa: un 500 Hz (por debajo de la sintonia) no se toca (diferencia maxima)", dmax < 0.003, dmax);
    auto q = make<ch::ChispaProcessor>(); setP (*q, "xc_amount", 60); setP (*q, "xc_freq", 3000); setP (*q, "xc_mode", 0);
    auto a = sine (n, 4000, 0.2), b = a; runAll (*q, a, b);
    const double h2 = db (tone (a, (int) fs, n, 8000) / 0.2);
    check ("Chispa calido: un 4 kHz genera su 2.o armonico (8 kHz, dB)", h2 > -40 && h2 < -6, h2);
    auto w = make<ch::ChispaProcessor>(); setP (*w, "xc_amount", 60); setP (*w, "xc_freq", 3000); setP (*w, "xc_mode", 1);
    auto c = sine (n, 4000, 0.2), d = c; runAll (*w, c, d);
    const double h3 = db (tone (c, (int) fs, n, 12000) / 0.2), h2b = db (tone (c, (int) fs, n, 8000) / 0.2);
    check ("Chispa brillante: domina el 3.er armonico sobre el 2.o (dB de diferencia)", h3 - h2b > 6, h3 - h2b);
    auto z = make<ch::ChispaProcessor>(); setP (*z, "xc_listen", 1);
    auto e = sine (n, 400, 0.3), f = e; runAll (*z, e, f);
    check ("Chispa: escuchar lo anadido con 400 Hz = casi silencio (dBFS)", rmsDb (e, (int) fs, n) < -60, rmsDb (e, (int) fs, n));
}

static void diapason()
{
    struct T { double hz; const char* note; int midi; };
    for (auto t : { T { 41.203, "Mi1 (bajo)", 28 }, T { 82.407, "Mi2 (guitarra)", 40 }, T { 110.0, "La2", 45 }, T { 440.0, "La4", 69 }, T { 987.77, "Si5", 83 } })
    {
        std::vector<float> x (4096);
        for (int i = 0; i < 4096; ++i) x[(size_t) i] = (float) (0.3 * std::sin (twoPi * t.hz * i / fs) + 0.15 * std::sin (twoPi * 2 * t.hz * i / fs) + 0.08 * std::sin (twoPi * 3 * t.hz * i / fs));
        const auto rd = dp::tuner::analyse (x.data(), 4096, fs, 440.0, 0);
        char buf[128]; std::snprintf (buf, sizeof buf, "Diapason: %s se lee bien y a menos de 2 cents (cents)", t.note);
        check (buf, rd.midi == t.midi && std::abs (rd.cents) < 2.0f, rd.midi == t.midi ? rd.cents : 999.0);
    }
    {
        std::vector<float> x (4096); for (int i = 0; i < 4096; ++i) x[(size_t) i] = (float) (0.3 * std::sin (twoPi * 442.0 * i / fs));
        const auto a = dp::tuner::analyse (x.data(), 4096, fs, 440.0, 0), b = dp::tuner::analyse (x.data(), 4096, fs, 442.0, 0);
        check ("Diapason: 442 Hz con referencia 440 = +7,85 cents (cents)", std::abs (a.cents - 7.85f) < 1.0f, a.cents);
        check ("Diapason: 442 Hz con referencia 442 = afinado (cents)", std::abs (b.cents) < 1.0f, b.cents);
    }
    {
        std::vector<float> x (4096); for (int i = 0; i < 4096; ++i) x[(size_t) i] = (float) (0.3 * std::sin (twoPi * 233.08 * i / fs));
        const auto rd = dp::tuner::analyse (x.data(), 4096, fs, 440.0, dp::tuner::transposeSemis (1));
        check ("Diapason en Si bemol: un Si bemol real se lee como Do (nota midi 60)", rd.midi == 60, rd.midi);
    }
    {
        auto p = make<dp::DiapasonProcessor>();
        auto l = sine ((int) fs, 300, 0.3), r = l, ref = l; runAll (*p, l, r);
        double d = 0; for (int i = 0; i < (int) fs; ++i) d = std::max (d, (double) std::abs (l[(size_t) i] - ref[(size_t) i]));
        check ("Diapason: no toca el audio (diferencia maxima)", d == 0.0, d);
    }
}

static void sonrisa()
{
    const int n = (int) (3 * fs);
    {
        auto p = make<sr::SonrisaProcessor>();
        auto l = sine (n, 200, 0.3), r = l, ref = l; runAll (*p, l, r);
        double d = 0; for (int i = 0; i < n; ++i) d = std::max (d, (double) std::abs (l[(size_t) i] - ref[(size_t) i]));
        check ("Sonrisa a 0: intacto (diferencia maxima)", d == 0.0, d);
    }
    {
        auto p = make<sr::SonrisaProcessor>(); setP (*p, "rs_amount", 100); setP (*p, "rs_style", 0); setP (*p, "rs_verb", 0);
        auto l = sine (n, 60, 0.3), r = l; runAll (*p, l, r);
        const double a = db (tone (l, 2 * (int) fs, n, 60) / 0.3);
        check ("Sonrisa subida al 100 %: el filtro quita el grave de 60 Hz (dB)", a < -20, a);
    }
    {
        auto p = make<sr::SonrisaProcessor>(); setP (*p, "rs_amount", 100); setP (*p, "rs_style", 1); setP (*p, "rs_verb", 0);
        auto l = sine (n, 8000, 0.3), r = l; runAll (*p, l, r);
        const double a = db (tone (l, 2 * (int) fs, n, 8000) / 0.3);
        check ("Sonrisa bajada al 100 %: el paso bajo quita 8 kHz (dB)", a < -20, a);
    }
    {
        auto p = make<sr::SonrisaProcessor>(); setP (*p, "rs_amount", 100); setP (*p, "rs_style", 3); setP (*p, "rs_verb", 100); setP (*p, "rs_reso", 100);
        std::vector<float> l ((size_t) (20 * fs), 0.0f), r = l;
        for (int i = 0; i < (int) fs; ++i) l[(size_t) i] = r[(size_t) i] = (float) (0.8 * std::sin (i * 0.05));
        runAll (*p, l, r);
        double pk = 0; bool fin = true; for (float v : l) { pk = std::max (pk, (double) std::abs (v)); fin &= std::isfinite (v); }
        check ("Sonrisa con todo al maximo: 20 s estable (pico)", fin && pk < 8.0, pk);
    }
}

static void turbulencia()
{
    const int n = (int) (4 * fs);
    juce::Random rng (2);
    std::vector<float> s ((size_t) n);
    // ruido ancho + una resonancia estrecha a 2,5 kHz que sobresale
    double b0 = 0, b1 = 0;
    for (int i = 0; i < n; ++i)
    {
        const double w = rng.nextFloat() * 2 - 1;
        b0 = 0.97 * b0 + 0.03 * w; b1 = w - b0;   // algo de inclinacion
        s[(size_t) i] = (float) (0.08 * (b0 * 4 + b1) + 0.12 * std::sin (twoPi * 2500 * i / fs));
    }
    auto p = make<tb::TurbulenciaProcessor>(); setP (*p, "tz_depth", 80); setP (*p, "tz_sel", 50); setP (*p, "tz_sharp", 60); setP (*p, "tz_lo", 150); setP (*p, "tz_hi", 16000);
    auto l = s, r = s; runAll (*p, l, r);
    const int L = p->getLatencySamples();
    const double res = db (tone (l, (int) (2 * fs) + L, n, 2500) / tone (s, (int) (2 * fs), n - L, 2500));
    check ("Turbulencia: la resonancia de 2,5 kHz baja al menos 6 dB (dB)", res <= -6, res);
    // el resto del espectro (banda 400-1000 Hz) casi no cambia
    auto band = [] (const std::vector<float>& x, int a, int b)
    {
        dyn::Biquad h1, h2, l1, l2; h1.highPass (400, fs); h2.highPass (400, fs); l1.lowPass (1000, fs); l2.lowPass (1000, fs);
        double e = 0; for (int i = 0; i < b; ++i) { const double y = l2.process (l1.process (h2.process (h1.process (x[(size_t) i])))); if (i >= a) e += y * y; } return 10 * std::log10 (e + 1e-30);
    };
    const double rest = band (l, (int) (2 * fs) + L, n) - band (s, (int) (2 * fs), n - L);
    check ("Turbulencia: el ruido lejos de la resonancia (400-1000 Hz) cambia menos de 1,5 dB", std::abs (rest) < 1.5, rest);
    auto z = make<tb::TurbulenciaProcessor>();
    auto a = s, b = s; runAll (*z, a, b);
    double d = 0; for (int i = L + 4096; i < n; ++i) d = std::max (d, (double) std::abs (a[(size_t) i] - s[(size_t) (i - L)]));
    check ("Turbulencia a 0: solo el retraso, sin cambio (diferencia maxima)", d < 1e-4, d);

    // Modos nuevos: los cinco bajan la resonancia (Volumen baja el rango entero: se mide que actua)
    auto resFor = [&] (std::function<void (tb::TurbulenciaProcessor&)> cfg)
    {
        auto q = make<tb::TurbulenciaProcessor>(); setP (*q, "tz_depth", 80); setP (*q, "tz_sel", 50); setP (*q, "tz_sharp", 60); setP (*q, "tz_lo", 150); setP (*q, "tz_hi", 16000);
        cfg (*q);
        auto ql = s, qr = s; runAll (*q, ql, qr);
        const int LL = q->currentLatency();   // la que usa de verdad (el aviso al host es asincrono)
        return std::make_pair (db (tone (ql, (int) (2 * fs) + LL, n, 2500) / tone (s, (int) (2 * fs), n - LL, 2500)), LL);
    };
    const char* modeNames[] { "Suave", "Duro", "Perceptual", "Volumen", "Inteligente" };
    for (int m = 0; m < 5; ++m)
    {
        if (m == 3) continue;
        const double rr = resFor ([m] (tb::TurbulenciaProcessor& q) { setP (q, "tz_mode", (float) m); }).first;
        check ((juce::String ("Turbulencia modo ") + modeNames[m] + ": la resonancia baja al menos 4 dB (dB)").toRawUTF8(), rr <= -4, rr);
    }
    // Nodos: menos accion en 2,5 kHz deja la resonancia casi intacta; mas accion la baja mas
    const double base = resFor ([] (tb::TurbulenciaProcessor&) {}).first;
    const double less = resFor ([] (tb::TurbulenciaProcessor& q) { setP (q, "tz_n3_f", 2500); setP (q, "tz_n3_g", -100); }).first;
    const double more = resFor ([] (tb::TurbulenciaProcessor& q) { setP (q, "tz_depth", 40); setP (q, "tz_n3_f", 2500); setP (q, "tz_n3_g", 100); }).first;
    const double half = resFor ([] (tb::TurbulenciaProcessor& q) { setP (q, "tz_depth", 40); }).first;
    check ("Turbulencia nodo a -100 % en 2,5 kHz: casi no toca la resonancia (dB)", less > -1.5, less);
    check ("Turbulencia nodo a +100 % en 2,5 kHz: baja mas que sin nodo (dB)", more < half - 2.0, more - half);
    juce::ignoreUnused (base);
    // Directo: latencia 512 y sigue funcionando
    const auto live = resFor ([] (tb::TurbulenciaProcessor& q) { setP (q, "live", 1); });
    check ("Turbulencia Directo: latencia de 512 muestras", live.second == 512, live.second);
    check ("Turbulencia Directo: la resonancia baja al menos 4 dB (dB)", live.first <= -4, live.first);
    // Volumen: un golpe de energia en el rango se baja; lo estable casi no
    {
        const int m2 = (int) (4 * fs);
        std::vector<float> v2 ((size_t) m2);
        juce::Random r2 (5);
        for (int i = 0; i < m2; ++i) { const bool burst = i >= (int) (3 * fs) && i < (int) (3.4 * fs); v2[(size_t) i] = (float) ((burst ? 0.25 : 0.03) * (r2.nextFloat() * 2 - 1)); }
        auto q = make<tb::TurbulenciaProcessor>(); setP (*q, "tz_depth", 80); setP (*q, "tz_mode", 3);
        auto ql = v2, qr = v2; runAll (*q, ql, qr);
        const int LL = q->currentLatency();
        auto en = [] (const std::vector<float>& x, int a0, int b0) { double e = 0; for (int i = a0; i < b0; ++i) e += x[(size_t) i] * x[(size_t) i]; return 10 * std::log10 (e + 1e-30); };
        const double burstCh = en (ql, (int) (3.05 * fs) + LL, (int) (3.35 * fs) + LL) - en (v2, (int) (3.05 * fs), (int) (3.35 * fs));
        const double steadyCh = en (ql, (int) (1.5 * fs) + LL, (int) (2.5 * fs) + LL) - en (v2, (int) (1.5 * fs), (int) (2.5 * fs));
        check ("Turbulencia Volumen: el golpe de energia baja al menos 3 dB (dB)", burstCh <= -3, burstCh);
        check ("Turbulencia Volumen: lo estable cambia menos de 1 dB (dB)", std::abs (steadyCh) < 1.0, steadyCh);
    }
    // Directo en blanco: solo el retraso
    {
        auto zz = make<tb::TurbulenciaProcessor>(); setP (*zz, "live", 1);
        auto za = s, zb = s; runAll (*zz, za, zb);
        const int LL = zz->currentLatency();
        double dd = 0; for (int i = LL + 4096; i < n; ++i) dd = std::max (dd, (double) std::abs (za[(size_t) i] - s[(size_t) (i - LL)]));
        check ("Turbulencia Directo a 0: solo el retraso, sin cambio (diferencia maxima)", dd < 1e-4, dd);
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    carga(); chispa(); diapason(); sonrisa(); turbulencia();
    std::printf (fails == 0 ? "TODAS LAS PRUEBAS SUPERADAS\n" : "HAY FALLOS\n");
    return fails;
}
