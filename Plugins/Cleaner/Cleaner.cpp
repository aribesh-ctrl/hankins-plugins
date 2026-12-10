// ============================================================================
//  Loud&Clear, by Hankins Studio (antes Cavok)
//  Limpieza de voz (referencias: iZotope RX Breath Control, Mouth De-click y
//  De-plosive; Waves DeBreath):
//   - Respiraciones: las detecta por nivel (muy por debajo de la voz) y por
//     caracter (ruido de aire, sin tono) y las baja lo que se le diga.
//   - Clicks de boca: transitorios muy cortos y agudos; se rehacen esas pocas
//     muestras a partir de las de alrededor.
//   - Pops (golpes de "p" y "b" en el microfono): rafagas de graves repentinas
//     que se quitan solo durante el golpe.
//   - Latencia fija de 1024 muestras (para ver venir lo que hay que tocar).
// ============================================================================

#include "SmartParam.h"
#include "PluginShell.h"
#include "Dynamics.h"
#include "VintageEQ.h"
#include "ArInterp.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;

namespace ids
{
    static const juce::String breath { "cl_breath" }, breathSens { "cl_breath_sens" }, clicks { "cl_clicks" }, pops { "cl_pops" }, listen { "cl_listen" };
}
static const juce::Colour kAccent = theme::bandColour (3);
static const juce::Colour kBreath = theme::bandColour (4), kClick = theme::bandColour (0), kPop = theme::bandColour (2);

static juce::AudioProcessorValueTreeState::ParameterLayout cleanerLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dB = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 0.5f ? String (T ("Apagado")) : String (roundToInt (v)) + " %"; });
    auto pct2 = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::breath, 1 }, T ("Respiraciones: reducción"), NormalisableRange<float> (0, 40, 0.01f), 0.0f, dB));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::breathSens, 1 }, T ("Respiraciones: sensibilidad"), NormalisableRange<float> (0, 100, 0.1f), 50.0f, pct2));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::clicks, 1 }, T ("Clicks de boca"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::pops, 1 }, T ("Pops"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::listen, 1 }, T ("Escuchar lo eliminado"), false));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> cleanerPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Reducciones moderadas por defecto: las respiraciones se bajan 6-15 dB en lugar de quitarse
    // (suena natural); clicks y pops mas fuertes en locucion que en canto.
    return {
        P ("Instrumento/Voz cantada", "Voz principal",         { { breath, 6 }, { breathSens, 45 }, { clicks, 40 }, { pops, 45 } }),
        P ("Instrumento/Voz cantada", "Balada íntima",         { { breath, 4 }, { breathSens, 40 }, { clicks, 55 }, { pops, 40 } }),
        P ("Instrumento/Voz cantada", "Rap (sin respiraciones)", { { breath, 18 }, { breathSens, 55 }, { clicks, 45 }, { pops, 50 } }),
        P ("Instrumento/Voz cantada", "Rock (solo pops)",      { { breath, 3 }, { breathSens, 40 }, { clicks, 20 }, { pops, 55 } }),
        P ("Instrumento/Coros", "Coros limpios",               { { breath, 12 }, { breathSens, 55 }, { clicks, 45 }, { pops, 45 } }),
        P ("Instrumento/Coros", "Dobles apilados",             { { breath, 20 }, { breathSens, 60 }, { clicks, 50 }, { pops, 50 } }),
        P ("Instrumento/Coros", "Natural",                     { { breath, 5 }, { breathSens, 45 }, { clicks, 30 }, { pops, 35 } }),
        P ("Instrumento/Locución", "Locución",                 { { breath, 10 }, { breathSens, 55 }, { clicks, 50 }, { pops, 55 } }),
        P ("Instrumento/Locución", "Audiolibro",               { { breath, 12 }, { breathSens, 55 }, { clicks, 65 }, { pops, 55 } }),
        P ("Instrumento/Locución", "Anuncio (muy limpio)",     { { breath, 20 }, { breathSens, 60 }, { clicks, 70 }, { pops, 60 } }),
        P ("Instrumento/Locución", "Diálogo de rodaje",        { { breath, 6 }, { breathSens, 45 }, { clicks, 35 }, { pops, 60 } }),
        P ("Tarea/Completo", "Limpieza ligera",                { { breath, 6 }, { breathSens, 45 }, { clicks, 35 }, { pops, 35 } }),
        P ("Tarea/Completo", "Limpieza a fondo",               { { breath, 15 }, { breathSens, 60 }, { clicks, 60 }, { pops, 60 } }),
        P ("Tarea/Respiraciones", "Bajar un poco (natural)",   { { breath, 6 }, { breathSens, 50 } }),
        P ("Tarea/Respiraciones", "Bajar mucho",               { { breath, 15 }, { breathSens, 55 } }),
        P ("Tarea/Respiraciones", "Quitar del todo",           { { breath, 40 }, { breathSens, 60 } }),
        P ("Tarea/Clicks de boca", "Suave",                    { { clicks, 35 } }),
        P ("Tarea/Clicks de boca", "Medio",                    { { clicks, 55 } }),
        P ("Tarea/Clicks de boca", "Fuerte (boca seca)",       { { clicks, 75 } }),
        P ("Tarea/Pops", "Golpes de p y b",                    { { pops, 55 } }),
        P ("Tarea/Pops", "Micro sin antipop",                  { { pops, 80 } }),
        P ("Tarea/Pops", "Solo los más fuertes",               { { pops, 30 } }),
    };
}

