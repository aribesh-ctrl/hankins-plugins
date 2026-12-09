// Pruebas numericas de Niebla NR, Brisa DS, Techo CP y Cleaner CL
#define HB_NO_PLUGIN_ENTRY 1
#include "PluginShell.h"
#include "Dynamics.h"
#include "VintageEQ.h"
#include "ArInterp.h"

namespace nb {
#include "../Plugins/Niebla/Niebla.cpp"
}
namespace br {
#include "../Plugins/Brisa/Brisa.cpp"
}
namespace tc {
#include "../Plugins/Techo/Techo.cpp"
}
namespace cl {
#include "../Plugins/Cleaner/Cleaner.cpp"
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new nb::NieblaProcessor(); }

namespace rt
{
constexpr double fs = 48000.0;
constexpr double twoPi = 2 * juce::MathConstants<double>::pi;

static void setP (hs::PluginBase& p, const juce::String& id, float v)
{
    auto* x = p.apvts.getParameter (id);
    x->setValueNotifyingHost (x->convertTo0to1 (v));
}

static void runAll (hs::PluginBase& p, std::vector<float>& l, std::vector<float>& r)
{
    juce::MidiBuffer m;
    const int n = (int) l.size();
    for (int pos = 0; pos < n; pos += 480)
    {
        const int k = std::min (480, n - pos);
        float* ch[2] { l.data() + pos, r.data() + pos };
        juce::AudioBuffer<float> b (ch, 2, k);
        p.processBlock (b, m);
    }
}

static double rms (const std::vector<float>& x, int a, int b)
{
    double e = 0; for (int i = a; i < b; ++i) e += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (e / std::max (1, b - a));
}
static double db (double g) { return 20.0 * std::log10 (g + 1e-20); }

// Amplitud de una frecuencia concreta (correlacion en cuadratura)
static double tone (const std::vector<float>& x, int a, int b, double f)
{
    double c = 0, s = 0;
    for (int i = a; i < b; ++i) { c += x[(size_t) i] * std::cos (twoPi * f * i / fs); s += x[(size_t) i] * std::sin (twoPi * f * i / fs); }
    return 2.0 * std::sqrt (c * c + s * s) / (b - a);
}

template <typename P>
static std::unique_ptr<P> make()
{
    auto p = std::make_unique<P>();
    p->setPlayConfigDetails (2, 2, fs, 480);
    p->prepareToPlay (fs, 480);
    return p;
}

// ---------------------------------------------------------------------------
static void niebla()
{
    juce::Random rng (7);
    const int n = (int) (6 * fs), split = (int) (3 * fs);
    std::vector<float> nz (n), l, r;
    for (auto& x : nz) x = 0.0173f * (rng.nextFloat() * 2 - 1);   // ~ -40 dBFS RMS
    auto sig = nz;
    for (int i = split; i < n; ++i) sig[(size_t) i] += (float) (0.25 * std::sin (twoPi * 1000.0 * i / fs));

    {   // Adaptativo
        auto p = make<nb::NieblaProcessor>();
        setP (*p, "nr_reduction", 20); setP (*p, "nr_adaptive", 1);
        l = sig; r = sig; runAll (*p, l, r);
        const int L = p->getLatencySamples();
        const double red = db (rms (sig, (int) (1.5 * fs), split - 4096)) - db (rms (l, (int) (1.5 * fs) + L, split - 4096 + L));
        check ("Niebla adaptativo: baja el ruido de fondo al menos 12 dB", red >= 12.0, red);
        const double t = db (tone (l, split + L + (int) fs, n, 1000.0) / 0.25);
        check ("Niebla adaptativo: el tono util queda a menos de 1 dB", std::abs (t) < 1.0, t);
    }
    {   // Una nota sostenida no se confunde con ruido
        auto p = make<nb::NieblaProcessor>();
        setP (*p, "nr_reduction", 20); setP (*p, "nr_adaptive", 1);
        std::vector<float> s2 (nz);
        for (int i = 0; i < n; ++i) s2[(size_t) i] += (float) (0.1 * std::sin (twoPi * 440.0 * i / fs));
        l = s2; r = s2; runAll (*p, l, r);
        const double t = db (tone (l, (int) (4 * fs), n, 440.0) / 0.1);
        check ("Niebla adaptativo: una nota sostenida 6 s no se borra (< 1 dB)", std::abs (t) < 1.0, t);
    }
    {   // Huella aprendida
        auto p = make<nb::NieblaProcessor>();
        setP (*p, "nr_adaptive", 0); setP (*p, "nr_reduction", 20); setP (*p, "nr_learn", 1);
        std::vector<float> a (nz.begin(), nz.begin() + (int) fs), b = a;
        runAll (*p, a, b);
        setP (*p, "nr_learn", 0);
        l = sig; r = sig; runAll (*p, l, r);
        const int L = p->getLatencySamples();
        const double red = db (rms (sig, (int) (0.5 * fs), split - 4096)) - db (rms (l, (int) (0.5 * fs) + L, split - 4096 + L));
        check ("Niebla con huella aprendida: baja el ruido al menos 12 dB", red >= 12.0, red);
        const double t = db (tone (l, split + L + (int) fs, n, 1000.0) / 0.25);
        check ("Niebla con huella aprendida: tono util a menos de 1 dB", std::abs (t) < 1.0, t);
    }
    {   // Zumbido
        auto p = make<nb::NieblaProcessor>();
        setP (*p, "nr_hum", 1); setP (*p, "nr_hum_harm", 6); setP (*p, "nr_hum_depth", 30);
        const int m = (int) (3 * fs);
        std::vector<float> s (m);
        for (int i = 0; i < m; ++i) s[(size_t) i] = (float) (0.1 * std::sin (twoPi * 50 * i / fs) + 0.05 * std::sin (twoPi * 150 * i / fs) + 0.1 * std::sin (twoPi * 1000 * i / fs));
        l = s; r = s; runAll (*p, l, r);
        const int a = (int) fs, b = m;
        const double h1 = db (tone (l, a, b, 50) / 0.1), h3 = db (tone (l, a, b, 150) / 0.05), k = db (tone (l, a, b, 1000) / 0.1);
        check ("Niebla zumbido 50 Hz: la fundamental baja al menos 20 dB", h1 <= -20.0, h1);
        check ("Niebla zumbido 50 Hz: el 3.er armonico baja al menos 20 dB", h3 <= -20.0, h3);
        check ("Niebla zumbido: 1 kHz queda a menos de 0,5 dB", std::abs (k) < 0.5, k);
    }
}

// ---------------------------------------------------------------------------
static void brisa()
{
    const int n = (int) (3 * fs);
    std::vector<float> s (n);
    auto burst = [] (int i) { return (i % (int) (0.5 * fs)) < (int) (0.25 * fs); };
    for (int i = 0; i < n; ++i)
        s[(size_t) i] = (float) (0.25 * std::sin (twoPi * 300 * i / fs) + (burst (i) ? 0.25 * std::sin (twoPi * 7000 * i / fs) : 0.0));
    const char* names[] = { "Banda", "Banda ancha", "Espectral" };
    for (int mode = 0; mode < 3; ++mode)
        for (int rel = 0; rel < 2; ++rel)
        {
            auto p = make<br::BrisaProcessor>();
            setP (*p, "ds_mode", (float) mode); setP (*p, "ds_freq", 5000); setP (*p, "ds_range", 12);
            setP (*p, "ds_relative", (float) rel); setP (*p, "ds_threshold", rel ? -20.0f : -30.0f);
            auto l = s, r = s; runAll (*p, l, r);
            const int L = p->getLatencySamples();
            const int a = (int) (1.0 * fs) + L + 2400, b = (int) (1.25 * fs) + L - 2400;   // dentro de una rafaga
            const double red = -db (tone (l, a, b, 7000) / 0.25);
            const double low = db (tone (l, (int) (1.25 * fs) + L + 4800, (int) (1.5 * fs) + L - 2400, 300) / 0.25);   // fuera de rafaga (tras 100 ms)
            juce::String nm = juce::String ("Brisa ") + names[mode] + (rel ? " (relativo)" : " (absoluto)");
            check ((nm + ": la sibilancia baja al menos 6 dB").toRawUTF8(), red >= 6.0, red);
            check ((nm + ": sin sibilancia, la voz queda intacta (< 0,3 dB)").toRawUTF8(), std::abs (low) < 0.3, low);
            if (mode == 0)
            {
                const double lowIn = db (tone (l, a, b, 300) / 0.25);
                check ((nm + ": durante la 's' el cuerpo no se toca (< 0,5 dB)").toRawUTF8(), std::abs (lowIn) < 0.5, lowIn);
            }
        }
}

// ---------------------------------------------------------------------------
static void techo()
{
    const int n = (int) (2 * fs);
    std::vector<float> clean (n);
    for (int i = 0; i < n; ++i)
        clean[(size_t) i] = (float) (0.8 * std::sin (twoPi * 220 * i / fs) + 0.2 * std::sin (twoPi * 660 * i / fs + 0.5) + 0.05 * std::sin (twoPi * 1870 * i / fs));
    struct Case { float clipAt; double need; const char* name; };
    for (auto cs : { Case { 0.75f, -10.0, "recorte moderado (2,6 dB)" }, Case { 0.5f, -3.0, "recorte extremo (6,4 dB)" } })
        for (int aut = 0; aut < 2; ++aut)
        {
            std::vector<float> clip (n);
            for (int i = 0; i < n; ++i) clip[(size_t) i] = juce::jlimit (-cs.clipAt, cs.clipAt, clean[(size_t) i]);
            auto p = make<tc::TechoProcessor>();
            if (aut) setP (*p, "cp_auto", 1); else setP (*p, "cp_threshold", (float) db (cs.clipAt));
            setP (*p, "cp_soft", 0); setP (*p, "cp_max", 12);
            auto l = clip, r = clip; runAll (*p, l, r);
            const int L = p->getLatencySamples();
            double eIn = 0, eOut = 0;
            for (int i = (int) fs; i < n; ++i)
            {
                eIn += std::pow (clip[(size_t) (i - L)] - clean[(size_t) (i - L)], 2);
                eOut += std::pow (l[(size_t) i] - clean[(size_t) (i - L)], 2);
            }
            const double gain = db (std::sqrt (eOut / eIn));
            juce::String nm = juce::String ("Techo ") + (aut ? "automatico, " : "manual, ") + cs.name + ": baja el error al menos " + juce::String ((int) -cs.need) + " dB";
            check (nm.toRawUTF8(), gain <= cs.need, gain);
        }
    {   // Sin recorte no toca nada aunque este en automatico
        auto p = make<tc::TechoProcessor>(); setP (*p, "cp_auto", 1);
        std::vector<float> s (n);
        for (int i = 0; i < n; ++i) s[(size_t) i] = (float) (0.5 * std::sin (twoPi * 220 * i / fs) * (0.6 + 0.4 * std::sin (twoPi * 0.7 * i / fs)));
        auto l = s, r = s; runAll (*p, l, r);
        const int L = p->getLatencySamples();
        double e = 0; for (int i = L; i < n; ++i) e = std::max (e, (double) std::abs (l[(size_t) i] - s[(size_t) (i - L)]));
        check ("Techo automatico sobre audio sin recorte: no cambia nada", e < 1e-6, e);
    }
}

// ---------------------------------------------------------------------------
static double voiceAt (int i) { double v = 0; for (int h = 1; h <= 6; ++h) v += std::sin (twoPi * 220 * h * i / fs) / h; return 0.18 * v; }

static void cleaner()
{
    const int n = (int) (4 * fs);
    {   // Clicks
        std::vector<float> clean (n), s (n);
        int inserted = 0;
        for (int i = 0; i < n; ++i) clean[(size_t) i] = (float) voiceAt (i);
        s = clean;
        for (int i = (int) (0.2 * fs); i < n - 100; i += (int) (0.1 * fs)) { s[(size_t) i] += 0.25f; s[(size_t) i + 1] -= 0.2f; ++inserted; }
        auto p = make<cl::CleanerProcessor>(); setP (*p, "cl_clicks", 60);
        auto l = s, r = s; runAll (*p, l, r);
        const int L = p->getLatencySamples();
        double eIn = 0, eOut = 0;
        for (int i = (int) (0.5 * fs); i < n; ++i) { eIn += std::pow (s[(size_t) (i - L)] - clean[(size_t) (i - L)], 2); eOut += std::pow (l[(size_t) i] - clean[(size_t) (i - L)], 2); }
        const double g = db (std::sqrt (eOut / eIn));
        check ("Cleaner clicks: el error de los clicks baja al menos 12 dB", g <= -12.0, g);
        const double share = (double) p->clicksFixed.load() / inserted;
        check ("Cleaner clicks: detecta mas del 90 % y no inventa (proporcion)", share > 0.9 && share < 1.2, share);
        // la voz sola no dispara clicks
        auto q = make<cl::CleanerProcessor>(); setP (*q, "cl_clicks", 60);
        auto a = clean, b = clean; runAll (*q, a, b);
        check ("Cleaner clicks: sobre voz limpia no detecta ninguno", q->clicksFixed.load() == 0, q->clicksFixed.load());
    }
    {   // Respiraciones: 0,5 s de voz y 0,3 s de aire, repetido
        juce::Random rng (3);
        std::vector<float> s (n);
        std::vector<uint8_t> isBreath (n);
        juce::IIRFilter hp; hp.setCoefficients (juce::IIRCoefficients::makeHighPass (fs, 1500.0));
        const int cyc = (int) (0.8 * fs);
        for (int i = 0; i < n; ++i)
        {
            const bool b = (i % cyc) >= (int) (0.5 * fs);
            const float air = hp.processSingleSampleRaw (rng.nextFloat() * 2 - 1);
            s[(size_t) i] = b ? 0.03f * air : (float) voiceAt (i);
            isBreath[(size_t) i] = b;
        }
        auto p = make<cl::CleanerProcessor>(); setP (*p, "cl_breath", 15); setP (*p, "cl_breath_sens", 50);
        auto l = s, r = s; runAll (*p, l, r);
        const int L = p->getLatencySamples();
        double eb0 = 0, eb1 = 0, ev0 = 0, ev1 = 0;
        for (int i = cyc; i < n - L; ++i)
        {
            const int ph = i % cyc;
            const bool inner = isBreath[(size_t) i] ? (ph > (int) (0.55 * fs) && ph < (int) (0.75 * fs)) : (ph > (int) (0.05 * fs) && ph < (int) (0.45 * fs));
            if (! inner) continue;
            const double x = s[(size_t) i], y = l[(size_t) (i + L)];
            if (isBreath[(size_t) i]) { eb0 += x * x; eb1 += y * y; } else { ev0 += x * x; ev1 += y * y; }
        }
        const double rb = 10 * std::log10 (eb0 / eb1), rv = 10 * std::log10 (ev1 / ev0);
        check ("Cleaner respiraciones: bajan al menos 10 dB (pedidos 15)", rb >= 10.0, rb);
        check ("Cleaner respiraciones: la voz queda a menos de 0,5 dB", std::abs (rv) < 0.5, rv);
    }
    {   // Pops: golpe de 45 Hz sobre la voz cada 0,7 s
        std::vector<float> s (n);
        std::vector<uint8_t> inPop (n);
        for (int i = 0; i < n; ++i)
        {
            const int k = i % (int) (0.7 * fs);
            const double t = k / fs;
            const bool pop = t < 0.06;
            s[(size_t) i] = (float) (voiceAt (i) * 0.5 + (pop ? 0.7 * std::sin (twoPi * 45 * t) * std::exp (-t / 0.02) : 0.0));
            inPop[(size_t) i] = pop && t > 0.004 && t < 0.04;
        }
        auto p = make<cl::CleanerProcessor>(); setP (*p, "cl_pops", 60);
        auto l = s, r = s; runAll (*p, l, r);
        const int L = p->getLatencySamples();
        // energia de graves (< 120 Hz) dentro y fuera del golpe
        juce::IIRFilter a, b; a.setCoefficients (juce::IIRCoefficients::makeLowPass (fs, 120)); b.setCoefficients (juce::IIRCoefficients::makeLowPass (fs, 120));
        double ein = 0, eout = 0, vIn = 0, vOut = 0;
        for (int i = (int) fs; i < n - L; ++i)
        {
            const double x = a.processSingleSampleRaw (s[(size_t) i]), y = b.processSingleSampleRaw (l[(size_t) (i + L)]);
            if (inPop[(size_t) i]) { ein += x * x; eout += y * y; }
            const int k = i % (int) (0.7 * fs);
            if (k > (int) (0.2 * fs)) { vIn += (double) s[(size_t) i] * s[(size_t) i]; vOut += (double) l[(size_t) (i + L)] * l[(size_t) (i + L)]; }
        }
        const double pr = 10 * std::log10 (ein / eout), vr = 10 * std::log10 (vOut / vIn);
        check ("Cleaner pops: los graves del golpe bajan al menos 6 dB", pr >= 6.0, pr);
        check ("Cleaner pops: la voz entre golpes queda a menos de 0,3 dB", std::abs (vr) < 0.3, vr);
    }
}
} // namespace rt

static void runPluginTests()
{
    rt::niebla();
    rt::brisa();
    rt::techo();
    rt::cleaner();
}
