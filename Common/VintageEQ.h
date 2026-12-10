#pragma once

// ============================================================================
//  Piezas comunes de los modos "vintage" de Vuelo EQ (Pulso, Lancaster...):
//  cadena de biquads con interpolacion de coeficientes, saturacion
//  sobremuestreada, pantalla de curva y ayudas para los paneles.
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "FilterDesign.h"
#include "BrandUI.h"
#include "SpectrumPair.h"

namespace vintage
{
namespace ui = hb::ui;
namespace theme = heq::theme;
using ui::T;

constexpr int kMaxSections = 10;
using Sections = std::array<heq::BiquadCoeffs, kMaxSections>;   // por defecto: identidad

inline double magnitudeDb (const Sections& c, double f, double fs)
{
    const double w = 2.0 * juce::MathConstants<double>::pi * f / fs;
    double m = 1.0;
    for (auto& s : c) m *= std::abs (heq::responseAt (s, w));
    return 20.0 * std::log10 (std::max (m, 1.0e-9));
}

inline double omega (double f, double fs) { return 2.0 * juce::MathConstants<double>::pi * std::min (f, 0.47 * fs) / fs; }

// Filtros de primer orden (transformada bilineal)
inline heq::BiquadCoeffs firstOrderHP (double w)
{
    const double k = std::tan (0.5 * w);
    heq::BiquadCoeffs c;
    c.b0 = 1.0 / (1.0 + k); c.b1 = -c.b0; c.b2 = 0.0; c.a1 = (k - 1.0) / (k + 1.0); c.a2 = 0.0;
    return c;
}

inline heq::BiquadCoeffs firstOrderLP (double w)
{
    const double k = std::tan (0.5 * w);
    heq::BiquadCoeffs c;
    c.b0 = k / (1.0 + k); c.b1 = c.b0; c.b2 = 0.0; c.a1 = (k - 1.0) / (k + 1.0); c.a2 = 0.0;
    return c;
}

// ---------------------------------------------------------------------------
//  Cadena de secciones. Los coeficientes se interpolan en tramos de 32
//  muestras para que mover un mando no produzca chasquidos.
// ---------------------------------------------------------------------------
class ChainProcessor
{
public:
    void reset (const Sections& s)
    {
        current = s;
        for (auto& ch : f)
            for (int k = 0; k < kMaxSections; ++k) { ch[(size_t) k].reset(); ch[(size_t) k].c = s[(size_t) k]; }
        xfLeft = 0;
    }

