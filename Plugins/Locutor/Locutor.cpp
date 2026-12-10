// ============================================================================
//  Roger Vocal (antes Locutor VX), by Hankins Studio
//  Procesador vocal de tres mandos (referencia: Waves Renaissance Vox):
//   PUERTA      expansion suave hacia abajo antes del compresor
//   COMPRESION  umbral de 0 a -36 dB; la ratio sube y la ganancia de
//               compensacion se ajusta sola
//   GANANCIA    cuanto empuja contra el limitador de salida (no recorta)
//  Ampliacion propia: TIPO DE VOZ (cantada, hablada, rap, radio, coros) que
//  ajusta tiempos, rodilla, puerta y filtro de graves a cada uso.
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>
#include "Dynamics.h"
#include "VintageEQ.h"
#include "BrandUI.h"
#include "HSCommon.h"
#include "PresetBar.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;

namespace ids
{
    static const juce::String comp { "vx_comp" }, gate { "vx_gate" }, gain { "vx_gain" }, type { "vx_type" }, hpf { "vx_hpf" };
}

static const juce::Colour kAccent = theme::bandColour (6);

struct VoiceType { const char* name; double attMs, relMs, program, knee, gateRelMs, hpfHz, makeup; const char* tip; };
static const VoiceType kTypes[] {
    { "Cantada", 10, 150, 0.6, 10, 250, 70,  0.50, "Respeta las frases largas y el vibrato; release que se adapta" },
    { "Hablada", 5,   80, 0.4, 8,  150, 80,  0.55, "Locución y podcast: nivel muy constante y natural" },
    { "Rap",     2,   60, 0.2, 6,  120, 100, 0.55, "Ataque rápido para que cada palabra salga al frente" },
    { "Radio",   3,  120, 0.7, 12, 200, 90,  0.65, "Densa y cercana, con más compensación" },
    { "Coros",  20,  250, 0.6, 12, 300, 120, 0.45, "Más suave: empasta los coros sin aplastarlos" },
};
static constexpr int kNumTypes = 5;

