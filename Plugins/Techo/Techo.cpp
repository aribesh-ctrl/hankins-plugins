// ============================================================================
//  Kármán CP (antes Techo CP), by Hankins Studio
//  Declipper (referencias: iZotope RX De-clip, Acon DeClip, CEDAR):
//   - Detecta los tramos recortados (muestras pegadas al techo) y reconstruye
//     la forma de onda que se perdio con un ajuste polinomico por minimos
//     cuadrados sobre las muestras sanas de alrededor.
//   - Techo manual o automatico (busca el nivel donde se amontonan las
//     muestras recortadas).
//   - Los picos reconstruidos superan el techo original: hay que dejar margen
//     con la ganancia de salida.
//   - Latencia fija de 512 muestras.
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
    static const juce::String threshold { "cp_threshold" }, autoDetect { "cp_auto" }, maxBoost { "cp_max" }, output { "cp_output" }, soft { "cp_soft" };
}
static const juce::Colour kAccent = theme::bandColour (0);

static juce::AudioProcessorValueTreeState::ParameterLayout techoLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dB = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::threshold, 1 }, T ("Techo"), NormalisableRange<float> (-24, 0, 0.01f), 0.0f, dB));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::autoDetect, 1 }, T ("Techo automático"), false));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::maxBoost, 1 }, T ("Reconstrucción máxima"), NormalisableRange<float> (1, 12, 0.01f), 6.0f, dB));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::output, 1 }, T ("Salida"), NormalisableRange<float> (-12, 6, 0.01f), 0.0f, dB));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::soft, 1 }, T ("Tolerancia"), NormalisableRange<float> (0, 100, 0.1f), 20.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> techoPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Reconstruccion de picos recortados: automatico por defecto; tolerancia alta para recortes
    // blandos (previo o grabadora saturada) y baja para recorte digital duro.
    return {
        P ("Instrumento/Voz", "Voz que se pasó de nivel",           { { autoDetect, 1 }, { maxBoost, 6 }, { output, -6 }, { soft, 25 } }),
        P ("Instrumento/Voz", "Grito recortado",                    { { autoDetect, 1 }, { maxBoost, 9 }, { output, -8 }, { soft, 40 } }),
        P ("Instrumento/Voz", "Previo saturado",                    { { autoDetect, 1 }, { maxBoost, 6 }, { output, -6 }, { soft, 70 } }),
        P ("Instrumento/Bombo", "Bombo recortado",                  { { autoDetect, 1 }, { maxBoost, 9 }, { output, -8 }, { soft, 20 } }),
        P ("Instrumento/Bombo", "Recorte ligero",                   { { autoDetect, 1 }, { maxBoost, 4 }, { output, -4 }, { soft, 15 } }),
        P ("Instrumento/Bombo", "Interfaz saturada",                { { autoDetect, 1 }, { maxBoost, 8 }, { output, -7 }, { soft, 50 } }),
        P ("Instrumento/Caja", "Caja recortada",                    { { autoDetect, 1 }, { maxBoost, 9 }, { output, -8 }, { soft, 20 } }),
        P ("Instrumento/Caja", "Recorte ligero",                    { { autoDetect, 1 }, { maxBoost, 4 }, { output, -4 }, { soft, 15 } }),
        P ("Instrumento/Caja", "Micro saturado",                    { { autoDetect, 1 }, { maxBoost, 8 }, { output, -7 }, { soft, 55 } }),
        P ("Instrumento/Diálogo de cine", "Grito recortado",        { { autoDetect, 1 }, { maxBoost, 9 }, { output, -8 }, { soft, 40 } }),
        P ("Instrumento/Diálogo de cine", "Grabadora de campo",     { { autoDetect, 1 }, { maxBoost, 8 }, { output, -8 }, { soft, 50 } }),
        P ("Instrumento/Diálogo de cine", "Petaca saturada",        { { autoDetect, 1 }, { maxBoost, 6 }, { output, -6 }, { soft, 65 } }),
        P ("Tarea/Recorte digital", "Automático",                   { { autoDetect, 1 }, { maxBoost, 6 }, { output, -6 }, { soft, 20 } }),
        P ("Tarea/Recorte digital", "Automático suave (poco recorte)", { { autoDetect, 1 }, { maxBoost, 3 }, { output, -3 }, { soft, 10 } }),
        P ("Tarea/Recorte digital", "Recorte fuerte",               { { autoDetect, 1 }, { maxBoost, 10 }, { output, -9 }, { soft, 30 } }),
        P ("Tarea/Recorte analógico", "Previo saturado (recorte blando)", { { autoDetect, 1 }, { maxBoost, 6 }, { output, -6 }, { soft, 70 } }),
        P ("Tarea/Recorte analógico", "Grabadora de campo",         { { autoDetect, 1 }, { maxBoost, 8 }, { output, -8 }, { soft, 50 } }),
        P ("Tarea/Recorte analógico", "Cinta saturada",             { { autoDetect, 1 }, { maxBoost, 5 }, { output, -5 }, { soft, 85 } }),
        P ("Tarea/Techo manual", "Recorte a -1 dBFS",               { { threshold, -1 }, { maxBoost, 6 }, { output, -6 } }),
        P ("Tarea/Techo manual", "Recorte a -3 dBFS",               { { threshold, -3 }, { maxBoost, 6 }, { output, -4 } }),
        P ("Tarea/Techo manual", "Recorte a -6 dBFS",               { { threshold, -6 }, { maxBoost, 6 }, { output, -1 } }),
    };
}

