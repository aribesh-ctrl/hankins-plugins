// ============================================================================
//  Brissa, by Hankins Studio
//  De-esser (referencias: FabFilter Pro-DS, Waves Sibilance/DeEsser,
//  Oeksound Soothe en modo espectral):
//   - Banda: baja solo las frecuencias altas (corte de fase lineal por suma
//     complementaria), el cuerpo de la voz queda intacto.
//   - Banda ancha: baja toda la senal durante la "s" (mas natural en voces
//     muy sibilantes o en buses).
//   - Espectral: actua solo sobre las componentes que sobresalen dentro de la
//     zona de sibilancia (el mas transparente; 21 ms de latencia).
//   - Umbral absoluto o relativo (sibilancia respecto al nivel total: no
//     depende de lo fuerte que cante).
// ============================================================================

#include "SmartParam.h"
#include "PluginShell.h"
#include "Spectral.h"
#include "Dynamics.h"
#include "VintageEQ.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;

namespace ids
{
    static const juce::String mode { "ds_mode" }, freq { "ds_freq" }, threshold { "ds_threshold" }, range { "ds_range" },
        relative { "ds_relative" }, listen { "ds_listen" }, link { "ds_link" };
}
static const juce::Colour kAccent = theme::bandColour (5);

static juce::AudioProcessorValueTreeState::ParameterLayout brisaLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dB = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, T ("Modo"), StringArray { "Banda", "Banda ancha", "Espectral" }, 0));
    NormalisableRange<float> fr (2000.0f, 12000.0f, 1.0f); fr.setSkewForCentre (5500.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::freq, 1 }, T ("Frecuencia"), fr, 6000.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v / 1000.0f, 1) + " kHz"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::threshold, 1 }, T ("Umbral"), NormalisableRange<float> (-60, 0, 0.01f), 0.0f, dB));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::range, 1 }, T ("Rango"), NormalisableRange<float> (0, 24, 0.01f), 10.0f, dB));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::relative, 1 }, T ("Umbral relativo"), false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::listen, 1 }, T ("Escuchar la sibilancia"), false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::link, 1 }, T ("Enlace estéreo"), true));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> brisaPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Umbrales relativos: nivel de la zona de "s" respecto al nivel total.
    // Sibilancia: 3-6 kHz en voces de hombre y 5-8 kHz en voces de mujer (Apple, DeEsser 2);
    // en general entre 4 y 10 kHz (Softube). Platos asperos en 6-10 kHz.
    return {
        P ("Instrumento/Voz", "Voz masculina",            { { mode, 0 }, { freq, 5000 }, { relative, 1 }, { threshold, -16 }, { range, 8 } }),
        P ("Instrumento/Voz", "Voz femenina",             { { mode, 0 }, { freq, 7000 }, { relative, 1 }, { threshold, -16 }, { range, 8 } }),
        P ("Instrumento/Voz", "Voz muy sibilante",        { { mode, 2 }, { freq, 5500 }, { relative, 1 }, { threshold, -20 }, { range, 12 } }),
        P ("Instrumento/Voz", "Voz susurrada / íntima",   { { mode, 2 }, { freq, 6500 }, { relative, 1 }, { threshold, -14 }, { range, 6 } }),
        P ("Instrumento/Coros", "Coros",                  { { mode, 1 }, { freq, 6000 }, { relative, 1 }, { threshold, -18 }, { range, 6 } }),
        P ("Instrumento/Coros", "Dobles apilados",        { { mode, 2 }, { freq, 6500 }, { relative, 1 }, { threshold, -20 }, { range, 10 } }),
        P ("Instrumento/Coros", "Coros femeninos",        { { mode, 0 }, { freq, 7500 }, { relative, 1 }, { threshold, -17 }, { range, 7 } }),
        P ("Instrumento/Overheads", "Platos ásperos",     { { mode, 0 }, { freq, 8000 }, { relative, 1 }, { threshold, -12 }, { range, 6 } }),
        P ("Instrumento/Overheads", "Charles que pica",   { { mode, 0 }, { freq, 9000 }, { relative, 1 }, { threshold, -14 }, { range, 6 } }),
        P ("Instrumento/Overheads", "Platos (espectral)", { { mode, 2 }, { freq, 7000 }, { relative, 1 }, { threshold, -14 }, { range, 5 } }),
        P ("Instrumento/Guitarra acústica", "Roce de cuerdas", { { mode, 2 }, { freq, 4500 }, { relative, 1 }, { threshold, -18 }, { range, 6 } }),
        P ("Instrumento/Guitarra acústica", "Púa brillante", { { mode, 0 }, { freq, 6000 }, { relative, 1 }, { threshold, -16 }, { range, 5 } }),
        P ("Instrumento/Guitarra acústica", "Rasgueo duro",  { { mode, 1 }, { freq, 5000 }, { relative, 1 }, { threshold, -16 }, { range, 4 } }),
        P ("Instrumento/Metales", "Trompeta estridente", { { mode, 0 }, { freq, 3500 }, { relative, 1 }, { threshold, -16 }, { range, 5 } }),
        P ("Instrumento/Metales", "Saxo con aire",       { { mode, 2 }, { freq, 5000 }, { relative, 1 }, { threshold, -18 }, { range, 6 } }),
        P ("Instrumento/Metales", "Sección",             { { mode, 1 }, { freq, 4000 }, { relative, 1 }, { threshold, -16 }, { range, 4 } }),
        P ("Instrumento/Cuerdas", "Arco rasposo",        { { mode, 2 }, { freq, 4000 }, { relative, 1 }, { threshold, -18 }, { range, 5 } }),
        P ("Instrumento/Cuerdas", "Violín agudo",        { { mode, 0 }, { freq, 5500 }, { relative, 1 }, { threshold, -16 }, { range, 5 } }),
        P ("Instrumento/Cuerdas", "Sección (suave)",     { { mode, 1 }, { freq, 4500 }, { relative, 1 }, { threshold, -15 }, { range, 3 } }),
        P ("Tarea/Podcast y locución", "Locución",         { { mode, 1 }, { freq, 5500 }, { relative, 1 }, { threshold, -18 }, { range, 6 } }),
        P ("Tarea/Podcast y locución", "Voz de hombre (radio)", { { mode, 0 }, { freq, 4500 }, { relative, 1 }, { threshold, -17 }, { range, 7 } }),
        P ("Tarea/Podcast y locución", "Voz de mujer (radio)",  { { mode, 0 }, { freq, 6500 }, { relative, 1 }, { threshold, -17 }, { range, 7 } }),
        P ("Tarea/Diálogo de cine", "Diálogo",             { { mode, 0 }, { freq, 5000 }, { relative, 1 }, { threshold, -17 }, { range, 6 } }),
        P ("Tarea/Diálogo de cine", "Doblaje",             { { mode, 2 }, { freq, 6000 }, { relative, 1 }, { threshold, -18 }, { range, 8 } }),
        P ("Tarea/Mezcla y máster", "Bus de voces",        { { mode, 0 }, { freq, 6500 }, { relative, 1 }, { threshold, -15 }, { range, 4 } }),
        P ("Tarea/Mezcla y máster", "Máster suave",        { { mode, 2 }, { freq, 7000 }, { relative, 1 }, { threshold, -14 }, { range, 3 } }),
        P ("Tarea/Mezcla y máster", "Máster con platos duros", { { mode, 2 }, { freq, 8500 }, { relative, 1 }, { threshold, -14 }, { range, 3 } }),
    };
}