static juce::AudioProcessorValueTreeState::ParameterLayout locutorLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    StringArray types; for (auto& t : kTypes) types.add (T (t.name));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::comp, 1 }, T ("Compresión"), NormalisableRange<float> (-36, 0, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::gate, 1 }, T ("Puerta"), NormalisableRange<float> (-80, 0, 0.01f), -80.0f,
             AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return v <= -79.9f ? T ("Apagada") : heq::theme::num (v, 1) + " dB"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::gain, 1 }, T ("Ganancia"), NormalisableRange<float> (-12, 24, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::type, 1 }, T ("Tipo de voz"), types, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::hpf, 1 }, T ("Filtro de graves"), false));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> locutorPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Tipos: 0 Cantada, 1 Hablada, 2 Rap, 3 Radio, 4 Coros. "Compresion" es el umbral del nivelador.
    // Referencias: compresion de voz 3:1-8:1 con 5-12 dB en los picos (Music Guy Mixing, Sound On
    // Sound), locucion de podcast a -16 LUFS y radio muy comprimida; puertas suaves para el ruido
    // entre frases.
    return {
        P ("Instrumento/Voz cantada", "Natural",            { { type, 0 }, { comp, -12 }, { gate, -60 }, { gain, 2 }, { hpf, 1 } }),
        P ("Instrumento/Voz cantada", "Al frente",          { { type, 0 }, { comp, -20 }, { gate, -55 }, { gain, 4 }, { hpf, 1 } }),
        P ("Instrumento/Voz cantada", "Íntima",             { { type, 0 }, { comp, -8 }, { gate, -65 }, { gain, 1 }, { hpf, 1 } }),
        P ("Instrumento/Voz cantada", "Rock (muy nivelada)", { { type, 0 }, { comp, -24 }, { gate, -50 }, { gain, 5 }, { hpf, 1 } }),
        P ("Instrumento/Voz de rap", "Palabra a palabra",   { { type, 2 }, { comp, -22 }, { gate, -50 }, { gain, 4 }, { hpf, 1 } }),
        P ("Instrumento/Voz de rap", "Trap al frente",      { { type, 2 }, { comp, -26 }, { gate, -45 }, { gain, 6 }, { hpf, 1 } }),
        P ("Instrumento/Voz de rap", "Ad-libs detrás",      { { type, 2 }, { comp, -18 }, { gate, -48 }, { gain, 2 }, { hpf, 1 } }),
        P ("Instrumento/Coros", "Empastar",                 { { type, 4 }, { comp, -16 }, { gate, -55 }, { gain, 2 }, { hpf, 1 } }),
        P ("Instrumento/Coros", "Pared muy pareja",         { { type, 4 }, { comp, -24 }, { gate, -50 }, { gain, 4 }, { hpf, 1 } }),
        P ("Instrumento/Coros", "Suaves (respiran)",        { { type, 4 }, { comp, -10 }, { gate, -62 }, { gain, 1 }, { hpf, 1 } }),
        P ("Instrumento/Locución", "Podcast",               { { type, 1 }, { comp, -18 }, { gate, -50 }, { gain, 4 }, { hpf, 1 } }),
        P ("Instrumento/Locución", "Voz en off publicitaria", { { type, 3 }, { comp, -24 }, { gate, -48 }, { gain, 6 }, { hpf, 1 } }),
        P ("Instrumento/Locución", "Doblaje y documental",  { { type, 1 }, { comp, -10 }, { gate, -60 }, { gain, 2 }, { hpf, 1 } }),
        P ("Instrumento/Locución", "Emisora de radio",      { { type, 3 }, { comp, -28 }, { gate, -45 }, { gain, 7 }, { hpf, 1 } }),
        P ("Tarea/Limpiar", "Quitar ruido de fondo",        { { type, 1 }, { comp, -6 }, { gate, -42 }, { gain, 1 }, { hpf, 1 } }),
        P ("Tarea/Limpiar", "Solo filtro y puerta suave",   { { type, 0 }, { comp, 0 }, { gate, -55 }, { hpf, 1 } }),
        P ("Tarea/Nivelar", "Entrevista a dos micros",      { { type, 1 }, { comp, -22 }, { gate, -48 }, { gain, 4 }, { hpf, 1 } }),
        P ("Tarea/Nivelar", "Clase grabada (aula)",         { { type, 1 }, { comp, -20 }, { gate, -45 }, { gain, 5 }, { hpf, 1 } }),
        P ("Tarea/Nivelar", "Mesa redonda",                 { { type, 1 }, { comp, -16 }, { gate, -50 }, { gain, 3 }, { hpf, 1 } }),
        P ("Tarea/Directo", "Voz en directo",               { { type, 0 }, { comp, -14 }, { gate, -50 }, { gain, 2 }, { hpf, 1 } }),
        P ("Tarea/Directo", "Presentador",                  { { type, 1 }, { comp, -16 }, { gate, -45 }, { gain, 3 }, { hpf, 1 } }),
        P ("Tarea/Grabación", "Seguridad al grabar",        { { type, 0 }, { comp, -6 }, { gain, 0 } }),
        P ("Tarea/Grabación", "Locución al grabar",         { { type, 1 }, { comp, -8 }, { gain, 0 }, { hpf, 1 } }),
    };
}

// ============================================================================
class LocutorProcessor : public juce::AudioProcessor
{
public:
    static constexpr int frames = 1024, frameLen = 128;
    struct Frame { float in = 0, out = 0, gate = 0, comp = 0, lim = 0; };

