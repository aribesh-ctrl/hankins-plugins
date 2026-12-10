// ============================================================================
//  Vuelo Raso BX, by Hankins Studio
//  Plugin de graves con dos modos:
//   - Low Pass: realce psicoacustico (estilo Renaissance Bass / MaxxBass):
//     genera armonicos del grave para que se perciba en cualquier altavoz.
//   - Below Zero: generador de subarmonicos (estilo Submarine / dbx 120):
//     senos limpios una y dos octavas por debajo, enganchados al tono.
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>
#include "BassDsp.h"
#include "BrandUI.h"
#include "HSCommon.h"
#include "PresetBar.h"

using namespace hb;
namespace theme = heq::theme;
using ui::T;

namespace ids
{
    static const juce::String mode { "bass_mode" };
    // Low Pass (armonicos)
    static const juce::String freq { "freq" }, intensity { "intensity" }, color { "color" },
                              original { "original" }, solo { "solo" }, output { "output" };
    // Below Zero (sub)
    static const juce::String lo { "sb_range_lo" }, hi { "sb_range_hi" }, sub1 { "sb_sub1" }, sub2 { "sb_sub2" },
                              drive { "sb_drive" }, dynamics { "sb_dynamics" }, mix { "sb_mix" }, subOut { "sb_output" };
}

static const juce::Colour kAccent = theme::bandColour (1);   // naranja: armonicos
static const juce::Colour kRange  = theme::bandColour (4);   // cian
static const juce::Colour kSub1   = theme::bandColour (5);   // azul
static const juce::Colour kSub2   = theme::bandColour (6);   // violeta

static juce::NormalisableRange<float> logRange (float a, float b)
{
    return { a, b,
             [] (float s, float e, float n) { return s * std::pow (e / s, n); },
             [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
             [] (float s, float e, float v) { return juce::jlimit (s, e, v); } };
}

static juce::AudioProcessorValueTreeState::ParameterLayout bassLayout()
{
    using namespace juce;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " %"; });
    auto hz  = AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 0) + " Hz"; });
    auto db  = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, T ("Modo"), StringArray { "Low Pass", "Below Zero" }, 0));

    // --- Low Pass ---
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::freq, 1 }, T ("Frecuencia"), logRange (32.0f, 256.0f), 80.0f, hz));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::intensity, 1 }, T ("Intensidad"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));   // en blanco: sin efecto
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::color, 1 }, T ("Color"), NormalisableRange<float> (0, 100, 0.1f), 30.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
             {
                 return v < 50 ? T ("Pares ") + String (juce::roundToInt (100 - v)) + " %" : T ("Impares ") + String (juce::roundToInt (v)) + " %";
             })));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::original, 1 }, T ("Grave original"), true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::solo, 1 }, T ("Solo armónicos"), false));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::output, 1 }, T ("Salida"), NormalisableRange<float> (-18, 12, 0.01f), 0.0f, db));

    // --- Below Zero ---
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::lo, 1 }, T ("Sub: rango mínimo"), logRange (20, 240), 40.0f, hz));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::hi, 1 }, T ("Sub: rango máximo"), logRange (20, 240), 120.0f, hz));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::sub1, 1 }, T ("Sub -1"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));   // en blanco: sin efecto
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::sub2, 1 }, T ("Sub -2"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::drive, 1 }, T ("Sub: drive"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::dynamics, 1 }, T ("Sub: dinámica"), NormalisableRange<float> (0, 100, 0.1f), 30.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::mix, 1 }, T ("Sub: mezcla"), NormalisableRange<float> (0, 100, 0.1f), 50.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
             {
                 return v <= 0.5f ? T ("Seco") : v >= 99.5f ? T ("Solo sub") : String (juce::roundToInt (v)) + " %";
             })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::subOut, 1 }, T ("Sub: salida"), NormalisableRange<float> (-18, 12, 0.01f), 0.0f, db));
    hs::addCommonParameters (l);
    return l;
}

static juce::String noteName (double hz)
{
    if (hz <= 0.0) return "-";
    static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int midi = juce::roundToInt (69.0 + 12.0 * std::log2 (hz / 440.0));
    return juce::String (names[(midi % 12 + 12) % 12]) + juce::String (midi / 12 - 1);
}

