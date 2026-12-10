// ============================================================================
//  Chispa XC, by Hankins Studio
//  Excitador (referencias: Aphex Aural Exciter, BBE, iZotope Exciter):
//   - Toma solo los agudos por encima de SINTONIA, les genera armonicos y los
//     suma a la senal: presencia y aire sin subir la ecualizacion.
//   - Tres caracteres: Calido (armonicos pares), Brillante (impares) y Aire
//     (solo por encima de 8-10 kHz, muy fino).
//   - ARMONICOS: cuanto se empujan los agudos contra el generador.
//   - CANTIDAD: cuanto de lo generado se suma (0 = en blanco).
//   - Escuchar solo lo anadido, y un analizador que lo muestra por bandas.
// ============================================================================

#include "SmartParam.h"
#include "PluginShell.h"
#include "Dynamics.h"
#include "VintageEQ.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;

namespace ids
{
    static const juce::String freq { "xc_freq" }, drive { "xc_drive" }, amount { "xc_amount" }, mode { "xc_mode" }, listen { "xc_listen" }, out { "xc_out" };
}
static const juce::Colour kAccent = theme::bandColour (2);

static juce::AudioProcessorValueTreeState::ParameterLayout chispaLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    NormalisableRange<float> fr (700.0f, 12000.0f, 1.0f); fr.setSkewForCentre (3000.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::freq, 1 }, T ("Sintonía"), fr, 3000.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000 ? heq::theme::num (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::drive, 1 }, T ("Armónicos"), NormalisableRange<float> (0, 100, 0.1f), 40.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::amount, 1 }, T ("Cantidad"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, T ("Carácter"), StringArray { T ("Cálido"), "Brillante", "Aire" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::listen, 1 }, T ("Escuchar lo añadido"), false));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::out, 1 }, T ("Salida"), NormalisableRange<float> (-12, 12, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> chispaPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Excitador: genera armonicos por encima de la sintonia. Modos: 0 Calido (pares), 1 Brillante
    // (impares), 2 Aire. Referencias de uso (Aphex Aural Exciter, Waves Vitamin, iZotope): voz en
    // 3-5 kHz para presencia y 8-12 kHz para aire; bajo en 700 Hz-1 kHz para que se oiga en
    // altavoces pequeños; platos por encima de 8 kHz; poca cantidad en el master.
    return {
        P ("Instrumento/Voz", "Presencia",                 { { freq, 3500 }, { drive, 40 }, { amount, 30 }, { mode, 0 } }),
        P ("Instrumento/Voz", "Aire arriba",               { { freq, 9000 }, { drive, 35 }, { amount, 35 }, { mode, 2 } }),
        P ("Instrumento/Voz", "Voz apagada (despertar)",   { { freq, 2500 }, { drive, 55 }, { amount, 45 }, { mode, 1 } }),
        P ("Instrumento/Voz", "Brillo de radio",           { { freq, 5000 }, { drive, 50 }, { amount, 35 }, { mode, 1 } }),
        P ("Instrumento/Coros", "Aire en los coros",       { { freq, 8000 }, { drive, 35 }, { amount, 35 }, { mode, 2 } }),
        P ("Instrumento/Coros", "Pared brillante",         { { freq, 5000 }, { drive, 40 }, { amount, 30 }, { mode, 1 } }),
        P ("Instrumento/Coros", "Cálidos",                 { { freq, 3000 }, { drive, 35 }, { amount, 25 }, { mode, 0 } }),
        P ("Instrumento/Bombo", "Clic de maza",            { { freq, 3500 }, { drive, 60 }, { amount, 35 }, { mode, 1 } }),
        P ("Instrumento/Bombo", "Se oye en el móvil",      { { freq, 800 }, { drive, 55 }, { amount, 35 }, { mode, 0 } }),
        P ("Instrumento/Bombo", "Clic fino",               { { freq, 6000 }, { drive, 45 }, { amount, 25 }, { mode, 2 } }),
        P ("Instrumento/Caja", "Caja con chasquido",       { { freq, 3000 }, { drive, 60 }, { amount, 35 }, { mode, 1 } }),
        P ("Instrumento/Caja", "Bordonero vivo",           { { freq, 6000 }, { drive, 45 }, { amount, 30 }, { mode, 2 } }),
        P ("Instrumento/Caja", "Cuerpo cálido",            { { freq, 1500 }, { drive, 45 }, { amount, 30 }, { mode, 0 } }),
        P ("Instrumento/Overheads", "Platos con aire",     { { freq, 8000 }, { drive, 35 }, { amount, 30 }, { mode, 2 } }),
        P ("Instrumento/Overheads", "Platos apagados",     { { freq, 6000 }, { drive, 45 }, { amount, 35 }, { mode, 1 } }),
        P ("Instrumento/Overheads", "Brillo suave",        { { freq, 10000 }, { drive, 25 }, { amount, 20 }, { mode, 2 } }),
        P ("Instrumento/Bajo", "Se oye en el móvil",       { { freq, 900 }, { drive, 60 }, { amount, 40 }, { mode, 0 } }),
        P ("Instrumento/Bajo", "Cuerdas con brillo",       { { freq, 2500 }, { drive, 50 }, { amount, 30 }, { mode, 1 } }),
        P ("Instrumento/Bajo", "Gruñido",                  { { freq, 700 }, { drive, 70 }, { amount, 35 }, { mode, 1 } }),
        P ("Instrumento/Guitarra eléctrica", "Limpia que brilla", { { freq, 4000 }, { drive, 40 }, { amount, 30 }, { mode, 1 } }),
        P ("Instrumento/Guitarra eléctrica", "Rítmica al frente", { { freq, 2500 }, { drive, 45 }, { amount, 25 }, { mode, 0 } }),
        P ("Instrumento/Guitarra eléctrica", "Aire en la púa", { { freq, 7000 }, { drive, 35 }, { amount, 25 }, { mode, 2 } }),
        P ("Instrumento/Guitarra acústica", "Cuerdas que brillan", { { freq, 5000 }, { drive, 40 }, { amount, 30 }, { mode, 1 } }),
        P ("Instrumento/Guitarra acústica", "Aire",         { { freq, 9000 }, { drive, 30 }, { amount, 30 }, { mode, 2 } }),
        P ("Instrumento/Guitarra acústica", "Cuerpo cálido", { { freq, 2000 }, { drive, 35 }, { amount, 25 }, { mode, 0 } }),
        P ("Instrumento/Piano", "Piano abierto",           { { freq, 4000 }, { drive, 30 }, { amount, 25 }, { mode, 0 } }),
        P ("Instrumento/Piano", "Brillo pop",              { { freq, 6000 }, { drive, 40 }, { amount, 30 }, { mode, 1 } }),
        P ("Instrumento/Piano", "Aire suave",              { { freq, 10000 }, { drive, 25 }, { amount, 25 }, { mode, 2 } }),
        P ("Instrumento/Teclados y sintes", "Pad brillante", { { freq, 6000 }, { drive, 45 }, { amount, 30 }, { mode, 1 } }),
        P ("Instrumento/Teclados y sintes", "Lead al frente", { { freq, 3000 }, { drive, 50 }, { amount, 30 }, { mode, 0 } }),
        P ("Instrumento/Teclados y sintes", "Rhodes con chispa", { { freq, 2500 }, { drive, 45 }, { amount, 30 }, { mode, 0 } }),
        P ("Instrumento/Cuerdas", "Seda",                  { { freq, 8000 }, { drive, 25 }, { amount, 25 }, { mode, 2 } }),
        P ("Instrumento/Cuerdas", "Presencia",             { { freq, 3000 }, { drive, 35 }, { amount, 25 }, { mode, 0 } }),
        P ("Instrumento/Cuerdas", "Pizzicato vivo",        { { freq, 4000 }, { drive, 45 }, { amount, 30 }, { mode, 1 } }),
        P ("Tarea/Mezcla y máster", "Aire de máster",      { { freq, 10000 }, { drive, 25 }, { amount, 20 }, { mode, 2 } }),
        P ("Tarea/Mezcla y máster", "Bus de voces",        { { freq, 4500 }, { drive, 35 }, { amount, 20 }, { mode, 0 } }),
        P ("Tarea/Mezcla y máster", "Bus de batería",      { { freq, 5000 }, { drive, 40 }, { amount, 20 }, { mode, 1 } }),
        P ("Tarea/Restauración", "Recuperar agudos de un MP3", { { freq, 7000 }, { drive, 55 }, { amount, 35 }, { mode, 2 } }),
        P ("Tarea/Restauración", "Grabación vieja revivida", { { freq, 2000 }, { drive, 70 }, { amount, 40 }, { mode, 0 } }),
        P ("Tarea/Restauración", "Cinta gastada",          { { freq, 5000 }, { drive, 55 }, { amount, 35 }, { mode, 1 } }),
    };
}