    LocutorProcessor()
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "Locutor", locutorLayout())
    {
        presets = std::make_unique<hs::PresetManager> (*this, locutorPresets(), "Roger Vocal");
        presets->onLoaded = [this] { resetPending = true; };
    }

    float v (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    const VoiceType& type() const { return kTypes[juce::jlimit (0, kNumTypes - 1, juce::roundToInt (v (ids::type)))]; }

    // Curva del compresor: la ratio crece al bajar el umbral; compensacion automatica
    static double ratioFor (double thr) { return 1.5 + 6.0 * (-thr / 36.0); }
    double makeupDb() const { const double t = v (ids::comp); return -t * (1.0 - 1.0 / ratioFor (t)) * type().makeup; }

    // Salida estatica (para la curva): puerta, compresor, compensacion y ganancia
    double staticOut (double x) const
    {
        const auto& vt = type();
        const double thr = v (ids::comp), gthr = v (ids::gate);
        double y = x;
        if (gthr > -79.9 && x < gthr) y -= std::min (40.0, (gthr - x) * 2.0);
        if (thr < -0.05) y -= dyn::softKneeGR (y, thr, ratioFor (thr), vt.knee);
        y += makeupDb() + v (ids::gain);
        return std::min (y, 0.0);
    }

    void prepareToPlay (double sr, int bs) override
    {
        fs = sr;
        for (auto& f : hp) f.reset();
        gateDet.setRms (5.0, sr); compDet.setRms (3.0, sr); compDet.setPeakRelease (8.0, sr);
        gateDet.reset(); compDet.reset(); bal.reset();
        gateGr = 0; gateHold = 0; limGr = 0;
        output.prepare (sr, juce::jmax (bs, 512), juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels())));
        output.requestStructure ({ v (ids::hpf) > 0.5f ? 1 : 0 }); output.snapStructure();
        gainSm = -1;
    }

    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto& o = l.getMainOutputChannelSet();
        return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && l.getMainInputChannelSet() == o;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int nCh = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
        for (int c = nCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());
        if (nCh == 0) return;
        output.requestStructure ({ v (ids::hpf) > 0.5f ? 1 : 0 });   // el filtro de graves se enciende con fundido (sin clic)
        output.process (buffer, nCh, v (hs::cid::bypass) > 0.5f, v (hs::cid::autoGain) > 0.5f, v (hs::cid::delta) > 0.5f,
                        [&] (juce::AudioBuffer<float>& b) { processInner (b, nCh); }, v (hs::cid::phase) > 0.5f, juce::roundToInt (v (hs::cid::channel)));
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh)
    {
        if (resetPending.exchange (false)) { bal.reset(); gateDet.reset(); compDet.reset(); gateGr = 0; limGr = 0; gainSm = -1; }
        const auto& vt = type();
        const bool useHp = output.structure (0) == 1;
        for (auto& f : hp) { if (useHp) f.highPass (vt.hpfHz, fs); else f.identity(); }
        const double thr = v (ids::comp), gthr = v (ids::gate), ratio = ratioFor (thr);
        const float gainT = (float) dyn::dbToGain (makeupDb() + v (ids::gain));
        if (gainSm < 0) gainSm = gainT;
        const float gStep = (gainT - gainSm) / (float) buffer.getNumSamples();
        const double ceil = 1.0;   // 0 dBFS: nunca recorta
        const double gateAtt = dyn::coefMs (1.0, fs), gateRel = dyn::coefMs (vt.gateRelMs, fs), limRel = dyn::coefMs (60.0, fs);

        float* L = buffer.getWritePointer (0);
        float* R = nCh > 1 ? buffer.getWritePointer (1) : nullptr;
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            double xl = hp[0].process (L[i]), xr = R != nullptr ? hp[1].process (R[i]) : xl;
            const double inPk = std::max (std::abs (xl), std::abs (xr));

            // Puerta: expansion 1:3 con hasta 40 dB de rango, apertura en 1 ms y cierre segun el tipo de voz
            double gTarget = 0;
            if (gthr > -79.9)
            {
                const double lvl = gateDet.levelDb (std::max (std::abs (xl), std::abs (xr)), true) + 3.0;
                if (lvl >= gthr) gateHold = 0.05 * fs;
                gTarget = (lvl < gthr && gateHold <= 0) ? std::min (40.0, (gthr - lvl) * 2.0) : 0.0;
                if (gateHold > 0) gateHold -= 1;
            }
            gateGr = gTarget < gateGr ? gTarget + gateAtt * (gateGr - gTarget) : gTarget + gateRel * (gateGr - gTarget);
            const double gg = dyn::dbToGain (-gateGr);
            xl *= gg; xr *= gg;

            // Compresor de rodilla suave
            const double lvl = compDet.levelDb (std::max (std::abs (xl), std::abs (xr)), false);
            const double cgr = bal.process (thr < -0.05 ? dyn::softKneeGR (lvl, thr, ratio, vt.knee) : 0.0, vt.attMs, vt.relMs, fs, vt.program);   // a 0 dB, sin compresion
            const double cg = dyn::dbToGain (-cgr);
            gainSm += gStep;
            xl *= cg * gainSm; xr *= cg * gainSm;

            // Limitador de salida sin latencia: ataque instantaneo, release de 60 ms y red de seguridad
            const double pk = std::max (std::abs (xl), std::abs (xr));
            const double need = pk > ceil ? dyn::gainToDb (pk / ceil) : 0.0;
            limGr = need > limGr ? need : need + limRel * (limGr - need);
            const double lg = dyn::dbToGain (-limGr);
            xl = juce::jlimit (-ceil, ceil, xl * lg); xr = juce::jlimit (-ceil, ceil, xr * lg);

            L[i] = (float) xl;
            if (R != nullptr) R[i] = (float) xr;
            push (inPk, std::max (std::abs (xl), std::abs (xr)), gateGr, cgr, limGr);
        }
    }

    void push (double in, double out, double g, double c, double l)
    {
        acc.in = std::max (acc.in, (float) in); acc.out = std::max (acc.out, (float) out);
        acc.gate = std::max (acc.gate, (float) g); acc.comp = std::max (acc.comp, (float) c); acc.lim = std::max (acc.lim, (float) l);
        if (++count >= frameLen)
        {
            const int w = write.load (std::memory_order_relaxed);
            scope[(size_t) w] = acc;
            write.store ((w + 1) % frames, std::memory_order_release);
            acc = {}; count = 0;
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Roger Vocal"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return presets->getNumPrograms(); }
    int getCurrentProgram() override { return presets->getCurrentProgram(); }
    void setCurrentProgram (int i) override { if (i != presets->getCurrentProgram()) presets->loadProgram (i); }
    const juce::String getProgramName (int i) override { return presets->getProgramName (i); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (hs::cid::bypass); }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& d) override { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size))
            if (x->hasTagName (apvts.state.getType())) hs::replaceStateExact (apvts, juce::ValueTree::fromXml (*x));
        resetPending = true;
    }

    juce::AudioProcessorValueTreeState apvts;
    hs::OutputStage output;
    std::unique_ptr<hs::PresetManager> presets;
    std::array<Frame, frames> scope {};
    std::atomic<int> write { 0 };
    std::atomic<bool> resetPending { false };

