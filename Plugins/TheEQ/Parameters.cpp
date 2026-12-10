#include "PulsoMode.h"
#include "LancasterMode.h"
#include "Parameters.h"
#include "HSCommon.h"

namespace heq
{
juce::StringArray bandTypeNames()
{
    return { T ("Campana"), T ("Estante grave"), T ("Estante agudo"), T ("Corte graves"),
             T ("Corte agudos"), T ("Notch"), T ("Paso banda"), T ("Tilt"), T ("Meseta") };
}

juce::StringArray slopeNames()
{
    juce::StringArray s;
    for (auto v : kSlopesDb)
        s.add (juce::String (v) + " dB/oct");
    return s;
}

juce::StringArray placementNames()  { return { T ("Estéreo"), T ("Mid"), T ("Side"), T ("Izquierda"), T ("Derecha") }; }
juce::StringArray phaseModeNames()  { return { T ("Cero latencia"), T ("Fase lineal"), T ("Mixta") }; }
juce::StringArray resolutionNames() { return { T ("Baja"), T ("Media"), T ("Alta"), T ("Máxima") }; }
juce::StringArray characterNames()  { return { T ("Limpio"), T ("Sutil"), T ("Cálido"), T ("Cinta") }; }

float defaultBandFreq (int band)
{
    static const float f[kNumBands] { 40.0f, 120.0f, 300.0f, 700.0f, 1500.0f, 3500.0f, 8000.0f, 15000.0f };
    return f[juce::jlimit (0, kNumBands - 1, band)];
}

// Rango logaritmico (frecuencia, Q, tiempos): el centro del control cae en la
// media geometrica, como en los EQ profesionales.
static juce::NormalisableRange<float> logRange (float minV, float maxV)
{
    return { minV, maxV,
             [] (float start, float end, float n) { return start * std::pow (end / start, n); },
             [] (float start, float end, float v) { return std::log (v / start) / std::log (end / start); },
             [] (float start, float end, float v) { return juce::jlimit (start, end, v); } };
}

static juce::String hzToText (float v, int)
{
    return v >= 1000.0f ? heq::theme::num (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                        : heq::theme::num (v, v < 100.0f ? 1 : 0) + " Hz";
}

static float textToHz (const juce::String& t)
{
    auto v = t.retainCharacters ("0123456789.,").replaceCharacter (',', '.').getFloatValue();
    return t.containsIgnoreCase ("k") ? v * 1000.0f : v;
}

juce::StringArray eqModeNames() { return { "Vuelo", "Pulso", "Lancaster" }; }

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttr = AudioParameterFloatAttributes().withLabel ("dB")
                    .withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    auto msAttr = AudioParameterFloatAttributes().withLabel ("ms")
                    .withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 1 : 0) + " ms"; });
    auto hzAttr = AudioParameterFloatAttributes().withLabel ("Hz")
                    .withStringFromValueFunction (hzToText)
                    .withValueFromStringFunction (textToHz);

    for (int b = 0; b < kNumBands; ++b)
    {
        auto group = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1),
                                                                     T ("Banda ") + String (b + 1), " | ");
        const String prefix = "B" + String (b + 1) + " ";
        auto pid = [b] (const char* n) { return ParameterID { ids::band (b, n), 1 }; };

        // Por defecto: bandas 1 y 8 como cortes, el resto campanas; solo
        // vienen encendidas las campanas centrales (a 0 dB no hacen nada).
        const int defType = (b == 0) ? (int) BandType::LowCut : (b == kNumBands - 1) ? (int) BandType::HighCut : (int) BandType::Bell;

        group->addChild (std::make_unique<AudioParameterBool>   (pid (ids::on), prefix + T ("Activa"), false));
        group->addChild (std::make_unique<AudioParameterChoice> (pid (ids::type), prefix + T ("Tipo"), bandTypeNames(), defType));
        group->addChild (std::make_unique<::hs::SmartFloat>  (pid (ids::freq), prefix + T ("Frecuencia"),
                                                                 logRange (10.0f, 30000.0f), defaultBandFreq (b), hzAttr));
        group->addChild (std::make_unique<::hs::SmartFloat>  (pid (ids::gain), prefix + T ("Ganancia"),
                                                                 NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
        group->addChild (std::make_unique<::hs::SmartFloat>  (pid (ids::q), prefix + "Q", logRange (0.025f, 40.0f), 1.0f,
                                                                 AudioParameterFloatAttributes().withStringFromValueFunction (
                                                                     [] (float v, int) { return heq::theme::num (v, 2); })));
        group->addChild (std::make_unique<AudioParameterChoice> (pid (ids::slope), prefix + T ("Pendiente"), slopeNames(), 1));
        group->addChild (std::make_unique<AudioParameterChoice> (pid (ids::placement), prefix + T ("Canal"), placementNames(), 0));

        group->addChild (std::make_unique<AudioParameterBool>   (pid (ids::dynOn), prefix + T ("Dinámica"), false));
        group->addChild (std::make_unique<::hs::SmartFloat>  (pid (ids::threshold), prefix + T ("Umbral"),
                                                                 NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -18.0f, dbAttr));
        group->addChild (std::make_unique<::hs::SmartFloat>  (pid (ids::range), prefix + T ("Rango"),
                                                                 NormalisableRange<float> (-24.0f, 24.0f, 0.1f), -6.0f, dbAttr));
        group->addChild (std::make_unique<::hs::SmartFloat>  (pid (ids::ratio), prefix + "Ratio", logRange (1.0f, 20.0f), 3.0f,
                                                                 AudioParameterFloatAttributes().withStringFromValueFunction (
                                                                     [] (float v, int) { return heq::theme::num (v, 1) + ":1"; })));
        group->addChild (std::make_unique<::hs::SmartFloat>  (pid (ids::attack), prefix + T ("Ataque"), logRange (0.1f, 200.0f), 10.0f, msAttr));
        group->addChild (std::make_unique<::hs::SmartFloat>  (pid (ids::release), prefix + "Release", logRange (5.0f, 2000.0f), 120.0f, msAttr));

        layout.add (std::move (group));
    }

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::phaseMode, 1 }, T ("Modo de fase"), phaseModeNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::resolution, 1 }, T ("Resolución fase lineal"), resolutionNames(), 1));
    layout.add (std::make_unique<::hs::SmartFloat>  (ParameterID { ids::crossover, 1 }, T ("Cruce modo mixto"),
                                                        logRange (40.0f, 2000.0f), 250.0f, hzAttr));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::character, 1 }, T ("Carácter"), characterNames(), 0));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ids::analogQ, 1 }, T ("Q analógica"), false));
    layout.add (std::make_unique<::hs::SmartFloat>  (ParameterID { ids::outputGain, 1 }, T ("Salida"),
                                                        NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::eqMode, 1 }, T ("Modo de ecualizador"), eqModeNames(), 0));
    vintage::pulso::addParams (layout);
    vintage::lancaster::addParams (layout);
    hs::addCommonParameters (layout);
    return layout;
}

void BandParamPointers::attach (juce::AudioProcessorValueTreeState& s, int b)
{
    auto get = [&] (const char* n) { auto* p = s.getRawParameterValue (ids::band (b, n)); jassert (p != nullptr); return p; };
    on = get (ids::on);               type = get (ids::type);         freq = get (ids::freq);
    gain = get (ids::gain);           q = get (ids::q);               slope = get (ids::slope);
    placement = get (ids::placement); dynOn = get (ids::dynOn);       threshold = get (ids::threshold);
    range = get (ids::range);         ratio = get (ids::ratio);       attack = get (ids::attack);
    release = get (ids::release);
}

} // namespace heq