    // Cambios pequenos (mover un mando): coeficientes interpolados cada 32 muestras.
    // Saltos grandes (encender/apagar un filtro, cambiar de frecuencia fija o de
    // modelo): el filtro anterior sigue sonando y se funde con el nuevo en 5 ms,
    // porque cambiar de golpe los coeficientes de un filtro en marcha da un clic.
    void process (float* const* chans, int nCh, int n, const Sections& target)
    {
        double jump = 0;
        for (int k = 0; k < kMaxSections; ++k)
        {
            const auto& a = current[(size_t) k]; const auto& b = target[(size_t) k];
            jump = std::max ({ jump, std::abs (a.b0 - b.b0), std::abs (a.b1 - b.b1), std::abs (a.b2 - b.b2), std::abs (a.a1 - b.a1), std::abs (a.a2 - b.a2) });
        }
        if (jump > 0.25 && xfLeft == 0)
        {
            old = f;   // el filtro anterior con su estado, para el fundido
            for (auto& ch : f) for (int k = 0; k < kMaxSections; ++k) ch[(size_t) k].c = target[(size_t) k];
            xfLen = xfLeft = 256;
            current = target;   // los coeficientes que de verdad tiene el filtro nuevo
        }
        if (xfLeft > 0)
        {
            int left = xfLeft;
            for (int ch = 0; ch < nCh; ++ch)
            {
                float* x = chans[ch]; auto& fn = f[(size_t) ch]; auto& fo = old[(size_t) ch];
                left = xfLeft;
                for (int i = 0; i < n; ++i)
                {
                    double vn = x[i], vo = x[i];
                    for (auto& b : fn) vn = b.process (vn);
                    if (left > 0)
                    {
                        for (auto& b : fo) vo = b.process (vo);
                        const double t = 1.0 - (double) left / xfLen, w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t);
                        x[i] = (float) (vo + w * (vn - vo)); --left;
                    }
                    else x[i] = (float) vn;
                }
            }
            xfLeft = left;
            // si el mando sigue moviendose durante el fundido, "current" sigue siendo lo que suena
            // (el destino del salto) y en el siguiente bloque se interpola desde ahi hasta el nuevo valor
            return;
        }
        // tramos de 8 muestras: con 32 se oian pequenos saltos al mover deprisa una ganancia grande
        constexpr int kSub = 8;
        const int nSub = juce::jmax (1, (n + kSub - 1) / kSub);
        for (int sub = 0, pos = 0; pos < n; ++sub, pos += kSub)
        {
            const int len = juce::jmin (kSub, n - pos);
            const double a = (double) (sub + 1) / nSub;
            for (int k = 0; k < kMaxSections; ++k)
            {
                const auto& c0 = current[(size_t) k];
                const auto& c1 = target[(size_t) k];
                heq::BiquadCoeffs c;
                c.b0 = c0.b0 + a * (c1.b0 - c0.b0); c.b1 = c0.b1 + a * (c1.b1 - c0.b1); c.b2 = c0.b2 + a * (c1.b2 - c0.b2);
                c.a1 = c0.a1 + a * (c1.a1 - c0.a1); c.a2 = c0.a2 + a * (c1.a2 - c0.a2);
                for (int ch = 0; ch < nCh; ++ch) f[(size_t) ch][(size_t) k].c = c;
            }
            for (int ch = 0; ch < nCh; ++ch)
            {
                float* x = chans[ch] + pos;
                auto& fs = f[(size_t) ch];
                for (int i = 0; i < len; ++i)
                {
                    double v = x[i];
                    for (auto& b : fs) v = b.process (v);
                    x[i] = (float) v;
                }
            }
        }
        current = target;
    }

private:
    std::array<std::array<heq::Biquad, kMaxSections>, 2> f {}, old {};
    int xfLeft = 0, xfLen = 256;
    Sections current {};
};