private:
    double fs = 48000.0;
    std::array<dyn::Biquad, 2> hp;
    dyn::Detector gateDet, compDet;
    dyn::Ballistics bal;
    double gateGr = 0, gateHold = 0, limGr = 0;
    float gainSm = -1;
    Frame acc;
    int count = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LocutorProcessor)
};

// ============================================================================
//  Pantalla: forma de onda con umbrales, curva y tres medidores
//  (puerta, compresion total y limitador)
// ============================================================================
class LocutorDisplay : public juce::Component, private juce::Timer
{
public:
    explicit LocutorDisplay (LocutorProcessor& p) : proc (p) { setOpaque (true); planeImage = theme::plane(); startTimerHz (30); }
    ~LocutorDisplay() override { stopTimer(); }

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
            g.drawImage (planeImage, juce::Rectangle<float> (s * 1.4f, s).withCentre ({ r.getWidth() * 0.35f, r.getCentreY() }), juce::RectanglePlacement::centred);
            g.setOpacity (1.0f);
        }
        auto a = r.reduced (12, 10);
        auto meters = a.removeFromRight (150);
        a.removeFromRight (14);
        auto curve = a.removeFromRight (juce::jmin (a.getHeight(), a.getWidth() * 0.32f));
        a.removeFromRight (14);
        paintWave (g, a);
        paintCurve (g, curve);
        paintMeters (g, meters);
    }