// ============================================================================
class BrisaProcessor : public hs::PluginBase
{
public:
    BrisaProcessor() : PluginBase (brisaLayout(), "Brisa", brisaPresets(), "Brissa") {}

    // Directo: el modo Espectral (con latencia) pasa a Banda ancha
    int modeIndex() const { const int m = iv (ids::mode); return (m == 2 && bv (hs::cid::live)) ? 1 : m; }
    bool supportsLive() const override { return true; }
    int currentLatency() const override { return output.structure (0) == 2 ? 1024 : 0; }
    // modo y escucha cambian con fundido (5 ms): sin clic
    void requestStructure() override { output.requestStructure ({ modeIndex(), bv (ids::listen) ? 1 : 0 }); }

    void prepare (double sr, int, int nCh) override
    {
        numCh = nCh;
        stft.prepare (10, nCh, [this] (std::complex<float>** b, int c, int n) { spectralFrame (b, c, n); });
        resetState();
        juce::ignoreUnused (sr);
    }

    void resetState() override
    {
        for (auto& ch : chans) { for (auto& f : ch.lp) f.reset(); for (auto& f : ch.hp) f.reset(); for (auto& f : ch.full) f.reset(); ch.env = 0; ch.envFull = 0; ch.gr = 0; }
        stft.reset(); specGr = 0; lastFreq = -1;
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        const int m = output.structure (0);
        const double fc = v (ids::freq);
        if (std::abs (fc - lastFreq) > 0.5)
        {
            for (auto& ch : chans)
            {
                for (auto& f : ch.lp) f.lowPass (fc, fs);
                for (auto& f : ch.hp) f.highPass (fc, fs);
                ch.full[0].highPass (80.0, fs); ch.full[1].lowPass (std::min (16000.0, 0.45 * fs), fs);
            }
            lastFreq = fc;
        }
        if (m == 2)
        {
            stft.process (buffer.getArrayOfWritePointers(), nCh, n);
            if (bv (ids::listen)) {}   // la escucha se resuelve dentro del cuadro espectral
            pushDisplay (specLevel, specGr, n);
            return;
        }

        const double thr = v (ids::threshold), range = v (ids::range);
        const bool rel = bv (ids::relative), listen = output.structure (1) == 1, link = bv (ids::link) && nCh > 1;
        const double att = std::exp (-1.0 / (0.0005 * fs)), rel_ = std::exp (-1.0 / (0.015 * fs)), grRel = std::exp (-1.0 / (0.030 * fs)), grAtt = std::exp (-1.0 / (0.0008 * fs));

        for (int i = 0; i < n; ++i)
        {
            // Detector: nivel de la zona alta (y del total, para el modo relativo)
            double lvl[2] = { -200, -200 }, lvlFull[2] = { -200, -200 }, hi[2] = { 0, 0 }, lo[2] = { 0, 0 };
            for (int c = 0; c < nCh; ++c)
            {
                auto& ch = chans[(size_t) c];
                const double x = buffer.getSample (c, i);
                lo[c] = ch.lp[1].process (ch.lp[0].process (x));      // Linkwitz-Riley de 4.º orden
                hi[c] = x - lo[c];                                    // suma complementaria exacta
                const double sc = ch.hp[1].process (ch.hp[0].process (x));
                const double a = std::abs (sc);
                ch.env = a > ch.env ? att * ch.env + (1 - att) * a : rel_ * ch.env + (1 - rel_) * a;
                const double af = std::abs (ch.full[1].process (ch.full[0].process (x)));
                ch.envFull = af > ch.envFull ? att * ch.envFull + (1 - att) * af : rel_ * ch.envFull + (1 - rel_) * af;
                lvl[c] = dyn::gainToDb (ch.env); lvlFull[c] = dyn::gainToDb (ch.envFull);
            }
            double gr[2] = { 0, 0 };
            for (int c = 0; c < nCh; ++c)
            {
                const double L = rel ? lvl[c] - lvlFull[c] : lvl[c];
                const double over = L - thr;
                gr[c] = juce::jlimit (0.0, range, over > 0 ? over * 0.85 : 0.0);
            }
            if (link) gr[0] = gr[1] = std::max (gr[0], gr[1]);
            for (int c = 0; c < nCh; ++c)
            {
                auto& ch = chans[(size_t) c];
                const double k = gr[c] > ch.gr ? grAtt : grRel;
                ch.gr = k * ch.gr + (1 - k) * gr[c];
                const double g = dyn::dbToGain (-ch.gr);
                double y;
                if (listen) y = hi[c] * g;
                else if (m == 0) y = lo[c] + hi[c] * g;
                else y = (lo[c] + hi[c]) * g;
                buffer.setSample (c, i, (float) y);
            }
            const double showL = rel ? std::max (lvl[0], lvl[nCh > 1 ? 1 : 0]) - std::max (lvlFull[0], lvlFull[nCh > 1 ? 1 : 0]) : std::max (lvl[0], lvl[nCh > 1 ? 1 : 0]);
            accLevel = std::max (accLevel, (float) showL);
            accGr = std::max (accGr, (float) std::max (chans[0].gr, chans[1].gr));
            if (++accCount >= displayHop()) { history.push ({ accLevel, accGr }); accLevel = -120; accGr = 0; accCount = 0; }
        }
    }