// ---------------------------------------------------------------------------
//  Saturacion: tanh desplazada y normalizada (pendiente 1 en el origen, asi
//  que con senal baja no cambia el nivel), mezclada segun la cantidad.
//  bias alto = mas armonicos pares (valvula); bajo = mas impares (transistor).
//  Sin ruido de hardware.
// ---------------------------------------------------------------------------
class Saturation
{
public:
    // Calidad: Eco = sobremuestreo x2, Alta = x4 (menos aliasing, algo mas de CPU y latencia)
    void prepare (double fs, int maxBlock, int nCh)
    {
        for (int k = 0; k < 2; ++k)
        {
            osq[k] = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) juce::jmax (1, nCh), (size_t) (k + 1),
                        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
            osq[k]->initProcessing ((size_t) maxBlock);
            twq[k] = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) juce::jmax (1, nCh), (size_t) (k + 1),
                        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
            twq[k]->initProcessing ((size_t) maxBlock);
        }
        os = osq[hq ? 1 : 0].get(); tw = twq[hq ? 1 : 0].get();
        sampleRate = fs;
        dryCopy.setSize (2, juce::jmax (32, maxBlock));
        dcCoeff = std::exp (-2.0 * juce::MathConstants<double>::pi * 8.0 / ((hq ? 4.0 : 2.0) * fs));
        active = false;
    }
    void setHighQuality (bool h)
    {
        if (h == hq) return;
        hq = h; active = false; mixPos = 0.0f;
        if (osq[hq ? 1 : 0]) { os = osq[hq ? 1 : 0].get(); tw = twq[hq ? 1 : 0].get(); }
        dcCoeff = std::exp (-2.0 * juce::MathConstants<double>::pi * 8.0 / ((hq ? 4.0 : 2.0) * sampleRate));
    }

    // Para mezclas en paralelo: pasa la senal seca por un sobremuestreador gemelo (sin
    // procesar) para que llegue con el mismo retraso y la misma fase que la saturada.
    // Sin esto, seco + saturado se cancelaban en agudos (filtro peine: unas 3 muestras).
    // Llamar justo despues de process() con un bloque del mismo tamano.
    void alignDry (juce::dsp::AudioBlock<float> dryBlock)
    {
        if (! ran || tw == nullptr) return;
        tw->processSamplesUp (dryBlock);
        tw->processSamplesDown (dryBlock);
    }

    int latencySamples() const { return os != nullptr ? juce::roundToInt (os->getLatencyInSamples()) : 0; }
    int latencySamples (bool h) const { auto* o = osq[h ? 1 : 0].get(); return o != nullptr ? juce::roundToInt (o->getLatencyInSamples()) : 0; }

    // Al encender o apagar la saturacion se funde (10 ms) entre la senal limpia y la saturada:
    // el sobremuestreo cambia un poco la fase, y sin fundido se oia un salto.
    void process (juce::dsp::AudioBlock<float> block, float amount, double bias, double maxDrive = 3.0)
    {
        const bool want = amount > 0.0005f;
        ran = false;
        if (os == nullptr || (! want && ! active)) { active = false; mixPos = 0.0f; return; }
        ran = true;
        if (! active) { os->reset(); if (tw != nullptr) tw->reset(); for (auto& v : dcX) v = 0; for (auto& v : dcY) v = 0; active = true; mixPos = 0.0f; aPrev = -1.0; }
        const size_t n = block.getNumSamples(), nc = juce::jmin ((size_t) 2, block.getNumChannels());
        const bool fading = want ? mixPos < 1.0f : true;
        if (fading)
            for (size_t c = 0; c < nc; ++c)
                if ((int) n <= dryCopy.getNumSamples()) dryCopy.copyFrom ((int) c, 0, block.getChannelPointer (c), (int) n);
        const double a = want ? (double) amount : juce::jmax ((double) amount, lastAmount);
        // la cantidad va de la del bloque anterior a la nueva muestra a muestra: mover el mando
        // de saturacion a saltos por bloque daba clics
        if (aPrev < 0.0) aPrev = a;
        const bool moving = std::abs (a - aPrev) > 1.0e-6;
        double drive = 0.6 + (maxDrive - 0.6) * a;
        double t = std::tanh (drive * bias), norm = 1.0 / (drive * (1.0 - t * t));
        auto up = os->processSamplesUp (block);
        for (size_t c = 0; c < up.getNumChannels() && c < 2; ++c)
        {
            auto* x = up.getChannelPointer (c);
            const size_t ns = up.getNumSamples();
            double ai = a;
            for (size_t i = 0; i < ns; ++i)
            {
                if (moving)
                {
                    ai = aPrev + (a - aPrev) * (double) (i + 1) / (double) ns;
                    drive = 0.6 + (maxDrive - 0.6) * ai;
                    t = std::tanh (drive * bias); norm = 1.0 / (drive * (1.0 - t * t));
                }
                const double in = x[i];
                const double v = (std::tanh (drive * (in + bias)) - t) * norm;
                const double y = v - dcX[c] + dcCoeff * dcY[c];
                dcX[c] = v; dcY[c] = y;
                x[i] = (float) (in + ai * (y - in));
            }
        }
        aPrev = a;
        os->processSamplesDown (block);
        if (want) lastAmount = amount;
        if (fading && (int) n <= dryCopy.getNumSamples())
        {
            const float step = 1.0f / (float) juce::jmax (1.0, 0.01 * sampleRate), target = want ? 1.0f : 0.0f;
            float m = mixPos;
            for (size_t i = 0; i < n; ++i)
            {
                m = target > m ? std::min (target, m + step) : std::max (target, m - step);
                for (size_t c = 0; c < nc; ++c)
                {
                    auto* y = block.getChannelPointer (c);
                    y[i] = m * y[i] + (1.0f - m) * dryCopy.getSample ((int) c, (int) i);
                }
            }
            mixPos = m;
            if (! want && mixPos <= 0.0f) active = false;
        }
    }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> osq[2], twq[2];
    juce::dsp::Oversampling<float>* os = nullptr;
    juce::dsp::Oversampling<float>* tw = nullptr;
    bool ran = false;
    double dcCoeff = 0.999, dcX[2] {}, dcY[2] {}, sampleRate = 48000.0;
    bool active = false, hq = false;
    float mixPos = 0.0f;
    double lastAmount = 0.0, aPrev = -1.0;
    juce::AudioBuffer<float> dryCopy;
};