private:
    static float y (juce::Rectangle<float> a, double db) { return a.getBottom() - (float) juce::jlimit (0.0, 1.0, (db + 60.0) / 60.0) * a.getHeight(); }

    void paintWave (juce::Graphics& g, juce::Rectangle<float> a)
    {
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("ENTRADA · SALIDA"), title, juce::Justification::centredLeft);
        {
            auto lg = title.withTrimmedRight (30);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (kAccent); g.drawText (T ("■ SALIDA"), lg.removeFromRight (80), juce::Justification::centredRight);
            g.setColour (theme::paper.withAlpha (0.7f)); g.drawText (T ("— ENTRADA"), lg.removeFromRight (90), juce::Justification::centredRight);
        }
        a.removeFromTop (4);
        auto plot = a.withTrimmedRight (30);
        g.setFont (theme::font (9.5f, 600));
        for (int db = 0; db >= -60; db -= 12)
        {
            g.setColour (theme::paper.withAlpha (0.07f));
            g.drawHorizontalLine ((int) y (plot, db), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (juce::String (db), juce::Rectangle<float> (plot.getRight() + 3, y (plot, db) - 7, 28, 14), juce::Justification::centredLeft);
        }
        const int N = LocutorProcessor::frames, w = proc.write.load (std::memory_order_acquire);
        const int count = juce::jmin (N, (int) plot.getWidth());
        juce::Path pin, pout;
        pin.startNewSubPath (plot.getRight(), plot.getBottom()); pout.startNewSubPath (plot.getRight(), plot.getBottom());
        for (int i = 0; i < count; ++i)
        {
            const auto& f = proc.scope[(size_t) ((w - 1 - i + N) % N)];
            const float x = plot.getRight() - (float) i * plot.getWidth() / count;
            pin.lineTo (x, y (plot, juce::Decibels::gainToDecibels (f.in, -100.0f)));
            pout.lineTo (x, y (plot, juce::Decibels::gainToDecibels (f.out, -100.0f)));
        }
        pin.lineTo (plot.getX(), plot.getBottom()); pin.closeSubPath();
        pout.lineTo (plot.getX(), plot.getBottom()); pout.closeSubPath();
        g.setColour (kAccent.withAlpha (0.45f)); g.fillPath (pout);
        g.setColour (theme::paper.withAlpha (0.10f)); g.fillPath (pin);
        g.setColour (theme::paper.withAlpha (0.55f)); g.strokePath (pin, juce::PathStrokeType (0.8f));

        const float dashes[] { 6.0f, 4.0f };
        auto line = [&] (double db, juce::Colour c, const juce::String& label)
        {
            const float yy = y (plot, db);
            g.setColour (c);
            g.drawDashedLine ({ plot.getX(), yy, plot.getRight(), yy }, dashes, 2, 1.2f);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.drawText (label, juce::Rectangle<float> (plot.getX() + 6, yy - 15, 200, 14), juce::Justification::centredLeft);
        };
        const double comp = proc.v (ids::comp), gate = proc.v (ids::gate);
        if (comp < -0.05) line (comp, theme::paper.withAlpha (0.75f), T ("COMPRESIÓN ") + heq::theme::num (comp, 1));
        if (gate > -59.9) line (gate, theme::bandColour (4), T ("PUERTA ") + heq::theme::num (gate, 1));
    }

    void paintCurve (juce::Graphics& g, juce::Rectangle<float> a)
    {
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("CURVA"), a.removeFromTop (16), juce::Justification::centredLeft);
        a.removeFromTop (4);
        const float side = juce::jmin (a.getWidth(), a.getHeight());
        auto sq = a.withSizeKeepingCentre (side, side);
        g.setColour (theme::navyDeep.withAlpha (0.6f));
        g.fillRoundedRectangle (sq, 6.0f);
        auto px = [&] (double db) { return sq.getX() + (float) juce::jlimit (0.0, 1.0, (db + 72.0) / 72.0) * sq.getWidth(); };
        auto py = [&] (double db) { return sq.getBottom() - (float) juce::jlimit (0.0, 1.0, (db + 72.0) / 72.0) * sq.getHeight(); };
        g.setColour (theme::paper.withAlpha (0.2f));
        g.drawLine (sq.getX(), sq.getBottom(), sq.getRight(), sq.getY());
        juce::Path p;
        for (int i = 0; i <= 144; ++i)
        {
            const double x = -72.0 + i * 0.5;
            const auto pt = juce::Point<float> (px (x), py (proc.staticOut (x)));
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        g.setColour (kAccent);
        g.strokePath (p, juce::PathStrokeType (2.2f));
    }

    void paintMeters (juce::Graphics& g, juce::Rectangle<float> a)
    {
        const int N = LocutorProcessor::frames, w = proc.write.load();
        const auto& f = proc.scope[(size_t) ((w - 1 + N) % N)];
        hg = std::max (f.gate, hg * 0.9f); hc = std::max (f.comp, hc * 0.9f); hl = std::max (f.lim, hl * 0.85f);
        const float colW = a.getWidth() / 3.0f;
        auto meter = [&] (juce::Rectangle<float> c, const juce::String& label, float value, float range, juce::Colour col)
        {
            g.setColour (theme::paper.withAlpha (0.8f));
            g.setFont (theme::font (8.5f, 700, 0.08f));
            g.drawFittedText (label, c.removeFromTop (24).toNearestInt(), juce::Justification::centred, 2);
            auto val = c.removeFromBottom (16);
            auto bar = c.withSizeKeepingCentre (14, c.getHeight() - 6);
            g.setColour (theme::navyDeep);
            g.fillRoundedRectangle (bar, 4.0f);
            g.setColour (col);
            g.fillRoundedRectangle (bar.withHeight (juce::jlimit (0.0f, 1.0f, value / range) * bar.getHeight()), 4.0f);
            g.setColour (theme::paper);
            g.setFont (theme::font (10.0f, 700));
            g.drawText (heq::theme::num (value, 1), val, juce::Justification::centred);
        };
        meter (a.removeFromLeft (colW), T ("PUERTA"), hg, 40.0f, theme::bandColour (4));
        meter (a.removeFromLeft (colW), T ("COMPR."), hc, 24.0f, kAccent);
        meter (a, T ("LIMITADOR"), hl, 12.0f, theme::bandColour (0));
    }

    void timerCallback() override { repaint(); }

    LocutorProcessor& proc;
    juce::Image planeImage;
    float hg = 0, hc = 0, hl = 0;
};