    struct Point { float level = -120, gr = 0; };
    hs::ScopeRing<Point, 360> history;
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Brissa"; }

private:
    int displayHop() const { return juce::jmax (64, (int) (fs * 0.012)); }

    void pushDisplay (float level, float gr, int n)
    {
        accLevel = std::max (accLevel, level); accGr = std::max (accGr, gr);
        accCount += n;
        while (accCount >= displayHop()) { history.push ({ accLevel, accGr }); accCount -= displayHop(); accLevel = -120; accGr = 0; }
    }

    // Modo espectral: atenua solo las componentes que sobresalen en la zona alta
    void spectralFrame (std::complex<float>** bins, int nCh, int numBins)
    {
        const double binHz = fs / ((numBins - 1) * 2.0);
        const int k0 = juce::jlimit (1, numBins - 1, (int) (v (ids::freq) / binHz));
        const int kHi = juce::jlimit (k0 + 1, numBins, (int) (16000.0 / binHz));
        const int kLo = juce::jmax (1, (int) (80.0 / binHz));
        const double thr = v (ids::threshold), range = v (ids::range);
        const bool rel = bv (ids::relative), listen = output.structure (1) == 1;
        const double norm = 1.0 / (double) ((numBins - 1) * (numBins - 1)) * 4.0 / 1.5;   // aprox. escala de un seno a 0 dBFS

        double eHi = 0, eAll = 0;
        std::array<float, 513> p {};
        for (int k = kLo; k < kHi; ++k)
        {
            float pk = 0;
            for (int c = 0; c < nCh; ++c) pk += std::norm (bins[c][k]);
            p[(size_t) k] = pk / nCh;
            eAll += p[(size_t) k];
            if (k >= k0) eHi += p[(size_t) k];
        }
        const double LHi = 10.0 * std::log10 (eHi * norm + 1e-20), LAll = 10.0 * std::log10 (eAll * norm + 1e-20);
        const double L = rel ? LHi - LAll : LHi;
        const double target = juce::jlimit (0.0, range, (L - thr) > 0 ? (L - thr) * 0.85 : 0.0);
        specGr = (float) (target > specGr ? target : 0.6 * specGr + 0.4 * target);
        specLevel = (float) L;

        // Media de la zona alta: solo se tocan las componentes por encima de ella
        const double meanHi = eHi / std::max (1, kHi - k0);
        const float gMin = (float) dyn::dbToGain (-specGr);
        for (int k = 0; k < numBins; ++k)
        {
            float g = 1.0f;
            if (k >= k0 && specGr > 0.01f)
            {
                const double prom = p[(size_t) juce::jmin (512, k)] / (meanHi + 1e-20);   // 1 = en la media
                const float w = (float) juce::jlimit (0.0, 1.0, (prom - 0.25) / 1.75);
                const float ramp = (float) juce::jlimit (0.0, 1.0, (k - k0 + 1) / 3.0);
                g = 1.0f - (1.0f - gMin) * w * ramp;
            }
            for (int c = 0; c < nCh; ++c)
                bins[c][k] *= listen ? (k >= k0 ? g : 0.0f) : g;
        }
    }