// ============================================================================
class CleanerProcessor : public hs::PluginBase
{
public:
    static constexpr int L = 1024, ringSize = 4096, frame = 256, nFrames = 64;

    CleanerProcessor() : PluginBase (cleanerLayout(), "Cleaner", cleanerPresets(), "Loud&Clear") {}

    int currentLatency() const override { return L; }
    // escucha y cruce de pops cambian con fundido: pasar de la senal directa al cruce (fase distinta) daba un clic
    void requestStructure() override { output.requestStructure ({ bv (ids::listen) ? 1 : 0, v (ids::pops) > 0.5f ? 1 : 0 }); }

    void prepare (double, int, int) override { resetState(); }

    void resetState() override
    {
        for (auto& r : ring) r.fill (0); for (auto& r : orig) r.fill (0);
        pos = 0; frameAcc = 0; frameE = frameHf = 0; voiceDb = -60; breathFrames.fill (0); popFrames.fill (0);
        breathGain = 1; popGain = 0; clickStart = -1; clickLast = -1; bgH = 1e-8;
        pending.clear(); pending.reserve (128); shownClicks.clear(); shownClicks.reserve (128);
        for (auto& f : hfDet) f.reset(); for (auto& f : lfDet) f.reset(); for (auto& f : midDet) f.reset(); for (auto& f : hpDet) f.reset(); for (auto& f : hfFrame) f.reset();
        for (auto& c : lfOut) for (auto& f : c) f.reset();
        for (auto& c : hfOut) for (auto& f : c) f.reset();
        lfFast = lfSlow = midEnv = 0; warm = 0;
        setupFilters();
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        const float red = v (ids::breath), bSens = v (ids::breathSens), cSens = v (ids::clicks), pSens = v (ids::pops);
        const bool listen = output.structure (0) == 1;   // la escucha cambia con fundido (sin clic)
        const bool popsOn = output.structure (1) == 1;
        if (popsOn != lastPopsOn) { for (auto& a : lfOut) for (auto& f : a) f.reset(); for (auto& a : hfOut) for (auto& f : a) f.reset(); lastPopsOn = popsOn; }
        const double gapDb = 24.0 - 0.18 * bSens, hfMin = 0.34 - 0.0022 * bSens;
        const double kClickThr = 15.0 - 0.11 * cSens;
        const double popMargin = 14.0 - 0.1 * pSens;
        const double gSm = 1.0 - std::exp (-1.0 / (0.008 * fs)), pSm = 1.0 - std::exp (-1.0 / (0.004 * fs));
        const int maxClick = (int) (0.0025 * fs);
        const double bgK = 1.0 - std::exp (-1.0 / (0.05 * fs));
        const double lfA = 1.0 - std::exp (-1.0 / (0.004 * fs)), lfR = 1.0 - std::exp (-1.0 / (0.06 * fs)), lfS = 1.0 - std::exp (-1.0 / (0.4 * fs));

        for (int i = 0; i < n; ++i)
        {
            // ---------- Entrada: guardar y analizar ----------
            double mono = 0;
            for (int c = 0; c < nCh; ++c) { const float x = buffer.getSample (c, i); ring[(size_t) c][(size_t) (pos % ringSize)] = x; orig[(size_t) c][(size_t) (pos % ringSize)] = x; mono += x; }
            mono /= nCh;

            // Respiraciones: energia por tramos de 256 muestras
            const double xb = hpDet[1].process (hpDet[0].process (mono));
            const double xh = hfFrame[1].process (hfFrame[0].process (mono));
            frameE += xb * xb; frameHf += xh * xh;
            if (++frameAcc == frame)
            {
                const long fIdx = pos / frame;
                const double db = 10.0 * std::log10 (frameE / frame + 1e-20) + 3.0;
                const double hfr = frameHf / (frameE + 1e-20);
                if (db > voiceDb) voiceDb = db; else voiceDb = std::max (-60.0, voiceDb - 2.5 * frame / fs);
                const bool br = red > 0.01f && db < voiceDb - gapDb && db > -75.0 && hfr > hfMin && voiceDb > -50.0;
                breathFrames[(size_t) (fIdx % nFrames)] = br ? 1 : 0;
                frameE = frameHf = 0; frameAcc = 0;
            }

            // Pops: rafaga de graves repentina y por encima del resto de la voz
            if (pSens > 0.5f)
            {
                const double lf = std::abs (lfDet[1].process (lfDet[0].process (mono)));
                lfFast += (lf > lfFast ? lfA : lfR) * (lf - lfFast);
                lfSlow += lfS * (lf - lfSlow);
                const double md = std::abs (midDet[1].process (midDet[0].process (mono)));
                midEnv += (md > midEnv ? lfA : lfR) * (md - midEnv);
                const double lfDb = dyn::gainToDb (lfFast), midDb = dyn::gainToDb (midEnv), slowDb = dyn::gainToDb (lfSlow);
                const bool pop = lfDb > -42.0 && lfDb > midDb + popMargin && lfDb > slowDb + 4.0;
                if (pop) popFrames[(size_t) ((pos / frame) % nFrames)] = 1;
                if ((pos % frame) == 0) popFrames[(size_t) ((pos / frame) % nFrames)] = pop ? 1 : 0;
            }

            // Clicks de boca: picos muy agudos y muy cortos sobre el fondo agudo
            if (cSens > 0.5f)
            {
                const double h = hfDet[1].process (hfDet[0].process (mono));
                const double thr = kClickThr * std::sqrt (bgH);
                const bool hit = warm > (long) (0.05 * fs) && std::abs (h) > thr && std::abs (h) > 2e-4;
                ++warm;
                if (! hit) bgH += bgK * (h * h - bgH);
                if (hit)
                {
                    if (clickStart < 0 || pos - clickLast > 16) { flushClick (maxClick); clickStart = pos; }
                    clickLast = pos;
                }
                else if (clickStart >= 0 && pos - clickLast > 16) flushClick (maxClick);
            }
            // Reparar los clicks cuando ya hay contexto suficiente despues
            for (size_t k = 0; k < pending.size();)
                if (pos >= pending[k].second + ctx + 1) { repair (pending[k].first, pending[k].second, nCh); pending.erase (pending.begin() + (long) k); } else ++k;

            // ---------- Salida (retrasada L muestras) ----------
            const long o = pos - L;
            float bTarget = 1.0f, pTarget = 0.0f;
            if (o >= 0)
            {
                const long f = o / frame;
                auto bf = [&] (long q) { return q >= 0 && breathFrames[(size_t) (q % nFrames)] != 0; };
                const bool isBreath = bf (f) && (bf (f - 1) || bf (f + 1));
                bTarget = isBreath ? (float) dyn::dbToGain (-red) : 1.0f;
                bool isPop = false;
                for (long q = f - 1; q <= f + 2; ++q) isPop |= q >= 0 && popFrames[(size_t) (q % nFrames)] != 0;
                pTarget = isPop ? (float) juce::jlimit (0.0, 0.95, 0.6 + 0.0035 * pSens) : 0.0f;
                if (isBreath) markBreath = true;
                if (isPop) markPop = true;
            }
            breathGain += (float) gSm * (bTarget - breathGain);
            popGain += (float) pSm * (pTarget - popGain);
            if (bTarget == 1.0f && std::abs (breathGain - 1.0f) < 1e-6f) breathGain = 1.0f;
            if (pTarget == 0.0f && popGain < 1e-6f) popGain = 0.0f;

            float peak = 0;
            for (int c = 0; c < nCh; ++c)
            {
                const size_t idx = (size_t) (((o % ringSize) + ringSize) % ringSize);
                const float x = o >= 0 ? ring[(size_t) c][idx] : 0.0f, xo = o >= 0 ? orig[(size_t) c][idx] : 0.0f;
                double yx = x;
                if (popsOn)   // cruce Linkwitz-Riley: graves + agudos = paso todo (sin huecos de fase)
                {
                    const double lowB = lfOut[(size_t) c][1].process (lfOut[(size_t) c][0].process (x));
                    const double highB = hfOut[(size_t) c][1].process (hfOut[(size_t) c][0].process (x));
                    yx = highB + (1.0 - popGain) * lowB;
                }
                const float y = (float) (yx * breathGain);
                const float outS = listen ? xo - y : y;
                buffer.setSample (c, i, outS);
                peak = std::max (peak, std::abs (xo));
            }
            accPeak = std::max (accPeak, peak);
            if (++accN >= hop())
            {
                lane.push ({ accPeak, markBreath ? 1.0f - breathGainMin : 0.0f, markClick ? 1.0f : 0.0f, markPop ? 1.0f : 0.0f });
                accPeak = 0; accN = 0; markBreath = markPop = markClick = false; breathGainMin = 1.0f;
            }
            breathGainMin = std::min (breathGainMin, breathGain);
            // los clicks se marcan cuando su posicion sale por la salida
            while (! shownClicks.empty() && shownClicks.front() <= o) { markClick = true; shownClicks.erase (shownClicks.begin()); }
            ++pos;
        }
    }