class LocutorPanel : public vintage::ModePanel, private juce::Timer
{
public:
    LocutorPanel (juce::AudioProcessorValueTreeState& s, LocutorProcessor& p) : ModePanel (s), proc (p)
    {
        gate = knob (ids::gate, T ("PUERTA"), theme::bandColour (4), T ("Baja suavemente el ruido entre frases. A la izquierda, apagada"));
        comp = knob (ids::comp, T ("COMPRESIÓN"), kAccent, T ("Cuanto más bajo, más compresión; la ganancia de compensación se ajusta sola"));
        gain = knob (ids::gain, T ("GANANCIA"), theme::neutral(), T ("Cuánto empujas contra el limitador de salida, que nunca deja recortar"));
        styleKnobs ("walkie");   // mandos de walkie-talkie ("Roger": recibido)
        type = combo (ids::type, T ("TIPO DE VOZ"), T ("Ajusta tiempos, rodilla, puerta y filtro de graves al uso"));
        juce::StringArray t; for (auto& x : kTypes) t.add (T (x.name));
        type->box->setItems (t);
        hpf = toggle (ids::hpf, T ("FILTRO DE GRAVES"), kAccent, T ("Quita golpes de micro y ruido grave; la frecuencia depende del tipo de voz"));
        tip.setFont (theme::font (11.0f, 500));
        tip.setColour (juce::Label::textColourId, theme::fg().withAlpha (0.75f));
        tip.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (tip);
        startTimerHz (5);
        timerCallback();
    }
    ~LocutorPanel() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("VOZ"), kAccent);
        ui::paintGroup (g, g2, T ("TRES MANDOS"), kAccent);
    }

    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        g1 = p.removeFromLeft (juce::roundToInt (p.getWidth() * 0.34f)); p.removeFromLeft (12); g2 = p;
        auto r = g1.reduced (14, 14).withTrimmedTop (4);
        place (r.removeFromTop (48), type); r.removeFromTop (8);
        tip.setBounds (r.removeFromTop (44));
        r.removeFromTop (8);
        hpf->button.setBounds (r.removeFromTop (28).withSizeKeepingCentre (juce::jmin (r.getWidth(), 200), 26));
        auto k = g2.reduced (14, 14).withTrimmedTop (10); const int w = k.getWidth() / 3;
        place (k.removeFromLeft (w), gate); place (k.removeFromLeft (w), comp); place (k, gain);
    }