// ============================================================================
class ChispaProcessor : public hs::PluginBase
{
public:
    static constexpr int kBands = 12;
    ChispaProcessor() : PluginBase (chispaLayout(), "Chispa", chispaPresets(), "Chispa XC") { for (auto& b : bandDb) b = -100.0f; }

    // El generador de armonicos trabaja sobremuestreado x4 (fase lineal): a la frecuencia
    // normal sus armonicos por encima de Nyquist se plegaban (aliasing). Latencia fija,
    // la misma con la chispa a 0 (se retrasa la senal), para que nunca salte.
    void prepare (double, int maxBlock, int nCh) override
    {
        os = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) juce::jmax (1, nCh), (size_t) 2,
                juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        os->initProcessing ((size_t) juce::jmax (32, maxBlock));
        osLat = juce::roundToInt (os->getLatencyInSamples());
        for (auto& d : dly) d.assign ((size_t) juce::jmax (1, osLat), 0.0f);
        resetState();
    }
    int currentLatency() const override { return osLat; }
    void requestStructure() override { output.requestStructure ({ bv (ids::listen) ? 1 : 0, (v (ids::amount) > 0.05f || bv (ids::listen)) ? 1 : 0 }); }
    void resetState() override
    {
        for (auto& c : hp1) for (auto& f : c) f.reset();
        for (auto& c : hp2) for (auto& f : c) f.reset();
        for (auto& c : air) for (auto& f : c) f.reset();
        for (auto& c : bandF) for (auto& f : c) f.reset();
        for (auto& e : bandE) e = 0;
        if (os) os->reset();
        for (auto& d : dly) std::fill (d.begin(), d.end(), 0.0f);
        dpos = 0; rate = -1;
        envF = { 0, 0 }; addS = inS = 0; addedDb = -100.0f; lastF = -1; outS = -1; lastMode = -1; bandsReady = false;
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        const float amt = v (ids::amount) / 100.0f;
        const float outT = (float) dyn::dbToGain (v (ids::out));
        if (outS < 0) outS = outT;
        const bool listen = output.structure (0) == 1;   // la escucha cambia con fundido (sin clic)
        if (output.structure (1) == 0 || os == nullptr)
        {
            // sin chispa: solo el retraso fijo (igual al del sobremuestreo) y la salida
            const int L = (int) dly[0].size();
            for (int c = 0; c < nCh; ++c)
            {
                auto* x = buffer.getWritePointer (c); auto& d = dly[(size_t) c]; int p = dpos; float g = outS;
                const float step = (outT - outS) / (float) n;
                for (int i = 0; i < n; ++i) { const float in = x[i]; x[i] = osLat > 0 ? d[(size_t) p] : in; d[(size_t) p] = in; if (++p >= L) p = 0; g += step; x[i] *= g; }
                if (c == nCh - 1) dpos = p;
            }
            outS = outT; decayBands (n); measureAdded (0.0, 0.0, n, fs); return;
        }
        // con chispa: la linea de retraso sigue al dia para cuando se apague
        {
            const int L = (int) dly[0].size(); int p = dpos;
            for (int i = 0; i < n; ++i) { for (int c = 0; c < nCh; ++c) dly[(size_t) c][(size_t) p] = buffer.getSample (c, i); if (++p >= L) p = 0; }
            dpos = p;
        }
        juce::dsp::AudioBlock<float> baseBlock (buffer.getArrayOfWritePointers(), (size_t) nCh, (size_t) n);
        auto up = os->processSamplesUp (baseBlock);
        const double R = fs * 4.0;
        const int nu = (int) up.getNumSamples();
        const int m = juce::jlimit (0, 2, iv (ids::mode));
        double f = v (ids::freq);
        if (m == 2) f = std::max (f, 7000.0);   // Aire: siempre muy arriba
        f = std::min (f, 0.42 * fs);
        if (std::abs (f - lastF) > 0.5 || m != lastMode || R != rate)
        {
            for (auto& c : hp1) { c[0].highPass (f, R); c[1].highPass (f, R); }
            for (auto& c : hp2) { c[0].highPass (f, R); c[1].highPass (f * 1.1, R); }   // limpia lo que el generador deja por debajo
            for (auto& c : air) { c[0].lowPass (std::min (19000.0, 0.45 * fs), R); c[1].lowPass (std::min (19000.0, 0.45 * fs), R); }
            if (R != rate) bandsReady = false;
            lastF = f; lastMode = m; rate = R;
        }
        if (! bandsReady) setupBands (R);
        const double drive = 1.0 + 9.0 * v (ids::drive) / 100.0;
        const double aEnv = 1.0 - std::exp (-1.0 / (0.010 * R));
        const float step = (outT - outS) / (float) nu;
        float g = outS;
        double addE = 0, inE = 0;
        for (int i = 0; i < nu; ++i)
        {
            g += step;
            double hMono = 0;
            for (int c = 0; c < nCh; ++c)
            {
                float* uc = up.getChannelPointer ((size_t) c);
                const double x = uc[i];
                const double hi = hp1[(size_t) c][1].process (hp1[(size_t) c][0].process (x));
                // generador: la amplitud se normaliza con su propio nivel para que
                // los armonicos sigan la dinamica (como el Aphex) y no se embarren
                double& envFollow = envF[(size_t) c];
                envFollow += aEnv * (std::abs (hi) - envFollow);
                const double norm = 1.0 / (envFollow * drive + 1e-4);
                const double u = juce::jlimit (-3.0, 3.0, hi * drive * std::min (norm, 40.0) * 0.5);   // acotado: nunca se dispara
                double h;
                // u^2 es par (2.o, 4.o armonico...); tanh es impar (3.o, 5.o...).
                // La continua que deja u^2 la quita el paso alto de despues.
                if (m == 0)      h = 0.8 * u * u + 0.1 * (std::tanh (u * 1.6) - u * 0.55);   // pares: calido
                else if (m == 1) h = std::tanh (u * 1.6) - u * 0.55;                         // impares: brillante
                else             h = 0.5 * u * u + (std::tanh (u * 1.6) - u * 0.55) * 0.4;
                h *= (envFollow * drive + 1e-4) * 0.9;                   // vuelve a la dinamica original
                h = hp2[(size_t) c][1].process (hp2[(size_t) c][0].process (h));
                h = air[(size_t) c][1].process (air[(size_t) c][0].process (h));
                hMono += h;
                addE += (amt * h * 1.4) * (amt * h * 1.4); inE += x * x;
                const double y = listen ? h * 2.0 : x + amt * h * 1.4;
                uc[i] = (float) (y * g);
            }
            // analizador por bandas de lo anadido
            hMono /= nCh;
            for (int b = 0; b < kBands; ++b)
            {
                const double bv2 = bandF[(size_t) b][1].process (bandF[(size_t) b][0].process (hMono * amt));
                bandE[(size_t) b] += 0.000125 * (bv2 * bv2 - bandE[(size_t) b]);   // 0,0005 a la frecuencia normal (ahora x4)
            }
        }
        os->processSamplesDown (baseBlock);
        outS = outT;
        measureAdded (addE, inE, nu, R);
        for (int b = 0; b < kBands; ++b) bandDb[(size_t) b] = (float) (10.0 * std::log10 (bandE[(size_t) b] + 1e-14) + 6.0);
    }

    std::array<std::atomic<float>, kBands> bandDb {};
    // Chispa anadida: nivel de lo que se suma respecto a la senal que entra (dB)
    std::atomic<float> addedDb { -100.0f };
    static double bandCentre (int b) { return 1000.0 * std::pow (2.0, b * 0.4); }   // 1 kHz a ~21 kHz
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Chispa XC"; }