// ---------------------------------------------------------------------------
//  Pantalla de curva: respuesta total en blanco y la aportacion de cada parte
//  (graves, medios, agudos...) en su color.
// ---------------------------------------------------------------------------
struct CurvePart { std::vector<int> sections; juce::Colour colour; juce::String label; };

class CurveView : public juce::Component, private juce::Timer
{
public:
    CurveView (std::function<Sections()> getter, std::vector<CurvePart> partList, double rangeDb = 20.0)
        : get (std::move (getter)), parts (std::move (partList)), range (rangeDb)
    {
        planeImage = theme::plane();
        setOpaque (true);
        startTimerHz (30);
    }

    ~CurveView() override { stopTimer(); }

    // Espectro de entrada/salida bajo la curva, con lo que se suma y se resta
    void setAnalyzers (AnalyzerFifo* preFifo, AnalyzerFifo* postFifo, std::function<double()> sampleRate)
    {
        pre = preFifo; post = postFifo; fsFn = std::move (sampleRate);
        if (pre != nullptr && spectrum == nullptr) spectrum = std::make_unique<hs::SpectrumPair>();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        juce::ColourGradient bg (theme::displayTop(), 0, 0, theme::displayBottom(), 0, r.getHeight(), false);
        g.setGradientFill (bg);
        g.fillRect (r);

        if (planeImage.isValid())
        {
            const float s = r.getHeight() * 0.8f;
            g.setOpacity (heq::theme::kSceneOpacity);
            g.drawImage (planeImage, juce::Rectangle<float> (s * 1.4f, s).withCentre (r.getCentre()), juce::RectanglePlacement::centred);
            g.setOpacity (1.0f);
        }

        plot = r.reduced (14, 10).withTrimmedBottom (18).withTrimmedRight (30);

        g.setFont (theme::font (10.0f, 600, 0.05f));
        for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            const float x = xOf (f);
            g.setColour (theme::paper.withAlpha (0.08f));
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
            g.setColour (theme::paper.withAlpha (0.5f));
            const auto s = f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f);
            g.drawText (s, juce::Rectangle<float> (x - 20, plot.getBottom() + 3, 40, 14), juce::Justification::centred);
        }
        const int step = range > 15 ? 6 : 3;
        for (int db = -(int) range + 2; db <= (int) range - 2; ++db)
        {
            if (db % step != 0) continue;
            const float y = yOf (db);
            g.setColour (theme::paper.withAlpha (db == 0 ? 0.25f : 0.08f));
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.5f));
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (plot.getRight() + 2, y - 7, 28, 14), juce::Justification::centredLeft);
        }

        if (spectrum != nullptr)
        {
            spectrum->paint (g, plot, fsFn ? fsFn() : 48000.0, [this] (float x) { return fOf (x); },
                             theme::paper, theme::paper, 0.0, -96.0, true);
            hs::paintDiffLegend (g, juce::Rectangle<float> (plot.getX() + 8.0f, plot.getBottom() - 18.0f, 160.0f, 14.0f),
                                 theme::paper.withAlpha (0.7f));
        }

        const double fs = 48000.0;
        const auto c = get();

        for (auto& part : parts)
        {
            Sections only {};
            for (int k : part.sections) only[(size_t) k] = c[(size_t) k];
            juce::Path p;
            bool flat = true, first = true;
            for (float x = plot.getX(); x <= plot.getRight(); x += 2)
            {
                const double db = magnitudeDb (only, fOf (x), fs);
                if (std::abs (db) > 0.05) flat = false;
                const float y = yOf (db);
                if (first) { p.startNewSubPath (x, y); first = false; } else p.lineTo (x, y);
            }
            if (flat) continue;
            juce::Path fill (p);
            fill.lineTo (plot.getRight(), yOf (0)); fill.lineTo (plot.getX(), yOf (0)); fill.closeSubPath();
            g.setColour (part.colour.withAlpha (0.16f));
            g.fillPath (fill);
            g.setColour (part.colour.withAlpha (0.7f));
            g.strokePath (p, juce::PathStrokeType (1.4f));
        }

        juce::Path total;
        bool first = true;
        for (float x = plot.getX(); x <= plot.getRight(); x += 1.5f)
        {
            const float y = yOf (magnitudeDb (c, fOf (x), fs));
            if (first) { total.startNewSubPath (x, y); first = false; } else total.lineTo (x, y);
        }
        g.setColour (theme::paper.withAlpha (0.25f));
        g.strokePath (total, juce::PathStrokeType (5.0f));
        g.setColour (theme::paper);
        g.strokePath (total, juce::PathStrokeType (2.2f));

        // Etiquetas de las partes repartidas a lo ancho
        g.setFont (theme::font (10.0f, 700, 0.18f));
        const int n = (int) parts.size();
        for (int i = 0; i < n; ++i)
        {
            auto just = i == 0 ? juce::Justification::centredLeft : (i == n - 1 ? juce::Justification::centredRight : juce::Justification::centred);
            auto area = plot.withHeight (20).reduced (8, 0);
            if (n > 2 && i > 0 && i < n - 1)
            {
                const float w = plot.getWidth() / (float) (n - 1);
                area = juce::Rectangle<float> (plot.getX() + w * i - 60, plot.getY(), 120, 20);
            }
            g.setColour (parts[(size_t) i].colour);
            g.drawText (parts[(size_t) i].label, area, just);
        }
    }