// ============================================================================
//  Reparador con retardo: se detectan tramos en la entrada y se reconstruyen
//  mientras siguen dentro de la linea de retardo.
// ============================================================================
struct DeclipChannel
{
    static constexpr int size = 1024, latency = 512, order = 24, ctxMax = 192, maxRun = latency - ctxMax - 16;
    std::array<float, size> buf {};
    struct Pending { int start = 0, len = 0, ctx = 0; long long readyAt = 0; float sign = 1; };
    std::array<Pending, 16> queue {};
    int qn = 0, w = 0, runStart = -1, runLen = 0;
    long long clock = 0;
    float runSign = 1;

    void reset() { buf.fill (0); w = 0; runStart = -1; runLen = 0; qn = 0; clock = 0; }
    float& at (int idx) { return buf[(size_t) ((idx % size + size) % size)]; }
    static int ctxFor (int len) { return juce::jlimit (2 * order + 8, ctxMax, 3 * len); }

    // Devuelve true si se reparo un tramo
    bool push (float x, float& out, float thrLin, float tol, float maxLin, bool enabled)
    {
        at (w) = x;
        const bool clipped = enabled && std::abs (x) >= thrLin * (1.0f - 0.02f * tol - 1e-4f);
        bool repaired = false;
        auto endRun = [&]
        {
            if (runLen >= 1 && runLen <= maxRun && qn < (int) queue.size())
            {
                const int c = ctxFor (runLen);
                queue[(size_t) qn++] = { runStart, runLen, c, clock + c, runSign };
            }
            runLen = 0;
        };
        if (clipped && runLen > 0 && (x > 0) != (runSign > 0)) endRun();
        if (clipped)
        {
            if (runLen == 0) { runStart = w; runSign = x > 0 ? 1.0f : -1.0f; }
            ++runLen;
        }
        else if (runLen > 0) endRun();
        if (runLen > maxRun) runLen = maxRun + 1;   // demasiado largo: no se toca

        // se reparan en orden: cada tramo usa como contexto los ya reparados
        while (qn > 0 && clock >= queue[0].readyAt)
        {
            const auto q = queue[0];
            for (int k = 1; k < qn; ++k) queue[(size_t) (k - 1)] = queue[(size_t) k];
            --qn;
            repair (q.start, q.len, q.sign, q.ctx, thrLin, maxLin);
            repaired = true;
        }
        out = at (w - latency);
        w = (w + 1) % size;
        ++clock;
        return repaired;
    }

    void repair (int s, int len, float sign, int ctx, float thrLin, float maxLin)
    {
        // posiciones absolutas "desenrolladas" para el interpolador
        const long S = s < w ? s : s - size;   // posicion continua aunque el anillo haya dado la vuelta
        const long E = S + len - 1;
        std::vector<double> fillv ((size_t) len, 0.0);
        const bool ok = arint::fill (S, E, order, ctx,
            [this] (long i) { return (double) at ((int) i); },
            [&] (long i, double v) { fillv[(size_t) (i - S)] = v; });
        for (int i = 0; i < len; ++i)
        {
            float& smp = at ((int) S + i);
            double y = ok ? fillv[(size_t) i] * sign : (double) std::abs (smp);
            // Solo hacia fuera del techo y sin pasar de la reconstruccion maxima
            const double mag = juce::jlimit ((double) std::abs (smp), (double) thrLin * maxLin, y);
            smp = (float) (sign * mag);
        }
    }
};