    struct Col { float peak = 0, breath = 0, click = 0, pop = 0; };
    hs::ScopeRing<Col, 420> lane;
    std::atomic<int> clicksFixed { 0 };
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Loud&Clear"; }

private:
    static constexpr int ctx = 96;
    int hop() const { return juce::jmax (32, (int) (fs * 0.008)); }

    void setupFilters()
    {
        for (auto& f : hpDet) f.highPass (90.0, fs);
        for (auto& f : hfFrame) f.highPass (2500.0, fs);
        for (auto& f : hfDet) f.highPass (3500.0, fs);
        for (auto& f : lfDet) f.lowPass (140.0, fs);
        for (auto& f : midDet) f.highPass (300.0, fs);
        for (auto& c : lfOut) for (auto& f : c) f.lowPass (150.0, fs);
        for (auto& c : hfOut) for (auto& f : c) f.highPass (150.0, fs);
    }

    void flushClick (int maxClick)
    {
        if (clickStart >= 0)
        {
            const long s = clickStart - 3, e = clickLast + 3;
            if (e - s + 1 <= maxClick + 12 && pending.size() < 64) { pending.push_back ({ s, e }); shownClicks.push_back (s); ++clicksFixed; }
        }
        clickStart = -1;
    }

    // Rehace el tramo [s, e] con interpolacion autorregresiva
    void repair (long s, long e, int nCh)
    {
        if (s < pos - L || s - ctx < pos - ringSize + 8) return;   // ya ha salido por la salida
        for (int c = 0; c < nCh; ++c)
        {
            auto& rg = ring[(size_t) c];
            auto idx = [] (long i) { return (size_t) (((i % ringSize) + ringSize) % ringSize); };
            arint::fill (s, e, 16, ctx, [&] (long i) { return (double) rg[idx (i)]; }, [&] (long i, double v) { rg[idx (i)] = (float) v; });
        }
    }