private:
    void timerCallback() override
    {
        if (spectrum != nullptr && pre != nullptr && post != nullptr)
        {
            spectrum->update (*pre, *post);
            repaint();
            return;
        }
        const auto c = get();
        if (std::memcmp (&c, &last, sizeof (Sections)) != 0) { last = c; repaint(); }
    }

    AnalyzerFifo* pre = nullptr, * post = nullptr;
    std::function<double()> fsFn;
    std::unique_ptr<hs::SpectrumPair> spectrum;

    float xOf (double f) const { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); }
    double fOf (float x) const { return 20.0 * std::pow (1000.0, (double) ((x - plot.getX()) / plot.getWidth())); }
    float yOf (double db) const { return plot.getCentreY() - (float) (db / range) * plot.getHeight() * 0.5f; }

    std::function<Sections()> get;
    std::vector<CurvePart> parts;
    double range;
    juce::Image planeImage;
    juce::Rectangle<float> plot;
    Sections last {};
};

// ---------------------------------------------------------------------------
//  Ayudas para los paneles de mandos
// ---------------------------------------------------------------------------

// Desplegable enlazado a un parametro de indice; las opciones (frecuencias)
// las pone el panel y pueden cambiar segun el modelo elegido.
class IndexCombo : public juce::ComboBox
{
public:
    explicit IndexCombo (juce::RangedAudioParameter& p)
        : attachment (p, [this] (float v) { setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification); })
    {
        onChange = [this] { if (getSelectedId() > 0) attachment.setValueAsCompleteGesture ((float) (getSelectedId() - 1)); };
    }

    void setItems (const juce::StringArray& items)
    {
        if (items == current) return;
        current = items;
        clear (juce::dontSendNotification);
        addItemList (items, 1);
        attachment.sendInitialUpdate();
    }

    // Lista larga con apartados (p. ej. las afinaciones por instrumento): el indice sigue siendo el del parametro
    void setGroupedItems (const std::vector<std::pair<juce::String, juce::String>>& items)
    {
        clear (juce::dontSendNotification);
        juce::String last;
        for (size_t i = 0; i < items.size(); ++i)
        {
            if (items[i].first != last && items[i].first.isNotEmpty()) { addSectionHeading (items[i].first); last = items[i].first; }
            addItem (items[i].second, (int) i + 1);
        }
        attachment.sendInitialUpdate();
    }