class TechoProcessor : public hs::PluginBase
{
public:
    TechoProcessor() : PluginBase (techoLayout(), "Techo", techoPresets(), "Karman CP") {}

    int currentLatency() const override { return DeclipChannel::latency; }
    void prepare (double, int, int) override { resetState(); }
    void resetState() override { outPrev = -1.0f; for (auto& c : ch) c.reset(); autoPeak = 0; histDecay = 0; for (auto& h : hist) h = 0; }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        const bool aut = bv (ids::autoDetect);
        const float manual = (float) dyn::dbToGain (v (ids::threshold));
        const float tol = v (ids::soft) / 100.0f;
        const float maxLin = (float) dyn::dbToGain (v (ids::maxBoost));
        const float outG = (float) dyn::dbToGain (v (ids::output));
        if (outPrev < 0.0f) outPrev = outG;   // la salida va de la ganancia anterior a la nueva dentro del bloque (sin clic)

        // Techo automatico: pico que se mantiene (cae muy despacio) y solo si
        // muchas muestras se amontonan junto a el
        float blockPeak = 0;
        for (int c = 0; c < nCh; ++c) blockPeak = std::max (blockPeak, buffer.getMagnitude (c, 0, n));
        autoPeak = std::max (blockPeak, autoPeak * (float) std::pow (0.5, n / (4.0 * fs)));
        int near = 0, total = 0;
        if (aut && autoPeak > 1e-4f)
            for (int c = 0; c < nCh; ++c)
            {
                const float* x = buffer.getReadPointer (c);
                for (int i = 0; i < n; ++i) { const float a = std::abs (x[i]); if (a > 0.1f * autoPeak) { ++total; if (a >= autoPeak * 0.995f) ++near; } }
            }
        clipShare = 0.98f * clipShare + 0.02f * (total > 0 ? (float) near / (float) total : 0.0f);
        const bool autoActive = aut && clipShare > 0.004f;
        const float thrLin = aut ? (autoActive ? autoPeak * 0.995f : 10.0f) : (manual > 0.9999f ? 10.0f : manual);
        currentThreshold = thrLin < 2.0f ? (float) dyn::gainToDb (thrLin) : 1.0f;

        for (int c = 0; c < nCh; ++c)
        {
            float* x = buffer.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                float out;
                if (ch[(size_t) c].push (x[i], out, thrLin, tol, maxLin, thrLin < 2.0f)) { ++repairsTotal; markRepair = true; }
                x[i] = out * (outPrev + (outG - outPrev) * (float) (i + 1) / (float) n);
                if (c == 0)
                {
                    const float a = std::abs (out);
                    accMax = std::max (accMax, a);
                    if (++accN >= hop()) { wave.push ({ accMax, markRepair ? 1.0f : 0.0f }); accMax = 0; accN = 0; markRepair = false; }
                }
            }
        }
        outPrev = outG;
    }

    struct Col { float peak = 0, repaired = 0; };
    hs::ScopeRing<Col, 400> wave;
    std::atomic<int> repairsTotal { 0 };
    std::atomic<float> currentThreshold { 1.0f };
    std::array<float, 64> hist {};
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Karman CP"; }

private:
    int hop() const { return juce::jmax (32, (int) (fs * 0.008)); }
    std::array<DeclipChannel, 2> ch;
    float autoPeak = 0, clipShare = 0, accMax = 0, histDecay = 0, outPrev = -1.0f;
    int accN = 0;
    bool markRepair = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TechoProcessor)
};