private:
    void timerCallback() override
    {
        const auto& vt = proc.type();
        tip.setText (T (vt.tip) + T (" · filtro a ") + juce::String ((int) vt.hpfHz) + " Hz", juce::dontSendNotification);
    }
    LocutorProcessor& proc;
    Knob* gate {}, * comp {}, * gain {};
    Combo* type {};
    Toggle* hpf {};
    juce::Label tip;
    juce::Rectangle<int> g1, g2;
};

class LocutorEditor : public juce::AudioProcessorEditor
{
public:
    explicit LocutorEditor (LocutorProcessor& p) : AudioProcessorEditor (&p), display (p), panel (p.apvts, p)
    {
        setLookAndFeel (&lnf);
        presetBar = std::make_unique<hs::PresetBar> (p.apvts, *p.presets, p.output, *this);
        addAndMakeVisible (*presetBar);
        addAndMakeVisible (display);
        addAndMakeVisible (panel);
        setResizable (true, true);
        setResizeLimits (960, 620, 1700, 1100);
        setSize (1040, 680);
        sendLookAndFeelChange();
    }
    ~LocutorEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg());
        ui::paintHeader (g, header, "Roger Vocal");
        g.setColour (theme::fg().withAlpha (0.7f));
        g.setFont (theme::font (10.5f, 600, 0.1f));
        g.drawText (T ("Puerta · compresión · limitador"), header.reduced (20, 0).withTrimmedRight (250).withTrimmedBottom (8), juce::Justification::centredRight);
        g.setColour (theme::fg());
        g.fillRect (0, panelArea.getY(), getWidth(), 2);
        g.setColour (theme::fg().withAlpha (0.5f));
        g.fillRect (0, panelArea.getY() + 4, getWidth(), 1);
        ui::paintFooter (g, getLocalBounds());
    }

    void resized() override
    {
        auto a = getLocalBounds();
        header = a.removeFromTop (70);
        presetBar->setBounds (a.removeFromTop (40));
        panelArea = a.removeFromBottom (250);
        display.setBounds (a);
        panel.setBounds (panelArea.reduced (14, 0).withTrimmedTop (12).withTrimmedBottom (26));
    }

private:
    theme::LookAndFeel lnf;
    std::unique_ptr<hs::PresetBar> presetBar;
    LocutorDisplay display;
    LocutorPanel panel;
    juce::Rectangle<int> header, panelArea;
};

juce::AudioProcessorEditor* LocutorProcessor::createEditor() { return new LocutorEditor (*this); }

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LocutorProcessor(); }
#endif