    struct Chan { std::array<dyn::Biquad, 2> lp, hp, full; double env = 0, envFull = 0, gr = 0; };
    std::array<Chan, 2> chans;
    spec::Stft stft;
    float specGr = 0, specLevel = -120, accLevel = -120, accGr = 0;
    int accCount = 0, numCh = 2;
    double lastFreq = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BrisaProcessor)
};

// ============================================================================
class BrisaDisplay : public juce::Component, private juce::Timer
{
public:
    explicit BrisaDisplay (BrisaProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); }
    ~BrisaDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        const bool rel = proc.bv (ids::relative);
        g.drawText (rel ? T ("SIBILANCIA RESPECTO AL TOTAL · REDUCCIÓN") : T ("NIVEL DE SIBILANCIA · REDUCCIÓN"), title, juce::Justification::centredLeft);
        {
            auto lg = title.withTrimmedRight (40);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (kAccent); g.drawText (T ("■ REDUCCIÓN"), lg.removeFromRight (100), juce::Justification::centredRight);
            g.setColour (theme::paper.withAlpha (0.75f)); g.drawText (T ("— DETECCIÓN"), lg.removeFromRight (100), juce::Justification::centredRight);
            g.setColour (theme::bandColour (0)); g.drawText (T ("— UMBRAL"), lg.removeFromRight (80), juce::Justification::centredRight);
        }
        a.removeFromTop (6);
        // Manga de viento a la izquierda: caida sin eses, tiesa cuando el de-esser trabaja
        auto sock = a.removeFromLeft (juce::jmin (a.getHeight() * 0.85f, a.getWidth() * 0.24f));
        a.removeFromLeft (14);
        paintWindsock (g, sock);
        auto plot = a.withTrimmedRight (40);
        auto top = plot.removeFromTop (plot.getHeight() * 0.62f); plot.removeFromTop (8);
        auto bottom = plot;

        const float lo = rel ? -40.0f : -60.0f, hi = 0.0f;
        auto yl = [&] (float db) { return top.getY() + juce::jlimit (0.0f, 1.0f, (hi - db) / (hi - lo)) * top.getHeight(); };
        auto yg = [&] (float gr) { return bottom.getY() + juce::jlimit (0.0f, 1.0f, gr / 24.0f) * bottom.getHeight(); };

        g.setFont (theme::font (9.5f, 600));
        for (float db = hi; db >= lo; db -= 10.0f)
        {
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawHorizontalLine ((int) yl (db), top.getX(), top.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.drawText (juce::String ((int) db), juce::Rectangle<float> (top.getRight() + 4, yl (db) - 6, 34, 12), juce::Justification::centredLeft);
        }
        for (float gr : { 0.0f, 6.0f, 12.0f, 18.0f, 24.0f })
        {
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawHorizontalLine ((int) yg (gr), bottom.getX(), bottom.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.drawText (gr == 0 ? juce::String ("0") : "-" + juce::String ((int) gr), juce::Rectangle<float> (bottom.getRight() + 4, yg (gr) - 6, 34, 12), juce::Justification::centredLeft);
        }

        const int N = 360;
        const float dx = top.getWidth() / (float) (N - 1);
        juce::Path pl, pg;
        for (int i = 0; i < N; ++i)
        {
            const auto& pt = proc.history.ago (N - 1 - i);
            const float px = top.getX() + i * dx;
            if (i == 0) { pl.startNewSubPath (px, yl (pt.level)); pg.startNewSubPath (px, bottom.getY()); }
            else pl.lineTo (px, yl (pt.level));
            pg.lineTo (px, yg (pt.gr));
        }
        pg.lineTo (bottom.getRight(), bottom.getY()); pg.closeSubPath();
        g.setColour (kAccent.withAlpha (0.55f)); g.fillPath (pg);
        g.setColour (kAccent); g.strokePath (pg, juce::PathStrokeType (1.2f));
        g.setColour (theme::paper.withAlpha (0.8f)); g.strokePath (pl, juce::PathStrokeType (1.3f));
        const float ty = yl (proc.v (ids::threshold));
        g.setColour (theme::bandColour (0));
        g.drawLine (top.getX(), ty, top.getRight(), ty, 1.6f);

        g.setColour (theme::paper.withAlpha (0.85f));
        g.setFont (theme::font (10.0f, 700, 0.12f));
        static const char* modes[] = { "BANDA: SOLO SE BAJAN LOS AGUDOS", "BANDA ANCHA: SE BAJA TODA LA SEÑAL", "ESPECTRAL: SOLO LO QUE SOBRESALE" };
        g.drawText (T (modes[juce::jlimit (0, 2, proc.modeIndex())]), bottom.reduced (8, 4).removeFromBottom (16), juce::Justification::centredLeft);
    }

private:
    // ------------------------------------------------------------------
    //  Manga de viento: cuanto mas reduce, mas se levanta y se hincha.
    //  12 dB o mas: horizontal y llena. La cifra exacta va debajo.
    // ------------------------------------------------------------------
    void paintWindsock (juce::Graphics& g, juce::Rectangle<float> a)
    {
        const float wind = juce::jlimit (0.0f, 1.0f, sockPos);   // posicion animada (muelle), ver timerCallback

        auto readout = a.removeFromBottom (36);
        const auto pole0 = juce::Point<float> (a.getX() + a.getWidth() * 0.16f, a.getBottom() - 4.0f);
        const auto mount = juce::Point<float> (pole0.x, a.getY() + a.getHeight() * 0.16f);
        // mastil
        g.setColour (theme::paper.withAlpha (0.75f));
        g.drawLine ({ pole0, mount.translated (0, -8.0f) }, 3.0f);
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (mount.translated (0, -10.0f)));
        // la manga: de caida (casi vertical) a horizontal, con un poco de aleteo cuando hay viento
        const float lift = juce::jlimit (-0.05f, 1.1f, sockPos);   // sin recortar: se ve el pequeno rebote al levantarse
        const float droop = juce::MathConstants<float>::halfPi * 0.92f * (1.0f - lift);
        const float wobble = std::sin (flutter) * 0.05f * wind;
        const float ang = droop + wobble;                         // 0 = horizontal hacia la derecha
        const float len = (a.getRight() - mount.x - 6.0f) * (0.80f + 0.20f * wind);
        const float r0 = juce::jmin (a.getHeight() * 0.11f, len * 0.16f);   // radio de la boca
        const float r1 = r0 * (0.35f + 0.45f * wind);                        // la cola se abre con el viento
        const juce::Point<float> dir (std::cos (ang), std::sin (ang)), nrm (-dir.y, dir.x);
        const int segs = 5;
        const juce::Colour orange (0xffe8590c), white (0xfff4f4f0);
        for (int k = 0; k < segs; ++k)
        {
            const float t0 = (float) k / segs, t1 = (float) (k + 1) / segs;
            auto at = [&] (float t, float side)
            {
                const float rad = r0 + (r1 - r0) * t;
                const float sag = (1.0f - wind) * t * t * len * 0.10f;                 // floja, la cola cuelga
                // ondulacion que recorre la manga de la boca a la cola, mas fuerte cuanto mas viento
                const auto c = mount + dir * (t * len) + juce::Point<float> (0, sag) + nrm * (std::sin (flutter * 1.7f - t * 7.0f) * (1.0f + 3.0f * t) * wind);
                return c + nrm * (rad * side);
            };
            juce::Path seg;
            seg.startNewSubPath (at (t0, -1)); seg.lineTo (at (t1, -1)); seg.lineTo (at (t1, 1)); seg.lineTo (at (t0, 1)); seg.closeSubPath();
            g.setColour (k % 2 == 0 ? orange : white); g.fillPath (seg);
            g.setColour (juce::Colours::black.withAlpha (0.25f)); g.strokePath (seg, juce::PathStrokeType (0.8f));
        }
        // aro de la boca
        g.setColour (theme::paper.withAlpha (0.9f));
        g.drawLine ({ mount + nrm * (-r0), mount + nrm * r0 }, 2.2f);

        g.setColour (kAccent);
        g.setFont (theme::font (17.0f, 700, 0.04f));
        g.drawText ((held > 0.05f ? "-" : "") + heq::theme::num (held, 1) + " dB", readout.removeFromTop (20), juce::Justification::centred);
        g.setColour (theme::paper.withAlpha (0.6f));
        g.setFont (theme::font (9.0f, 700, 0.18f));
        g.drawText (T ("REDUCCIÓN"), readout, juce::Justification::centredTop);
    }

    void timerCallback() override
    {
        // lectura: el ultimo tramo, sin perder un pico entre dos refrescos; sube al instante y baja con calma
        float gr = 0.0f;
        for (int k = 0; k < 8; ++k) gr = std::max (gr, proc.history.ago (k).gr);
        held = gr > held ? gr : held * 0.94f + gr * 0.06f;
        // animacion de la manga: un muelle. Se levanta con un golpe de viento (rapido y con un pequeno
        // rebote) y cae despacio cuando pasan las eses.
        const float target = juce::jlimit (0.0f, 1.0f, held / 12.0f);
        const float dt = 1.0f / 30.0f;
        const float k = target > sockPos ? 220.0f : 45.0f, damping = target > sockPos ? 16.0f : 11.0f;
        sockVel += (k * (target - sockPos) - damping * sockVel) * dt;
        sockPos = juce::jlimit (-0.05f, 1.12f, sockPos + sockVel * dt);
        flutter += 0.25f + juce::jlimit (0.0f, 1.0f, sockPos) * 0.6f;
        repaint();
    }
    float held = 0.0f, flutter = 0.0f, sockPos = 0.0f, sockVel = 0.0f;
    BrisaProcessor& proc;
    juce::Image plane;
};