    std::array<std::array<float, ringSize>, 2> ring {}, orig {};
    long pos = 0;
    int frameAcc = 0;
    double frameE = 0, frameHf = 0, voiceDb = -60, bgH = 1e-8, lfFast = 0, lfSlow = 0, midEnv = 0;
    std::array<uint8_t, nFrames> breathFrames {}, popFrames {};
    std::array<dyn::Biquad, 2> hfDet, lfDet, midDet, hpDet, hfFrame;
    std::array<std::array<dyn::Biquad, 2>, 2> lfOut, hfOut;
    bool lastPopsOn = false;
    float breathGain = 1, popGain = 0, accPeak = 0, breathGainMin = 1;
    int accN = 0;
    bool markBreath = false, markPop = false, markClick = false;
    long clickStart = -1, clickLast = -1, warm = 0;
    std::vector<std::pair<long, long>> pending;
    std::vector<long> shownClicks;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CleanerProcessor)
};

// ============================================================================
class CleanerDisplay : public juce::Component, private juce::Timer
{
public:
    explicit CleanerDisplay (CleanerProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); }
    ~CleanerDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("FORMA DE ONDA · LO QUE SE DETECTA"), title, juce::Justification::centredLeft);
        {
            auto lg = title.withTrimmedRight (10);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (kClick.withAlpha (0.9f)); g.drawText (T ("■ ZONAS QUE SE LIMPIAN"), lg.removeFromRight (190), juce::Justification::centredRight);
        }
        a.removeFromTop (6);
        auto plot = a.withTrimmedBottom (4);
        const float mid = plot.getCentreY(), hh = plot.getHeight() * 0.5f - 4;
        auto yv = [&] (float lin) { // escala en dB para que se vean las respiraciones
            const float db = (float) dyn::gainToDb (lin);
            return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * hh; };
        g.setColour (theme::paper.withAlpha (0.07f)); g.drawHorizontalLine ((int) mid, plot.getX(), plot.getRight());
        const int N = 420;
        const float dx = plot.getWidth() / (float) N;
        // 1) zonas detectadas: una franja roja suave, con los bordes difuminados
        std::array<float, N> act {};
        for (int i = 0; i < N; ++i)
        {
            const auto& c = proc.lane.ago (N - 1 - i);
            act[(size_t) i] = juce::jmax (c.breath > 0.001f ? 0.6f + 0.4f * c.breath : 0.0f, c.click > 0.5f ? 1.0f : 0.0f, c.pop > 0.5f ? 1.0f : 0.0f);
        }
        for (int i = 0; i < N; ++i)
        {
            float v = 0;   // suavizado a lo largo del tiempo (+-3 columnas)
            for (int k = -3; k <= 3; ++k) { const int j = juce::jlimit (0, N - 1, i + k); v = std::max (v, act[(size_t) j] * (1.0f - std::abs (k) * 0.22f)); }
            if (v > 0.01f)   // columnas en pixeles enteros, sin solapes: una franja continua, sin rayas
            {
                const int x0 = juce::roundToInt (plot.getX() + i * dx), x1 = juce::roundToInt (plot.getX() + (i + 1) * dx);
                g.setColour (kClick.withAlpha (0.22f * juce::jmin (1.0f, v)));
                g.fillRect (x0, (int) plot.getY(), juce::jmax (1, x1 - x0), (int) plot.getHeight());
            }
        }
        // 2) forma de onda, como siempre
        juce::Path wave;
        for (int i = 0; i < N; ++i)
        {
            const float px = plot.getX() + i * dx, hgt = yv (proc.lane.ago (N - 1 - i).peak);
            if (i == 0) wave.startNewSubPath (px, mid - hgt); else wave.lineTo (px, mid - hgt);
        }
        for (int i = N - 1; i >= 0; --i) wave.lineTo (plot.getX() + i * dx, mid + yv (proc.lane.ago (N - 1 - i).peak));
        wave.closeSubPath();
        g.setColour (theme::paper.withAlpha (0.45f)); g.fillPath (wave);
        g.setColour (theme::paper.withAlpha (0.75f)); g.strokePath (wave, juce::PathStrokeType (1.0f));
        g.setColour (theme::paper.withAlpha (0.85f));
        g.setFont (theme::font (10.0f, 700, 0.12f));
        g.drawText (T ("CLICKS REPARADOS: ") + juce::String (proc.clicksFixed.load()) + T ("   ·   ESCALA EN dB (−60 A 0)"),
                    plot.reduced (8, 4).removeFromTop (16), juce::Justification::centredLeft);
    }