// ============================================================================
class TechoDisplay : public juce::Component, private juce::Timer
{
public:
    explicit TechoDisplay (TechoProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); }
    ~TechoDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("FORMA DE ONDA · LO QUE PASA LA LÍNEA DE KÁRMÁN ES LO RECUPERADO"), title, juce::Justification::centredLeft);
        {
            auto lg = title.withTrimmedRight (40);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (juce::Colour (0xfff2a33a)); g.drawText (T ("■ RECUPERADO"), lg.removeFromRight (110), juce::Justification::centredRight);
            g.setColour (theme::paper.withAlpha (0.7f)); g.drawText (T ("■ ORIGINAL"), lg.removeFromRight (90), juce::Justification::centredRight);
            g.setColour (theme::bandColour (3)); g.drawText (T ("— TECHO"), lg.removeFromRight (80), juce::Justification::centredRight);
        }
        a.removeFromTop (6);
        auto plot = a.withTrimmedRight (40).withTrimmedBottom (4);
        const float mid = plot.getCentreY(), hh = plot.getHeight() * 0.5f;
        // escala: 0 dBFS a 80 % de la altura (los picos reconstruidos pueden pasar)
        auto yv = [&] (float lin) { return juce::jmin (hh, lin * hh * 0.8f); };
        g.setFont (theme::font (9.5f, 600));
        for (float db : { 0.0f, -6.0f, -12.0f })
        {
            const float lin = (float) dyn::dbToGain (db);
            g.setColour (theme::paper.withAlpha (0.07f));
            g.drawHorizontalLine ((int) (mid - yv (lin)), plot.getX(), plot.getRight());
            g.drawHorizontalLine ((int) (mid + yv (lin)), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (plot.getRight() + 4, mid - yv (lin) - 6, 34, 12), juce::Justification::centredLeft);
        }
        const int N = 400;
        const float dx = plot.getWidth() / (float) N;
        const float thrDb = proc.currentThreshold.load();
        const bool hasCeil = thrDb < 0.5f;
        const float thrLin = hasCeil ? (float) dyn::dbToGain (thrDb) : 10.0f;
        // por encima del techo: el espacio (negro con estrellas), a los dos lados
        if (hasCeil)
        {
            const float ty = mid - yv (thrLin), by = mid + yv (thrLin);
            for (auto band : { juce::Rectangle<float> (plot.getX(), plot.getY() - 4, plot.getWidth(), ty - plot.getY() + 4),
                               juce::Rectangle<float> (plot.getX(), by, plot.getWidth(), plot.getBottom() + 4 - by) })
            {
                if (band.getHeight() <= 1) continue;
                juce::ColourGradient sg (juce::Colour (0xff050d18), 0, band.getY(), juce::Colour (0xff0b1e33), 0, band.getBottom(), false);
                if (band.getY() > mid) sg = juce::ColourGradient (juce::Colour (0xff0b1e33), 0, band.getY(), juce::Colour (0xff050d18), 0, band.getBottom(), false);
                g.setGradientFill (sg); g.fillRect (band);
                g.setColour (theme::paper.withAlpha (0.5f));
                for (int k = 0; k < 40; ++k)
                {
                    const float sx = band.getX() + std::fmod (k * 97.31f, band.getWidth()), sy = band.getY() + std::fmod (k * 13.7f, band.getHeight());
                    const float sz = (k % 5 == 0) ? 2.0f : 1.2f;
                    g.fillEllipse (sx, sy, sz, sz);
                }
            }
        }
        // entre las dos lineas: la atmosfera
        if (hasCeil)
        {
            auto atm = juce::Rectangle<float> (plot.getX(), mid - yv (thrLin), plot.getWidth(), 2 * yv (thrLin));
            juce::ColourGradient ag (juce::Colour (0xff2b5d86).withAlpha (0.55f), 0, atm.getY(), juce::Colour (0xff2b5d86).withAlpha (0.25f), 0, mid, false);
            ag.isRadial = false; g.setGradientFill (ag); g.fillRect (atm.withBottom (mid));
            juce::ColourGradient ag2 (juce::Colour (0xff2b5d86).withAlpha (0.25f), 0, mid, juce::Colour (0xff2b5d86).withAlpha (0.55f), 0, atm.getBottom(), false);
            g.setGradientFill (ag2); g.fillRect (atm.withTop (mid));
        }
        if (hasCeil)   // rotulo bajo la onda: los datos mandan
        {
            g.setFont (theme::font (9.0f, 800, 0.16f));
            auto tag = juce::Rectangle<float> (plot.getRight() - 150, mid - yv (thrLin) - 20, 140, 16);
            g.setColour (theme::bandColour (3).withAlpha (0.9f)); g.drawText (T ("LÍNEA DE KÁRMÁN"), tag, juce::Justification::centredRight);
        }
        // onda: en gris lo original; en naranja solo lo recuperado por encima del techo
        const juce::Colour kRescued (0xfff2a33a);
        for (int i = 0; i < N; ++i)
        {
            const auto& c = proc.wave.ago (N - 1 - i);
            const float px = plot.getX() + i * dx, w = std::max (1.0f, dx - 0.4f);
            const float base = (c.repaired > 0.5f && hasCeil) ? std::min (c.peak, thrLin) : c.peak;
            const float hb = yv (base);
            g.setColour (theme::paper.withAlpha (0.55f));
            g.fillRect (px, mid - hb, w, 2 * hb);
            if (c.repaired > 0.5f && hasCeil && c.peak > thrLin)
            {
                const float ht = yv (c.peak);
                g.setColour (kRescued.withAlpha (0.25f)); g.fillRect (px - 1, mid - ht - 2, w + 2, ht - hb + 2); g.fillRect (px - 1, mid + hb, w + 2, ht - hb + 2);
                g.setColour (kRescued); g.fillRect (px, mid - ht, w, ht - hb); g.fillRect (px, mid + hb, w, ht - hb);
            }
        }
        if (hasCeil)
        {
            const float lin = thrLin;
            g.setColour (theme::bandColour (3));
            g.drawLine (plot.getX(), mid - yv (lin), plot.getRight(), mid - yv (lin), 1.6f);
            g.drawLine (plot.getX(), mid + yv (lin), plot.getRight(), mid + yv (lin), 1.6f);

        }
        g.setColour (theme::paper.withAlpha (0.85f));
        g.setFont (theme::font (10.0f, 700, 0.12f));
        juce::String st = thrDb < 0.5f ? T ("TECHO ") + heq::theme::num (thrDb, 1) + " dBFS" : T ("SIN RECORTE DETECTADO");
        st << T ("   ·   TRAMOS REPARADOS: ") << proc.repairsTotal.load();
        g.drawText (st, plot.reduced (8, 4).removeFromTop (16), juce::Justification::centredLeft);
    }