// ============================================================================
//  Presets de fabrica
//  Low Pass: procedimiento del manual de Renaissance Bass (frecuencia cerca
//  de la fundamental o del corte del altavoz, intensidad desde 0 hasta que el
//  grave se oye equilibrado) y usos habituales en bombo, 808 y bajo.
//  Below Zero: recomendaciones de uso de Submarine (rango ajustado a la
//  fundamental, primero los generadores y despues Drive y Dinamica).
// ============================================================================
static std::vector<hs::Preset> allPresets()
{
    auto B = [] (const char* cat, const char* name, float f, float in, float col, bool orig)
    {
        return hs::Preset { T (cat), T (name), { { ids::mode, 0.0f }, { ids::freq, f }, { ids::intensity, in }, { ids::color, col },
                                                 { ids::original, orig ? 1.0f : 0.0f } }, "Low Pass" };
    };
    auto S = [] (const char* cat, const char* name, float lo, float hi, float s1, float s2, float drive, float dyn, float mix)
    {
        return hs::Preset { T (cat), T (name), { { ids::mode, 1.0f }, { ids::lo, lo }, { ids::hi, hi }, { ids::sub1, s1 }, { ids::sub2, s2 },
                                                 { ids::drive, drive }, { ids::dynamics, dyn }, { ids::mix, mix } }, "Below Zero" };
    };
    return {
        // --- Low Pass (graves psicoacusticos, como Renaissance Bass) ---
        B ("Instrumento/Bombo",      "Presencia en el móvil",              60,  45, 20, true),
        B ("Instrumento/Bombo",      "Pegada más gorda",                   70,  35, 40, true),
        B ("Instrumento/Bombo",      "Solo armónicos (más margen)",        60,  60, 25, false),
        B ("Instrumento/808",        "Que se oiga en todas partes",        55,  60, 30, true),
        B ("Instrumento/808",        "Solo armónicos (más espacio)",       55,  70, 30, false),
        B ("Instrumento/808",        "Al frente",                          50,  70, 35, true),
        B ("Instrumento/Bajo eléctrico", "Definición",                     90,  35, 40, true),
        B ("Instrumento/Bajo eléctrico", "Corta en la mezcla",            110,  45, 60, true),
        B ("Instrumento/Bajo eléctrico", "Para radio",                    100,  40, 30, true),
        B ("Instrumento/Bajo synth", "Gruñido",                           100,  55, 75, true),
        B ("Instrumento/Bajo synth", "Compacto",                           70,  50, 50, true),
        B ("Instrumento/Bajo synth", "Redondo",                            60,  40, 20, true),
        B ("Instrumento/Bus de graves", "Sutil",                           80,  25, 30, true),
        B ("Tarea/Altavoces pequeños", "Sustituir el grave",              120,  60, 30, false),
        B ("Tarea/Altavoces pequeños", "Portátil y móvil",                 90,  50, 30, true),
        B ("Tarea/Headroom",         "Más grave sin perder margen",        80,  50, 25, false),
        B ("Tarea/Color",            "Calidez sutil",                      60,  20, 10, true),

        // --- Below Zero (generador de subgrave, como Submarine) ---
        S ("Instrumento/Bombo",          "Sub corto",            45, 110, 60,  0, 10, 15, 50),
        S ("Instrumento/Bombo",          "Retumbe largo",        40, 100, 70, 20,  0, 70, 50),
        S ("Instrumento/Bombo",          "Bombo con suelo",      45, 110, 60,  0, 15, 20, 50),
        S ("Instrumento/808",            "Más profundo",         40,  90, 50,  0, 15, 50, 50),
        S ("Instrumento/808",            "Sub de trap",          35,  90, 70, 25, 20, 60, 50),
        S ("Instrumento/808",            "Sub de club",          40, 120, 65, 15, 10, 40, 50),
        S ("Instrumento/Bajo eléctrico", "Octava abajo",         40, 160, 55,  0,  0, 40, 50),
        S ("Instrumento/Bajo eléctrico", "Suelo discreto",       40, 160, 35,  0,  0, 30, 40),
        S ("Instrumento/Bajo eléctrico", "Sub con dinámica",     45, 140, 50,  0,  0, 70, 50),
        S ("Instrumento/Bajo synth",     "Sub limpio",           50, 150, 60,  0,  0, 35, 50),
        S ("Instrumento/Bajo synth",     "Sub saturado",         45, 140, 60,  0, 40, 40, 50),
        S ("Instrumento/Bajo synth",     "Doble sub",            40, 130, 55, 30,  0, 40, 50),
        S ("Instrumento/Toms",           "Peso",                 60, 200, 45,  0,  0, 25, 50),
        S ("Instrumento/Toms",           "Tom base enorme",      45, 150, 60,  0,  0, 50, 50),
        S ("Instrumento/Toms",           "Discreto",             60, 200, 30,  0,  0, 25, 40),
        S ("Tarea/Ajustar",              "Escuchar solo el sub", 40, 120, 60,  0,  0, 30, 100),
        S ("Tarea/Rellenar",             "Discreto",             40, 120, 35,  0,  0, 30, 50),
        S ("Tarea/Engordar",             "Saturado",             40, 120, 60,  0, 45, 40, 50),
        S ("Tarea/Cine",                 "Impacto",              30, 120, 70, 50,  0, 80, 50),
    };
}