private:
    void timerCallback() override { repaint(); }
    CleanerProcessor& proc;
    juce::Image plane;
};

class CleanerPanel : public vintage::ModePanel
{
public:
    explicit CleanerPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        br = knob (ids::breath, T ("REDUCCIÓN"), kBreath, T ("Cuánto se bajan las respiraciones. 6-10 dB suena natural; quitarlas del todo suena raro"));
        bs = knob (ids::breathSens, T ("SENSIBILIDAD"), kBreath, T ("Más alta: detecta respiraciones más fuertes, pero puede tocar consonantes suaves"));
        ck = knob (ids::clicks, T ("SENSIBILIDAD"), kClick, T ("Detecta los chasquidos de saliva. A 0 está apagado"));
        pp = knob (ids::pops, T ("SENSIBILIDAD"), kPop, T ("Quita los golpes de aire de la p y la b solo mientras duran. A 0 está apagado"));
        lis = toggle (ids::listen, T ("ESCUCHAR LO ELIMINADO"), theme::fg(), T ("Si oyes palabras aquí, estás quitando de más"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("RESPIRACIONES"), kBreath);
        ui::paintGroup (g, g2, T ("CLICKS DE BOCA"), kClick);
        ui::paintGroup (g, g3, T ("POPS"), kPop);
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        auto bottom = p.removeFromBottom (40);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.46f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.27f)); p.removeFromLeft (12); g3 = p;
        { auto r = g1.reduced (10, 14).withTrimmedTop (10); const int w = r.getWidth() / 2; place (r.removeFromLeft (w), br); place (r, bs); }
        { auto r = g2.reduced (10, 14).withTrimmedTop (10); place (r, ck); }
        { auto r = g3.reduced (10, 14).withTrimmedTop (10); place (r, pp); }
        lis->button.setBounds (bottom.withSizeKeepingCentre (260, 30));
    }
private:
    Knob* br {}, * bs {}, * ck {}, * pp {}; Toggle* lis {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* CleanerProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "CAVOK",
        [this] { return T ("LATENCIA ") + heq::theme::num (1000.0 * L / fs, 1) + " ms"; },
        std::make_unique<CleanerDisplay> (*this), std::make_unique<CleanerPanel> (apvts), 1000, 680, 280);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CleanerProcessor(); }
#endif