class BrisaPanel : public vintage::ModePanel
{
public:
    explicit BrisaPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        mode = combo (ids::mode, T ("MODO"), T ("Banda: solo baja los agudos. Banda ancha: baja toda la señal. Espectral: solo lo que sobresale (21 ms de latencia)"));
        mode->box->setItems ({ "Banda", "Banda ancha", "Espectral" });
        freq = knob (ids::freq, T ("FRECUENCIA"), kAccent, T ("Desde dónde empieza la sibilancia. Voces masculinas: 4-6 kHz. Femeninas: 6-9 kHz"));
        thr = knob (ids::threshold, T ("UMBRAL"), theme::bandColour (0), T ("Nivel a partir del cual actúa. En relativo: cuánto puede sobresalir la 's' respecto al total"));
        rng = knob (ids::range, T ("RANGO"), kAccent, T ("Cuánto se puede bajar como máximo. Más de 10 dB suele sonar a ceceo"));
        rel = toggle (ids::relative, T ("UMBRAL RELATIVO"), kAccent, T ("Compara la 's' con el nivel total: funciona igual aunque la voz suba o baje"));
        lis = toggle (ids::listen, T ("ESCUCHAR LA SIBILANCIA"), theme::fg(), T ("Escucha solo la zona que se detecta, para ajustar la frecuencia"));
        lnk = toggle (ids::link, T ("ENLACE ESTÉREO"), kAccent, T ("Los dos canales bajan a la vez: la imagen estéreo no se mueve"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("DETECCIÓN"), kAccent);
        ui::paintGroup (g, g2, T ("REDUCCIÓN"), theme::bandColour (0));
        ui::paintGroup (g, g3, T ("OPCIONES"), theme::bandColour (2));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.38f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.30f)); p.removeFromLeft (12); g3 = p;
        { auto r = g1.reduced (10, 14).withTrimmedTop (4); place (r.removeFromTop (48), mode); r.removeFromTop (6); place (r, freq); }
        { auto r = g2.reduced (10, 14).withTrimmedTop (10); const int w = r.getWidth() / 2; place (r.removeFromLeft (w), thr); place (r, rng); }
        { auto r = g3.reduced (12, 14).withTrimmedTop (8);
          rel->button.setBounds (r.removeFromTop (30)); r.removeFromTop (10);
          lnk->button.setBounds (r.removeFromTop (30)); r.removeFromTop (10);
          lis->button.setBounds (r.removeFromTop (30)); }
    }
private:
    Combo* mode {}; Knob* freq {}, * thr {}, * rng {}; Toggle* rel {}, * lis {}, * lnk {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* BrisaProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "BRISSA",
        [this] { return modeIndex() == 2 ? T ("LATENCIA ") + heq::theme::num (1000.0 * 1024 / fs, 1) + " ms" : T ("SIN LATENCIA"); },
        std::make_unique<BrisaDisplay> (*this), std::make_unique<BrisaPanel> (apvts), 1000, 680, 260);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BrisaProcessor(); }
#endif