// ============================================================================
class TheBassProcessor : public juce::AudioProcessor
{
public:
    TheBassProcessor()
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "TheBass", bassLayout())
    {
        presets = std::make_unique<hs::PresetManager> (*this, allPresets(), "Vuelo Raso BX");
    }

    float v (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    int getMode() const { return juce::roundToInt (v (ids::mode)); }

    void prepareToPlay (double sr, int bs) override
    {
        fs.store (sr);
        harmonics.prepare (sr);
        sub.prepare (sr);
        mono.assign ((size_t) juce::jmax (bs, 512), 0.0f);
        output.prepare (sr, juce::jmax (bs, 512), juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels())));
        output.requestStructure ({ v (ids::original) > 0.5f ? 1 : 0, v (ids::solo) > 0.5f ? 1 : 0 }); output.snapStructure();
        lastMode = -1;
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

        output.requestStructure ({ v (ids::original) > 0.5f ? 1 : 0, v (ids::solo) > 0.5f ? 1 : 0 });   // con fundido (sin clic)
        output.process (buffer, nCh, flag (hs::cid::bypass), flag (hs::cid::autoGain), flag (hs::cid::delta),
                        [&] (juce::AudioBuffer<float>& b) { processChunk (b, nCh); }, flag (hs::cid::phase), juce::roundToInt (apvts.getRawParameterValue (hs::cid::channel)->load()));
    }

    void processChunk (juce::AudioBuffer<float>& buffer, int nCh)
    {
        const int mode = getMode();
        const juce::String& outId = mode == 0 ? ids::output : ids::subOut;
        if (mode != lastMode)
        {
            // Al cambiar de modo se empieza limpio y sin rampa de ganancia
            harmonics.reset();
            sub.reset();
            outGain = juce::Decibels::decibelsToGain (v (outId));
            lastMode = mode;
        }

        HarmonicsEngine::Params hp;
        hp.freq = v (ids::freq);
        hp.intensity = v (ids::intensity) / 100.0;
        hp.color = v (ids::color) / 100.0;
        hp.original = output.structure (0) == 1;
        hp.soloHarmonics = output.structure (1) == 1;

        SubEngine::Params sp;
        sp.rangeLo  = v (ids::lo);
        sp.rangeHi  = v (ids::hi);
        sp.sub1     = v (ids::sub1) / 100.0;
        sp.sub2     = v (ids::sub2) / 100.0;
        sp.drive    = v (ids::drive) / 100.0;
        sp.dynamics = v (ids::dynamics) / 100.0;
        sp.mix      = v (ids::mix) / 100.0;

        for (int pos = 0; pos < buffer.getNumSamples(); pos += (int) mono.size())
        {
            const int n = juce::jmin ((int) mono.size(), buffer.getNumSamples() - pos);
            float* l = buffer.getWritePointer (0, pos);
            float* r = nCh > 1 ? buffer.getWritePointer (1, pos) : nullptr;

            pushMono (analyzerPre, l, r, n);
            if (mode == 0) harmonics.process (l, r, n, hp);
            else           sub.process (l, r, n, sp);

            const float target = juce::Decibels::decibelsToGain (v (outId));
            const float step = (target - outGain) / (float) n;
            for (int i = 0; i < n; ++i)
            {
                const float g = outGain + step * (float) (i + 1);
                l[i] *= g;
                if (r != nullptr) r[i] *= g;
            }
            outGain = target;
            pushMono (analyzerPost, l, r, n);
        }
    }

    bool flag (const juce::String& id) const { return v (id) > 0.5f; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Vuelo Raso BX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return presets->getNumPrograms(); }
    int getCurrentProgram() override { return presets->getCurrentProgram(); }
    void setCurrentProgram (int i) override { if (i != presets->getCurrentProgram()) presets->loadProgram (i); }
    const juce::String getProgramName (int i) override { return presets->getProgramName (i); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (hs::cid::bypass); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size))
            if (x->hasTagName (apvts.state.getType())) hs::replaceStateExact (apvts, juce::ValueTree::fromXml (*x));
    }

    float getDetectedHz() const { return sub.detectedHz.load(); }

    juce::AudioProcessorValueTreeState apvts;
    AnalyzerFifo analyzerPre, analyzerPost;
    std::atomic<double> fs { 48000.0 };
    hs::OutputStage output;
    std::unique_ptr<hs::PresetManager> presets;