private:
    juce::ParameterAttachment attachment;
    juce::StringArray current;
};

class ModePanel : public juce::Component
{
public:
    explicit ModePanel (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

protected:
    struct Knob  { juce::Slider slider; juce::Label label; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; };
    struct Combo { std::unique_ptr<IndexCombo> box; juce::Label label; };
    struct Toggle { juce::ToggleButton button; std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att; };

    Knob* knob (const juce::String& id, const juce::String& label, juce::Colour col, const juce::String& tip)
    {
        auto& k = knobs.emplace_back (std::make_unique<Knob>());
        ui::setupKnob (k->slider, col, 70);
        ui::setupLabel (k->label, label);
        k->slider.setTooltip (tip);
        addAndMakeVisible (k->slider);
        addAndMakeVisible (k->label);
        k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, k->slider);
        return k.get();
    }

    Combo* combo (const juce::String& id, const juce::String& label, const juce::String& tip)
    {
        auto& c = combos.emplace_back (std::make_unique<Combo>());
        c->box = std::make_unique<IndexCombo> (*apvts.getParameter (id));
        ui::setupLabel (c->label, label);
        c->box->setTooltip (tip);
        addAndMakeVisible (*c->box);
        addAndMakeVisible (c->label);
        return c.get();
    }

    Toggle* toggle (const juce::String& id, const juce::String& text, juce::Colour col, const juce::String& tip)
    {
        auto& t = toggles.emplace_back (std::make_unique<Toggle>());
        t->button.setButtonText (text);
        t->button.setColour (juce::ToggleButton::tickColourId, col);
        t->button.setTooltip (tip);
        addAndMakeVisible (t->button);
        t->att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, id, t->button);
        return t.get();
    }

    static void place (juce::Rectangle<int> r, Combo* c)
    {
        c->label.setBounds (r.removeFromTop (14));
        r.removeFromTop (3);
        c->box->setBounds (r.removeFromTop (28).reduced (4, 0));
    }

    static void place (juce::Rectangle<int> r, Knob* k)
    {
        k->label.setBounds (r.removeFromTop (14));
        const int side = juce::jmax (56, juce::jmin (r.getWidth() - 8, r.getHeight() - 24, 92));
        k->slider.setBounds (r.withSizeKeepingCentre (r.getWidth(), side + 20).withY (r.getY() + 4));
    }

    static void setVisible (bool v, std::initializer_list<juce::Component*> cs) { for (auto* c : cs) c->setVisible (v); }

    // Estilo de mando de la maquina que se emula (ver Theme.h: drawRotarySlider)
    void styleKnobs (const char* style) { for (auto& k : knobs) k->slider.getProperties().set ("hsKnob", juce::String (style)); }

    juce::AudioProcessorValueTreeState& apvts;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Combo>> combos;
    std::vector<std::unique_ptr<Toggle>> toggles;
};

// Nombres de frecuencias para los desplegables
inline juce::StringArray freqNames (const std::vector<double>& f)
{
    juce::StringArray s;
    for (auto v : f)
    {
        if (v >= 1000.0)
        {
            const double k = v / 1000.0;
            s.add (heq::theme::num (k, std::abs (k - std::round (k)) > 0.01 ? 1 : 0) + " kHz");
        }
        else s.add (juce::String ((int) v) + " Hz");
    }
    return s;
}

inline int nearestIndex (const std::vector<double>& f, double v)
{
    int best = 0;
    for (size_t i = 0; i < f.size(); ++i)
        if (std::abs (std::log (f[i] / v)) < std::abs (std::log (f[(size_t) best] / v))) best = (int) i;
    return best;
}
} // namespace vintage