private:
    void timerCallback() override { repaint(); }
    TechoProcessor& proc;
    juce::Image plane;
};

class TechoPanel : public vintage::ModePanel
{
public:
    explicit TechoPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        aut = toggle (ids::autoDetect, T ("TECHO AUTOMÁTICO"), kAccent, T ("Busca solo el nivel donde la señal se quedó recortada"));
        thr = knob (ids::threshold, T ("TECHO"), theme::bandColour (2), T ("Nivel del recorte, en modo manual. A 0 dB no hace nada"));
        tol = knob (ids::soft, T ("TOLERANCIA"), kAccent, T ("Súbela si el recorte fue analógico (blando): toma también muestras un poco por debajo del techo"));
        mx = knob (ids::maxBoost, T ("RECONSTRUCCIÓN"), kAccent, T ("Cuánto puede sobrepasar el pico reconstruido al techo original"));
        out = knob (ids::output, T ("SALIDA"), theme::bandColour (4), T ("Baja la salida para que los picos reconstruidos no vuelvan a recortar"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("DETECCIÓN"), theme::bandColour (2));
        ui::paintGroup (g, g2, T ("RECONSTRUCCIÓN"), kAccent);
        ui::paintGroup (g, g3, T ("SALIDA"), theme::bandColour (4));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.42f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.36f)); p.removeFromLeft (12); g3 = p;
        { auto r = g1.reduced (10, 14).withTrimmedTop (4); aut->button.setBounds (r.removeFromTop (30).reduced (6, 0)); r.removeFromTop (6);
          const int w = r.getWidth() / 2; place (r.removeFromLeft (w), thr); place (r, tol); }
        { auto r = g2.reduced (10, 14).withTrimmedTop (10); place (r, mx); }
        { auto r = g3.reduced (10, 14).withTrimmedTop (10); place (r, out); }
    }
private:
    Toggle* aut {}; Knob* thr {}, * tol {}, * mx {}, * out {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* TechoProcessor::createEditor()
{
    return new hs::ShellEditor (*this, T ("KÁRMÁN CP"),
        [this] { return T ("LATENCIA ") + heq::theme::num (1000.0 * DeclipChannel::latency / fs, 1) + " ms"; },
        std::make_unique<TechoDisplay> (*this), std::make_unique<TechoPanel> (apvts), 960, 640, 240);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TechoProcessor(); }
#endif