private:
    void pushMono (AnalyzerFifo& f, const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i) mono[(size_t) i] = r != nullptr ? 0.5f * (l[i] + r[i]) : l[i];
        f.push (mono.data(), n);
    }

    HarmonicsEngine harmonics;
    SubEngine sub;
    std::vector<float> mono;
    float outGain = 1.0f;
    int lastMode = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheBassProcessor)
};

// ============================================================================
class TheBassEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TheBassEditor (TheBassProcessor& p)
        : AudioProcessorEditor (&p), proc (p),
          bassScope (p.analyzerPre, p.analyzerPost, [&p] { return p.fs.load(); }),
          subScope  (p.analyzerPre, p.analyzerPost, [&p] { return p.fs.load(); })
    {
        setLookAndFeel (&lnf);
        auto& s = p.apvts;
        presetBar = std::make_unique<hs::PresetBar> (p.apvts, *p.presets, p.output, *this);
        addAndMakeVisible (*presetBar);

        // --- Pestañas de modo ---
        const char* names[] { "LOW PASS", "BELOW ZERO" };
        const char* tips[] { "Armónicos: el grave se oye en cualquier altavoz", "Subarmónicos: una y dos octavas por debajo" };
        for (int m = 0; m < 2; ++m)
        {
            auto* b = modeTabs.add (new juce::ToggleButton (names[m]));
            b->setRadioGroupId (4343);
            b->setClickingTogglesState (true);
            b->setColour (juce::ToggleButton::tickColourId, theme::fg());
            b->setTooltip (T (tips[m]));
            b->onClick = [this, m]
            {
                if (auto* prm = proc.apvts.getParameter (ids::mode))
                {
                    prm->beginChangeGesture();
                    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) m));
                    prm->endChangeGesture();
                }
                showMode (m);
            };
            addAndMakeVisible (b);
        }

        // --- Low Pass ---
        auto* freqParam = s.getParameter (ids::freq);
        bassScope.zones.push_back ({ [freqParam] { return std::pair<double, double> (15.0, freqParam->convertFrom0to1 (freqParam->getValue())); },
                                     theme::paper.withAlpha (0.6f), T ("GRAVE ORIGINAL"), juce::Colour (0xffc0392b) });
        bassScope.zones.push_back ({ [freqParam] { const double f = freqParam->convertFrom0to1 (freqParam->getValue()); return std::pair<double, double> (f, f * 6.0); },
                                     kAccent, T ("ARMÓNICOS"), juce::Colour (0xffe0a82e) });
        bassScope.handles.push_back ({ freqParam, kAccent, "FREQ" });
        bassScope.terrain = true;   // piel "perfil del terreno"
        addChildComponent (bassScope);

        for (auto* k : { &freqKnob, &intKnob, &colorKnob, &bOutKnob }) ui::setupKnob (*k, kAccent, 96);
        bOutKnob.setColour (juce::Slider::rotarySliderFillColourId, theme::neutral());
        for (auto* b : { &origButton, &soloButton }) b->setColour (juce::ToggleButton::tickColourId, kAccent);
        origButton.setTooltip (T ("Apagado: quita el grave original y deja solo los armónicos (más espacio en el mix)"));
        soloButton.setTooltip (T ("Escucha solo los armónicos generados para ajustar la frecuencia"));
        ui::setupLabel (freqLabel, T ("FRECUENCIA"));
        ui::setupLabel (intLabel, T ("INTENSIDAD"));
        ui::setupLabel (colorLabel, T ("COLOR"));
        ui::setupLabel (bOutLabel, T ("SALIDA"));
        for (auto* c : bassComponents()) addChildComponent (c);

        // --- Below Zero ---
        auto* lo = s.getParameter (ids::lo);
        auto* hi = s.getParameter (ids::hi);
        auto val = [] (juce::RangedAudioParameter* x) { return (double) x->convertFrom0to1 (x->getValue()); };
        auto rng = [=] (double div)
        {
            return [=] { double a = val (lo), b = val (hi); if (b < a) std::swap (a, b); return std::pair<double, double> (a / div, b / div); };
        };
        subScope.zones.push_back ({ rng (4.0), kSub2, T ("SUB -2"), juce::Colour (0xffc0392b) });
        subScope.zones.push_back ({ rng (2.0), kSub1, T ("SUB -1"), juce::Colour (0xffd4652a) });
        subScope.zones.push_back ({ rng (1.0), kRange, T ("RANGO"), juce::Colour (0xffe0a82e) });
        subScope.handles.push_back ({ lo, kRange, "MIN" });
        subScope.handles.push_back ({ hi, kRange, "MAX" });
        subScope.overlayText = [this]
        {
            const double f = proc.getDetectedHz();
            if (f <= 0.0) return T ("SIN SEÑAL EN EL RANGO");
            return noteName (f) + "  " + heq::theme::num (f, 1) + T (" Hz   >   ") + heq::theme::num (f / 2, 1) + " Hz  ·  " + heq::theme::num (f / 4, 1) + " Hz";
        };
        subScope.terrain = true;
        addChildComponent (subScope);

        ui::setupKnob (sub1Knob, kSub1, 96);
        ui::setupKnob (sub2Knob, kSub2, 96);
        for (auto* k : { &loKnob, &hiKnob }) ui::setupKnob (*k, kRange, 80);
        for (auto* k : { &driveKnob, &dynKnob }) ui::setupKnob (*k, kSub1, 80);
        ui::setupKnob (mixKnob, theme::neutral(), 80);
        ui::setupKnob (sOutKnob, theme::neutral(), 80);
        for (auto* k : { &freqKnob, &intKnob, &colorKnob, &bOutKnob, &sub1Knob, &sub2Knob, &loKnob, &hiKnob, &driveKnob, &dynKnob, &mixKnob, &sOutKnob })
            k->getProperties().set ("hsKnob", "cabina");   // mandos de panel de cabina
        ui::setupLabel (sub1Label, T ("SUB −1 OCTAVA"));
        ui::setupLabel (sub2Label, T ("SUB −2 OCTAVAS"));
        ui::setupLabel (loLabel, T ("RANGO MÍN"));
        ui::setupLabel (hiLabel, T ("RANGO MÁX"));
        ui::setupLabel (driveLabel, T ("DRIVE"));
        ui::setupLabel (dynLabel, T ("DINÁMICA"));
        ui::setupLabel (mixLabel, T ("MEZCLA"));
        ui::setupLabel (sOutLabel, T ("SALIDA"));
        dynKnob.setTooltip (T ("Bajo: subs cortos que siguen el golpe. Alto: subs largos y más comprimidos"));
        mixKnob.setTooltip (T ("0 %: seco. 50 %: señal original + sub. 100 %: solo el sub (útil para ajustar)"));
        driveKnob.setTooltip (T ("Satura el sub para que se oiga también en altavoces pequeños"));
        for (auto* c : subComponents()) addChildComponent (c);

        // --- Enlaces con los parametros ---
        const std::pair<juce::Slider*, const juce::String*> map[] {
            { &freqKnob, &ids::freq }, { &intKnob, &ids::intensity }, { &colorKnob, &ids::color }, { &bOutKnob, &ids::output },
            { &loKnob, &ids::lo }, { &hiKnob, &ids::hi }, { &sub1Knob, &ids::sub1 }, { &sub2Knob, &ids::sub2 },
            { &driveKnob, &ids::drive }, { &dynKnob, &ids::dynamics }, { &mixKnob, &ids::mix }, { &sOutKnob, &ids::subOut } };
        for (auto& [k, id] : map)
            attachments.push_back (std::make_unique<SA> (s, *id, *k));
        buttonAtts.push_back (std::make_unique<BA> (s, ids::original, origButton));
        buttonAtts.push_back (std::make_unique<BA> (s, ids::solo, soloButton));

        setResizable (true, true);
        setResizeLimits (840, 600, 1600, 1080);
        setSize (920, 660);
        showMode (p.getMode());
        sendLookAndFeelChange();   // aplica el estilo Hankins a todos los mandos ya creados
        startTimerHz (10);
    }

    ~TheBassEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg());
        ui::paintHeader (g, header, "Vuelo Raso BX");

        g.setColour (theme::fg().withAlpha (0.75f));
        g.setFont (theme::font (10.0f, 700, 0.28f));
        g.drawText (T ("MODO"), modeRow.withWidth (70).withTrimmedLeft (16), juce::Justification::centredLeft);
        g.setFont (theme::font (10.5f, 600, 0.12f));
        g.drawText (shownMode == 0 ? T ("Armónicos · el grave en cualquier altavoz") : T ("Subarmónicos · una y dos octavas por debajo"),
                    modeRow.reduced (16, 0).withTrimmedRight (200), juce::Justification::centredRight);

        g.setColour (theme::fg());
        g.fillRect (0, panel.getY(), getWidth(), 2);
        g.setColour (theme::fg().withAlpha (0.5f));
        g.fillRect (0, panel.getY() + 4, getWidth(), 1);
        if (shownMode == 0)
        {
            ui::paintGroup (g, groupA, T ("ARMÓNICOS"), kAccent);
            ui::paintGroup (g, groupC, T ("SALIDA"));
        }
        else
        {
            ui::paintGroup (g, groupA, T ("GENERADORES"), kSub1);
            ui::paintGroup (g, groupB, T ("RANGO Y FORMA"), kRange);
            ui::paintGroup (g, groupC, T ("SALIDA"));
        }
        ui::paintFooter (g, getLocalBounds());
    }

    void resized() override
    {
        auto a = getLocalBounds();
        header = a.removeFromTop (70);
        modeRow = a.removeFromTop (36);
        {
            auto r = modeRow.reduced (16, 5).withTrimmedLeft (54);
            for (auto* b : modeTabs) { b->setBounds (r.removeFromLeft (132)); r.removeFromLeft (8); }
        }
        presetBar->setBounds (a.removeFromTop (40));
        panel = a.removeFromBottom (220);
        bassScope.setBounds (a);
        subScope.setBounds (a);

        auto knob = [] (juce::Rectangle<int> col, juce::Slider& k, juce::Label& l)
        {
            l.setBounds (col.removeFromTop (16));
            k.setBounds (col);
        };
        auto p = panel.reduced (16, 0).withTrimmedTop (24).withTrimmedBottom (28);

        if (shownMode == 0)
        {
            groupA = p.removeFromLeft (juce::roundToInt (p.getWidth() * 0.58f));
            p.removeFromLeft (16);
            groupC = p;
            groupB = {};
            auto m = groupA.reduced (12, 14);
            const int w = m.getWidth() / 3;
            knob (m.removeFromLeft (w), freqKnob, freqLabel);
            knob (m.removeFromLeft (w), intKnob, intLabel);
            knob (m, colorKnob, colorLabel);

            auto o = groupC.reduced (14, 14);
            auto btns = o.removeFromLeft (juce::jmin (170, o.getWidth() / 2));
            btns = btns.withSizeKeepingCentre (btns.getWidth(), 66);
            origButton.setBounds (btns.removeFromTop (28));
            btns.removeFromTop (10);
            soloButton.setBounds (btns.removeFromTop (28));
            knob (o, bOutKnob, bOutLabel);
        }
        else
        {
            const int total = p.getWidth() - 32;
            groupA = p.removeFromLeft (juce::roundToInt (total * 0.34f));
            p.removeFromLeft (16);
            groupB = p.removeFromLeft (juce::roundToInt (total * 0.42f));
            p.removeFromLeft (16);
            groupC = p;

            auto g1 = groupA.reduced (10, 14);
            knob (g1.removeFromLeft (g1.getWidth() / 2), sub1Knob, sub1Label);
            knob (g1, sub2Knob, sub2Label);
            auto g2 = groupB.reduced (10, 14);
            const int w = g2.getWidth() / 4;
            knob (g2.removeFromLeft (w).withTrimmedTop (16), loKnob, loLabel);
            knob (g2.removeFromLeft (w).withTrimmedTop (16), hiKnob, hiLabel);
            knob (g2.removeFromLeft (w).withTrimmedTop (16), driveKnob, driveLabel);
            knob (g2.withTrimmedTop (16), dynKnob, dynLabel);
            auto g3 = groupC.reduced (10, 14);
            knob (g3.removeFromLeft (g3.getWidth() / 2).withTrimmedTop (16), mixKnob, mixLabel);
            knob (g3.withTrimmedTop (16), sOutKnob, sOutLabel);
        }
    }

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::vector<juce::Component*> bassComponents()
    {
        return { &freqKnob, &intKnob, &colorKnob, &bOutKnob, &origButton, &soloButton, &freqLabel, &intLabel, &colorLabel, &bOutLabel };
    }

    std::vector<juce::Component*> subComponents()
    {
        return { &sub1Knob, &sub2Knob, &loKnob, &hiKnob, &driveKnob, &dynKnob, &mixKnob, &sOutKnob,
                 &sub1Label, &sub2Label, &loLabel, &hiLabel, &driveLabel, &dynLabel, &mixLabel, &sOutLabel };
    }

    void showMode (int m)
    {
        m = juce::jlimit (0, 1, m);
        for (int i = 0; i < modeTabs.size(); ++i) modeTabs[i]->setToggleState (i == m, juce::dontSendNotification);
        if (m == shownMode) return;
        shownMode = m;
        bassScope.setVisible (m == 0);
        subScope.setVisible (m == 1);
        for (auto* c : bassComponents()) c->setVisible (m == 0);
        for (auto* c : subComponents()) c->setVisible (m == 1);
        resized();
        repaint();
    }

    void timerCallback() override { if (proc.getMode() != shownMode) showMode (proc.getMode()); }

    TheBassProcessor& proc;
    theme::LookAndFeel lnf;
    std::unique_ptr<hs::PresetBar> presetBar;
    juce::OwnedArray<juce::ToggleButton> modeTabs;
    ui::BassScope bassScope, subScope;

    juce::Slider freqKnob, intKnob, colorKnob, bOutKnob;
    juce::Label freqLabel, intLabel, colorLabel, bOutLabel;
    juce::ToggleButton origButton { T ("GRAVE ORIGINAL") }, soloButton { T ("SOLO ARMÓNICOS") };

    juce::Slider sub1Knob, sub2Knob, loKnob, hiKnob, driveKnob, dynKnob, mixKnob, sOutKnob;
    juce::Label sub1Label, sub2Label, loLabel, hiLabel, driveLabel, dynLabel, mixLabel, sOutLabel;

    std::vector<std::unique_ptr<SA>> attachments;
    std::vector<std::unique_ptr<BA>> buttonAtts;
    juce::Rectangle<int> header, modeRow, panel, groupA, groupB, groupC;
    int shownMode = -1;
};

juce::AudioProcessorEditor* TheBassProcessor::createEditor() { return new TheBassEditor (*this); }

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TheBassProcessor(); }
#endif