private:
    void setupBands (double R)
    {
        for (int b = 0; b < kBands; ++b)
        {
            const double fc = std::min (bandCentre (b), 0.45 * fs);
            bandF[(size_t) b][0].highPass (fc / 1.15, R, 1.4); bandF[(size_t) b][1].lowPass (fc * 1.15, R, 1.4);   // mas estrechas: cada barra es su banda
        }
        bandsReady = true;
    }
    void measureAdded (double addE, double inE, int n, double R)
    {
        const double k = 1.0 - std::exp (-n / (0.25 * R));
        addS += k * (addE / n - addS); inS += k * (inE / n - inS);
        addedDb = inS < 1e-12 ? -100.0f : (float) juce::jmax (-100.0, 10.0 * std::log10 ((addS + 1e-20) / inS));
    }
    double addS = 0, inS = 0;
    void decayBands (int n) { for (int b = 0; b < kBands; ++b) { bandE[(size_t) b] *= std::exp (-n / (0.3 * fs)); bandDb[(size_t) b] = (float) (10.0 * std::log10 (bandE[(size_t) b] + 1e-14) + 6.0); } }

    std::array<std::array<dyn::Biquad, 2>, 2> hp1, hp2, air;
    std::array<std::array<dyn::Biquad, 2>, kBands> bandF;
    std::array<double, kBands> bandE {};
    std::array<double, 2> envF { 0, 0 };
    double lastF = -1;
    float outS = -1;
    int lastMode = -1;
    bool bandsReady = false;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    std::array<std::vector<float>, 2> dly;
    int osLat = 0, dpos = 0;
    double rate = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChispaProcessor)
};

// ============================================================================
class ChispaDisplay : public juce::Component, private juce::Timer
{
public:
    explicit ChispaDisplay (ChispaProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); for (auto& h : held) h = -100; }
    ~ChispaDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("ARMÓNICOS AÑADIDOS POR BANDA · ZONA QUE SE EXCITA"), title, juce::Justification::centredLeft);
        a.removeFromTop (8);
        auto gauge = a.removeFromRight (juce::jmin (230.0f, a.getWidth() * 0.26f));
        a.removeFromRight (14);
        paintSparkPlug (g, gauge.withTrimmedTop (-24));
        auto plot = a.withTrimmedRight (34).withTrimmedBottom (16);
        const double fs = proc.fs;
        auto x = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 500.0) / std::log (44.0)); };
        auto y = [&] (float db) { return plot.getY() + juce::jlimit (0.0f, 1.0f, (-12.0f - db) / 60.0f) * plot.getHeight(); };
        g.setFont (theme::font (9.5f, 600));
        for (double f : { 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawVerticalLine ((int) x (f), plot.getY(), plot.getBottom());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), juce::Rectangle<float> (x (f) - 20, plot.getBottom() + 2, 40, 12), juce::Justification::centred);
        }
        for (int db = -12; db >= -72; db -= 12)
        {
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawHorizontalLine ((int) y ((float) db), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.drawText (juce::String (db), juce::Rectangle<float> (plot.getRight() + 4, y ((float) db) - 6, 30, 12), juce::Justification::centredLeft);
        }
        // zona que se excita (por encima de la sintonia)
        double f0 = proc.v (ids::freq); if (proc.iv (ids::mode) == 2) f0 = std::max (f0, 7000.0);
        juce::ColourGradient zg (kAccent.withAlpha (0.0f), x (f0 / 1.6), 0, kAccent.withAlpha (0.16f), x (f0), 0, false);
        g.setGradientFill (zg); g.fillRect (juce::Rectangle<float> (x (f0 / 1.6), plot.getY(), plot.getRight() - x (f0 / 1.6), plot.getHeight()));
        g.setColour (kAccent); g.drawVerticalLine ((int) x (f0), plot.getY(), plot.getBottom());
        // barras de armonicos
        juce::ignoreUnused (fs);
        for (int b = 0; b < ChispaProcessor::kBands; ++b)
        {
            const double fc = ChispaProcessor::bandCentre (b);
            if (fc > 21000) break;
            const float db = proc.bandDb[(size_t) b].load();
            held[(size_t) b] = std::max (db, held[(size_t) b] - 0.6f);
            const float x0 = x (fc / 1.12), x1 = x (fc * 1.12);
            auto bar = juce::Rectangle<float> (x0 + 2, y (db), x1 - x0 - 4, plot.getBottom() - y (db));
            juce::ColourGradient bg (kAccent.withAlpha (0.9f), 0, bar.getY(), theme::bandColour (1).withAlpha (0.5f), 0, plot.getBottom(), false);
            g.setGradientFill (bg); g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (theme::paper.withAlpha (0.85f)); g.fillRect (x0 + 2, y (held[(size_t) b]) - 1, x1 - x0 - 4, 2.0f);
        }
        g.setColour (theme::paper.withAlpha (0.85f)); g.setFont (theme::font (10.0f, 700, 0.12f));
        static const char* modes[] = { "CÁLIDO: ARMÓNICOS PARES", "BRILLANTE: ARMÓNICOS IMPARES", "AIRE: SOLO LO MÁS ALTO" };
        g.drawText (T (modes[juce::jlimit (0, 2, proc.iv (ids::mode))]) + (proc.bv (ids::listen) ? T ("  ·  ESCUCHANDO SOLO LO AÑADIDO") : juce::String()),
                    plot.reduced (8, 4).removeFromTop (16), juce::Justification::centredLeft);
    }

private:
    void timerCallback() override
    {
        // aguja con caida lenta y "pico" que se queda un momento
        const float db = proc.addedDb.load();
        const float target = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);   // -48 dB .. 0 dB
        level += (target > level ? 0.45f : 0.08f) * (target - level);
        if (level >= peak) { peak = level; peakHold = 45; } else if (--peakHold < 0) peak = juce::jmax (level, peak - 0.01f);
        shownDb = db;
        ++frame;
        repaint();
    }

    // ------------------------------------------------------------------
    //  Bujia: cuanta mas chispa se anade, mas arcos saltan entre electrodos
    //  y mas brilla el hueco. Al lado, la escala en dB respecto a la senal.
    // ------------------------------------------------------------------
    void paintSparkPlug (juce::Graphics& g, juce::Rectangle<float> r)
    {
        using juce::Colour;
        const auto spark = Colour (0xffffc94d), sparkHot = Colour (0xff9fe3ff);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("CHISPA AÑADIDA"), r.removeFromTop (16), juce::Justification::centred);
        auto foot = r.removeFromBottom (40);
        // lectura
        const bool on = shownDb > -60.0f;
        g.setFont (theme::font (22.0f, 700));
        g.setColour (on ? spark : theme::paper.withAlpha (0.35f));
        g.drawText (on ? heq::theme::num (shownDb, 1) + " dB" : juce::String (T ("APAGADA")), foot.removeFromTop (24), juce::Justification::centred);
        g.setFont (theme::font (8.5f, 600, 0.1f)); g.setColour (theme::paper.withAlpha (0.5f));
        g.drawText (T ("RESPECTO A LA SEÑAL"), foot, juce::Justification::centred);

        // escala vertical a la derecha
        auto scale = r.removeFromRight (44).reduced (0, 6);
        auto bar = scale.removeFromLeft (12);
        g.setColour (theme::paper.withAlpha (0.08f)); g.fillRoundedRectangle (bar, 4.0f);
        const float fillH = bar.getHeight() * level;
        juce::ColourGradient bg (Colour (0xffe8590c), 0, bar.getBottom(), spark, 0, bar.getY(), false);
        bg.addColour (0.75, sparkHot.interpolatedWith (spark, 0.5f));
        g.setGradientFill (bg); g.fillRoundedRectangle (bar.withTop (bar.getBottom() - fillH), 4.0f);
        g.setColour (theme::paper.withAlpha (0.9f)); g.fillRect (bar.getX() - 2, bar.getBottom() - bar.getHeight() * peak - 1, bar.getWidth() + 4, 2.0f);
        g.setFont (theme::font (8.5f, 600));
        for (int db : { 0, -12, -24, -36, -48 })
        {
            const float yy = bar.getBottom() - bar.getHeight() * (db + 48) / 48.0f;
            g.setColour (theme::paper.withAlpha (0.3f)); g.drawHorizontalLine ((int) yy, bar.getRight() + 1, bar.getRight() + 5);
            g.setColour (theme::paper.withAlpha (0.5f));
            g.drawText (juce::String (db), juce::Rectangle<float> (bar.getRight() + 6, yy - 6, 28, 12), juce::Justification::centredLeft);
        }

        // la bujia, de arriba (terminal) a abajo (electrodos)
        auto pl = r.reduced (8, 4);
        const float cx = pl.getCentreX(), W = juce::jmin (pl.getWidth() * 0.62f, 74.0f);
        const float H = pl.getHeight();
        float yy = pl.getY();
        auto metal = [&] (juce::Rectangle<float> b, float rad)
        {
            juce::ColourGradient mg (Colour (0xff6d7178), b.getX(), 0, Colour (0xff6d7178), b.getRight(), 0, false);
            mg.addColour (0.35, Colour (0xffd9dde2)); mg.addColour (0.6, Colour (0xff9aa0a8));
            g.setGradientFill (mg); g.fillRoundedRectangle (b, rad);
        };
        // terminal
        metal ({ cx - W * 0.14f, yy, W * 0.28f, H * 0.06f }, 2.0f); yy += H * 0.06f;
        // aislante ceramico con costillas
        auto ins = juce::Rectangle<float> (cx - W * 0.28f, yy, W * 0.56f, H * 0.34f);
        juce::ColourGradient cg (Colour (0xffcfcac0), ins.getX(), 0, Colour (0xffb9b3a7), ins.getRight(), 0, false);
        cg.addColour (0.4, Colour (0xfffbf8f1));
        g.setGradientFill (cg); g.fillRoundedRectangle (ins, 5.0f);
        g.setColour (Colour (0x22000000));
        for (int k = 1; k <= 4; ++k) g.fillRect (ins.getX() + 2, ins.getY() + ins.getHeight() * k * 0.11f, ins.getWidth() - 4, 2.0f);
        g.setColour (kAccent.withAlpha (0.9f)); g.setFont (theme::font (7.5f, 800, 0.12f));
        g.drawText ("HS", ins.withTrimmedTop (ins.getHeight() * 0.55f), juce::Justification::centredTop);
        yy = ins.getBottom();
        // tuerca hexagonal
        auto hex = juce::Rectangle<float> (cx - W * 0.5f, yy, W, H * 0.13f);
        metal (hex, 3.0f);
        g.setColour (Colour (0x33000000)); g.drawVerticalLine ((int) (cx - W * 0.17f), hex.getY(), hex.getBottom()); g.drawVerticalLine ((int) (cx + W * 0.17f), hex.getY(), hex.getBottom());
        yy = hex.getBottom();
        // rosca
        auto th = juce::Rectangle<float> (cx - W * 0.3f, yy, W * 0.6f, H * 0.2f);
        metal (th, 1.0f);
        g.setColour (Colour (0x55000000));
        for (float t = th.getY() + 3; t < th.getBottom() - 1; t += 5.0f) g.drawLine (th.getX(), t, th.getRight(), t + 2.5f, 1.2f);
        yy = th.getBottom();
        // electrodo central y de masa (en L)
        const float gapTop = yy + H * 0.06f, gapBot = gapTop + H * 0.12f;
        g.setColour (Colour (0xffb8bcc2));
        g.fillRect (cx - 2.5f, yy, 5.0f, gapTop - yy);
        juce::Path earth;
        earth.startNewSubPath (cx + W * 0.26f, yy); earth.lineTo (cx + W * 0.26f, gapBot); earth.lineTo (cx - W * 0.12f, gapBot);
        g.strokePath (earth, juce::PathStrokeType (5.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        // brillo y arcos: proporcionales a la chispa anadida, con un dibujo distinto por caracter
        //  Calido (pares, suave): arco ambar curvo y lento, brasas que suben.
        //  Brillante (impares, mordida): rayo blanco-azulado quebrado, con ramas, cambia en cada fotograma.
        //  Aire (solo lo mas alto): filamentos finisimos violeta-cian, corona y destellos diminutos.
        if (level > 0.02f)
        {
            const int mode = juce::jlimit (0, 2, proc.iv (ids::mode));
            const float gy = (gapTop + gapBot) * 0.5f, gapH = gapBot - gapTop - 2.5f;
            const Colour glowC = mode == 0 ? Colour (0xffff9a3c) : mode == 1 ? Colour (0xffbfe8ff) : Colour (0xffc7a6ff);
            const Colour core  = mode == 0 ? Colour (0xffffe2a8) : mode == 1 ? juce::Colours::white : Colour (0xffe9fbff);
            const Colour edge  = mode == 0 ? Colour (0xffff7a1a) : mode == 1 ? sparkHot : Colour (0xff7fe7ff);
            const int tick = mode == 0 ? frame / 3 : frame;                    // el calido parpadea mas despacio
            juce::Random rnd ((juce::int64) tick * 7919 + mode * 31);

            const float glowR = (mode == 2 ? 14.0f : 8.0f) + (mode == 0 ? 40.0f : 30.0f) * level;
            juce::ColourGradient glow (glowC.withAlpha ((mode == 0 ? 0.35f : 0.22f) + 0.5f * level), cx, gy, glowC.withAlpha (0.0f), cx + glowR, gy, true);
            g.setGradientFill (glow); g.fillEllipse (cx - glowR, gy - glowR, glowR * 2, glowR * 2);

            if (mode == 0)
            {
                // arcos curvos y gruesos
                const int arcs = 1 + juce::roundToInt (level * 2.0f);
                for (int k = 0; k < arcs; ++k)
                {
                    juce::Path z;
                    const float bow = (rnd.nextFloat() * 2 - 1) * (3.0f + 6.0f * level);
                    z.startNewSubPath (cx, gapTop);
                    z.cubicTo (cx + bow, gapTop + gapH * 0.33f, cx - bow * 0.6f, gapTop + gapH * 0.66f, cx + bow * 0.2f, gapTop + gapH);
                    g.setColour (edge.withAlpha (0.45f)); g.strokePath (z, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    g.setColour (core); g.strokePath (z, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                // brasas que suben despacio
                const int embers = juce::roundToInt (level * 10.0f);
                for (int k = 0; k < embers; ++k)
                {
                    juce::Random er ((juce::int64) k * 104729 + 17);
                    const float life = std::fmod ((float) frame * 0.012f * (0.6f + er.nextFloat()) + er.nextFloat(), 1.0f);
                    const float ex = cx + (er.nextFloat() * 2 - 1) * (8.0f + 18.0f * level) + std::sin (life * 6.0f + k) * 3.0f;
                    const float ey = gy - life * (30.0f + 40.0f * level);
                    const float sz = 2.6f * (1.0f - life) + 0.8f;
                    g.setColour (edge.interpolatedWith (core, er.nextFloat()).withAlpha (0.85f * (1.0f - life)));
                    g.fillEllipse (ex - sz * 0.5f, ey - sz * 0.5f, sz, sz);
                }
            }
            else if (mode == 1)
            {
                // rayo quebrado con ramas
                const int arcs = 1 + juce::roundToInt (level * 3.0f);
                for (int k = 0; k < arcs; ++k)
                {
                    juce::Path z, branch;
                    juce::Point<float> pt (cx + rnd.nextFloat() * 3 - 1.5f, gapTop);
                    z.startNewSubPath (pt);
                    const int segs = 7;
                    for (int s2 = 1; s2 <= segs; ++s2)
                    {
                        const float t = (float) s2 / segs;
                        const float spread = (2.0f + 7.0f * level) * (s2 < segs ? 1.0f : 0.15f);
                        const juce::Point<float> np (cx + (rnd.nextFloat() * 2 - 1) * spread, gapTop + t * gapH);
                        z.lineTo (np);
                        if (s2 > 1 && s2 < segs && rnd.nextFloat() < 0.25f + 0.4f * level)
                        {
                            const float dir = rnd.nextBool() ? 1.0f : -1.0f, len = 6.0f + 14.0f * level * rnd.nextFloat();
                            branch.startNewSubPath (np);
                            branch.lineTo (np.x + dir * len * 0.6f, np.y + len * 0.25f);
                            branch.lineTo (np.x + dir * len, np.y + len * (rnd.nextFloat() - 0.2f));
                        }
                        pt = np;
                    }
                    g.setColour (glowC.withAlpha (0.4f)); g.strokePath (z, juce::PathStrokeType (4.0f));
                    g.setColour (k == 0 ? core : edge); g.strokePath (z, juce::PathStrokeType (1.4f));
                    g.setColour (edge.withAlpha (0.8f)); g.strokePath (branch, juce::PathStrokeType (0.9f));
                }
                const int flecks = juce::roundToInt (level * 16.0f);
                for (int k = 0; k < flecks; ++k)
                {
                    const float an = rnd.nextFloat() * juce::MathConstants<float>::twoPi, d = 6.0f + rnd.nextFloat() * (10.0f + 30.0f * level);
                    const juce::Point<float> p0 (cx + std::cos (an) * d, gy + std::sin (an) * d);
                    g.setColour (core.withAlpha (0.5f + 0.5f * rnd.nextFloat()));
                    g.drawLine (p0.x, p0.y, p0.x + std::cos (an) * 4.0f, p0.y + std::sin (an) * 4.0f, 1.3f);
                }
            }
            else
            {
                // corona: anillo tenue que respira
                const float cr = 10.0f + 16.0f * level + 2.0f * std::sin ((float) frame * 0.2f);
                g.setColour (edge.withAlpha (0.25f + 0.3f * level));
                g.drawEllipse (cx - cr, gy - cr, cr * 2, cr * 2, 1.0f);
                // muchos filamentos finisimos que salen del hueco
                const int fil = 4 + juce::roundToInt (level * 14.0f);
                for (int k = 0; k < fil; ++k)
                {
                    const float an = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
                    const float len = 6.0f + rnd.nextFloat() * (10.0f + 26.0f * level);
                    juce::Path f;
                    f.startNewSubPath (cx, gy);
                    const int segs = 4;
                    for (int s2 = 1; s2 <= segs; ++s2)
                    {
                        const float t = (float) s2 / segs, wob = (rnd.nextFloat() * 2 - 1) * 2.0f;
                        f.lineTo (cx + std::cos (an) * len * t - std::sin (an) * wob, gy + std::sin (an) * len * t + std::cos (an) * wob);
                    }
                    g.setColour ((k % 2 == 0 ? edge : glowC).withAlpha (0.35f + 0.45f * rnd.nextFloat()));
                    g.strokePath (f, juce::PathStrokeType (0.6f));
                }
                // destellos diminutos
                const int dots = juce::roundToInt (level * 22.0f);
                for (int k = 0; k < dots; ++k)
                {
                    const float an = rnd.nextFloat() * juce::MathConstants<float>::twoPi, d = 4.0f + rnd.nextFloat() * (14.0f + 34.0f * level);
                    g.setColour (core.withAlpha (0.4f + 0.6f * rnd.nextFloat()));
                    g.fillEllipse (cx + std::cos (an) * d - 0.8f, gy + std::sin (an) * d - 0.8f, 1.6f, 1.6f);
                }
                // hilo central finisimo
                juce::Path z; z.startNewSubPath (cx, gapTop);
                for (int s2 = 1; s2 <= 5; ++s2) z.lineTo (cx + (rnd.nextFloat() * 2 - 1) * 1.5f, gapTop + gapH * s2 / 5.0f);
                g.setColour (core); g.strokePath (z, juce::PathStrokeType (0.8f));
            }
        }
    }

    float level = 0.0f, peak = 0.0f, shownDb = -100.0f; int peakHold = 0, frame = 0;
    ChispaProcessor& proc;
    juce::Image plane;
    std::array<float, ChispaProcessor::kBands> held {};
};

class ChispaPanel : public vintage::ModePanel
{
public:
    explicit ChispaPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        frq = knob (ids::freq, T ("SINTONÍA"), kAccent, T ("Desde qué frecuencia se generan armónicos. Voz: 2-5 kHz. Aire: por encima de 8 kHz"));
        drv = knob (ids::drive, T ("ARMÓNICOS"), kAccent, T ("Cuánto se empujan los agudos contra el generador: más alto, más armónicos y más textura"));
        amt = knob (ids::amount, T ("CANTIDAD"), theme::bandColour (1), T ("Cuánto de lo generado se suma a la señal. A 0 no cambia nada"));
        mod = combo (ids::mode, T ("CARÁCTER"), T ("Cálido: armónicos pares, suave. Brillante: impares, más mordida. Aire: solo lo más alto, muy fino"));
        mod->box->setItems ({ T ("Cálido"), "Brillante", "Aire" });
        lis = toggle (ids::listen, T ("ESCUCHAR LO AÑADIDO"), theme::fg(), T ("Oye solo los armónicos generados para ajustar la sintonía"));
        out = knob (ids::out, T ("SALIDA"), theme::bandColour (5), T ("Ganancia final"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("GENERADOR"), kAccent);
        ui::paintGroup (g, g2, T ("CARÁCTER"), theme::bandColour (1));
        ui::paintGroup (g, g3, T ("SALIDA"), theme::bandColour (5));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.40f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.34f)); p.removeFromLeft (12); g3 = p;
        { auto r = g1.reduced (10, 14).withTrimmedTop (8); const int w = r.getWidth() / 2; place (r.removeFromLeft (w), frq); place (r, drv); }
        { auto r = g2.reduced (12, 14).withTrimmedTop (4); place (r.removeFromTop (48), mod); r.removeFromTop (8);
          lis->button.setBounds (r.removeFromBottom (30)); r.removeFromBottom (6); place (r, amt); }
        { auto r = g3.reduced (10, 14).withTrimmedTop (8); place (r, out); }
    }
private:
    Knob* frq {}, * drv {}, * amt {}, * out {}; Combo* mod {}; Toggle* lis {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* ChispaProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "CHISPA XC", [] { return T ("EXCITADOR · SIN LATENCIA"); },
        std::make_unique<ChispaDisplay> (*this), std::make_unique<ChispaPanel> (apvts), 1000, 700, 270);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChispaProcessor(); }
#endif
