// ============================================================================
//  Eco Charlie DL, by Hankins Studio
//  Delay (referencias: Soundtoys EchoBoy, Roland RE-201 Space Echo, Boss DM-2,
//  FabFilter Timeless):
//   - Tres caracteres: Digital (limpio y exacto), Cinta (wow y flutter,
//     saturacion y repeticiones que se oscurecen) y Analogico (cubo de
//     cubos: oscuro, redondo y con un leve vaiven).
//   - Tiempo en ms o sincronizado al tempo (con tresillos y con puntillo).
//   - Estereo, ping-pong o mono; desfase entre lados para abrir la imagen.
//   - Filtros en la realimentacion, ducking (los ecos se apartan mientras
//     suena la fuente) y mezcla a 0 al abrir.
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
    static const juce::String mode { "dl_mode" }, sync { "dl_sync" }, timeMs { "dl_time" }, note { "dl_note" }, feedback { "dl_feedback" },
        routing { "dl_routing" }, offset { "dl_offset" }, lowcut { "dl_lowcut" }, highcut { "dl_highcut" }, drive { "dl_drive" },
        wow { "dl_wow" }, duck { "dl_duck" }, mix { "dl_mix" }, wetOnly { "dl_wetonly" }, age { "dl_age" };
}
static const juce::Colour kAccent = theme::bandColour (2);

// Figuras: nombre y duracion en negras
static const char* kNoteNames[] = { "1/32", "1/16 tresillo", "1/16", "1/16 con puntillo", "1/8 tresillo", "1/8", "1/8 con puntillo",
                                    "1/4 tresillo", "1/4", "1/4 con puntillo", "1/2 tresillo", "1/2", "1/2 con puntillo", "1/1" };
static const double kNoteBeats[] = { 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 4.0 / 3.0, 2.0, 3.0, 4.0 };
static constexpr int kNumNotes = 14;

static juce::String fmtHz (float v) { return v >= 1000.0f ? heq::theme::num (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }

static juce::AudioProcessorValueTreeState::ParameterLayout ecoLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto hz = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return fmtHz (v); });
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, T ("Carácter"), StringArray { "Digital", "Cinta", T ("Analógico") }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::sync, 1 }, T ("Sincronizar al tempo"), true));
    NormalisableRange<float> tr (1.0f, 2000.0f, 0.1f); tr.setSkewForCentre (300.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::timeMs, 1 }, T ("Tiempo"), tr, 375.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, v < 100 ? 1 : 0).replaceCharacter ('.', ',') + " ms"; })));
    StringArray notes; for (auto* n : kNoteNames) notes.add (n);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::note, 1 }, T ("Figura"), notes, 8));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::feedback, 1 }, T ("Repeticiones"), NormalisableRange<float> (0, 100, 0.1f), 35.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::routing, 1 }, T ("Estéreo"), StringArray { T ("Estéreo"), "Ping-pong", "Mono" }, 0));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::offset, 1 }, T ("Desfase L/R"), NormalisableRange<float> (-50, 50, 0.1f), 0.0f, pct));
    NormalisableRange<float> lc (20.0f, 1000.0f, 1.0f); lc.setSkewForCentre (150.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::lowcut, 1 }, T ("Corte de graves"), lc, 120.0f, hz));
    NormalisableRange<float> hc (1000.0f, 20000.0f, 1.0f); hc.setSkewForCentre (6000.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::highcut, 1 }, T ("Corte de agudos"), hc, 8000.0f, hz));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::drive, 1 }, T ("Saturación"), NormalisableRange<float> (0, 100, 0.1f), 20.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::wow, 1 }, T ("Wow y flutter"), NormalisableRange<float> (0, 100, 0.1f), 25.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::age, 1 }, T ("Edad de la cinta"), NormalisableRange<float> (0, 100, 0.1f), 25.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::duck, 1 }, T ("Ducking"), NormalisableRange<float> (0, 24, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::mix, 1 }, T ("Mezcla"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::wetOnly, 1 }, T ("Solo efecto (envío)"), false));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> ecoPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // figuras: 2 = 1/16, 5 = 1/8, 6 = 1/8 con puntillo, 7 = 1/4 tresillo, 8 = 1/4, 9 = 1/4 con puntillo
    // Figuras: 2 = 1/16, 4 = 1/8 tresillo, 5 = 1/8, 6 = 1/8 con puntillo, 7 = 1/4 tresillo,
    // 8 = 1/4, 9 = 1/4 con puntillo, 11 = 1/2. Referencias: slapback de 80-120 ms en voz y guitarra
    // (rockabilly, Sun Records), corchea con puntillo en guitarra y voz pop, negra con ducking en
    // baladas, doblaje de 10-30 ms, repeticiones filtradas (corte de graves 150-300 Hz y agudos
    // 3-6 kHz) para que el eco no tape la fuente.
    return {
        P ("Instrumento/Voz", "Slap de rockabilly",          { { mode, 1 }, { ids::sync, 0 }, { timeMs, 110 }, { feedback, 8 }, { routing, 2 }, { lowcut, 200 }, { highcut, 5000 }, { drive, 30 }, { wow, 20 }, { age, 30 }, { mix, 25 } }),
        P ("Instrumento/Voz", "Corchea con puntillo",        { { mode, 0 }, { ids::sync, 1 }, { note, 6 }, { feedback, 30 }, { routing, 0 }, { lowcut, 250 }, { highcut, 6000 }, { duck, 9 }, { mix, 22 } }),
        P ("Instrumento/Voz", "Balada: negra con ducking",   { { mode, 1 }, { ids::sync, 1 }, { note, 8 }, { feedback, 35 }, { offset, 8 }, { lowcut, 200 }, { highcut, 5500 }, { drive, 15 }, { wow, 15 }, { age, 20 }, { duck, 12 }, { mix, 25 } }),
        P ("Instrumento/Voz", "Doblaje corto (ancho)",       { { mode, 0 }, { ids::sync, 0 }, { timeMs, 18 }, { feedback, 0 }, { routing, 0 }, { offset, 40 }, { lowcut, 150 }, { highcut, 12000 }, { mix, 30 } }),
        P ("Instrumento/Coros", "Ensanchar",                 { { mode, 0 }, { ids::sync, 0 }, { timeMs, 25 }, { feedback, 0 }, { offset, 45 }, { lowcut, 250 }, { highcut, 10000 }, { mix, 30 } }),
        P ("Instrumento/Coros", "Ping-pong de corchea",      { { mode, 0 }, { ids::sync, 1 }, { note, 5 }, { feedback, 25 }, { routing, 1 }, { lowcut, 300 }, { highcut, 6000 }, { duck, 6 }, { mix, 20 } }),
        P ("Instrumento/Coros", "Cinta suave",               { { mode, 1 }, { ids::sync, 1 }, { note, 8 }, { feedback, 30 }, { lowcut, 250 }, { highcut, 4500 }, { wow, 20 }, { age, 40 }, { mix, 22 } }),
        P ("Instrumento/Caja", "Eco de dub",                 { { mode, 1 }, { ids::sync, 1 }, { note, 9 }, { feedback, 70 }, { lowcut, 300 }, { highcut, 3000 }, { drive, 55 }, { wow, 30 }, { age, 50 }, { mix, 35 } }),
        P ("Instrumento/Caja", "Slap corto",                 { { mode, 0 }, { ids::sync, 0 }, { timeMs, 90 }, { feedback, 10 }, { lowcut, 250 }, { highcut, 7000 }, { mix, 18 } }),
        P ("Instrumento/Caja", "Corchea en ping-pong",       { { mode, 0 }, { ids::sync, 1 }, { note, 5 }, { feedback, 30 }, { routing, 1 }, { lowcut, 300 }, { highcut, 6000 }, { mix, 20 } }),
        P ("Instrumento/Bus de batería", "Slap de sala",     { { mode, 2 }, { ids::sync, 0 }, { timeMs, 70 }, { feedback, 10 }, { lowcut, 200 }, { highcut, 5000 }, { drive, 20 }, { mix, 12 } }),
        P ("Instrumento/Bus de batería", "Semicorcheas (groove)", { { mode, 0 }, { ids::sync, 1 }, { note, 2 }, { feedback, 20 }, { routing, 1 }, { lowcut, 400 }, { highcut, 8000 }, { mix, 12 } }),
        P ("Instrumento/Bus de batería", "Cinta sucia",      { { mode, 1 }, { ids::sync, 1 }, { note, 6 }, { feedback, 40 }, { lowcut, 300 }, { highcut, 3500 }, { drive, 60 }, { wow, 30 }, { age, 60 }, { mix, 18 } }),
        P ("Instrumento/Bajo", "Slap corto (rockabilly)",    { { mode, 1 }, { ids::sync, 0 }, { timeMs, 100 }, { feedback, 5 }, { routing, 2 }, { lowcut, 150 }, { highcut, 3000 }, { drive, 30 }, { mix, 15 } }),
        P ("Instrumento/Bajo", "Dub (corchea)",              { { mode, 2 }, { ids::sync, 1 }, { note, 5 }, { feedback, 30 }, { routing, 2 }, { lowcut, 300 }, { highcut, 2500 }, { drive, 30 }, { mix, 18 } }),
        P ("Instrumento/Bajo", "Sintético rítmico",          { { mode, 0 }, { ids::sync, 1 }, { note, 2 }, { feedback, 20 }, { routing, 1 }, { lowcut, 400 }, { highcut, 5000 }, { mix, 12 } }),
        P ("Instrumento/Guitarra eléctrica", "Eco de cinta clásico", { { mode, 1 }, { ids::sync, 1 }, { note, 6 }, { feedback, 45 }, { lowcut, 150 }, { highcut, 4500 }, { drive, 40 }, { wow, 35 }, { age, 40 }, { mix, 30 } }),
        P ("Instrumento/Guitarra eléctrica", "Analógico oscuro",      { { mode, 2 }, { ids::sync, 1 }, { note, 8 }, { feedback, 50 }, { lowcut, 120 }, { highcut, 3500 }, { drive, 30 }, { wow, 20 }, { mix, 28 } }),
        P ("Instrumento/Guitarra eléctrica", "Ping-pong de corcheas", { { mode, 0 }, { ids::sync, 1 }, { note, 5 }, { feedback, 40 }, { routing, 1 }, { lowcut, 200 }, { highcut, 7000 }, { mix, 25 } }),
        P ("Instrumento/Guitarra eléctrica", "Slap de rockabilly",    { { mode, 1 }, { ids::sync, 0 }, { timeMs, 120 }, { feedback, 10 }, { routing, 2 }, { lowcut, 150 }, { highcut, 4500 }, { drive, 35 }, { wow, 20 }, { age, 35 }, { mix, 30 } }),
        P ("Instrumento/Guitarra acústica", "Doblaje",       { { mode, 0 }, { ids::sync, 0 }, { timeMs, 22 }, { feedback, 0 }, { offset, 40 }, { lowcut, 200 }, { highcut, 12000 }, { mix, 25 } }),
        P ("Instrumento/Guitarra acústica", "Negra suave",   { { mode, 1 }, { ids::sync, 1 }, { note, 8 }, { feedback, 25 }, { lowcut, 250 }, { highcut, 5000 }, { wow, 15 }, { age, 20 }, { duck, 8 }, { mix, 18 } }),
        P ("Instrumento/Guitarra acústica", "Puntillo abierto", { { mode, 0 }, { ids::sync, 1 }, { note, 6 }, { feedback, 30 }, { routing, 1 }, { lowcut, 250 }, { highcut, 7000 }, { mix, 18 } }),
        P ("Instrumento/Piano", "Negra discreta",            { { mode, 0 }, { ids::sync, 1 }, { note, 8 }, { feedback, 20 }, { lowcut, 250 }, { highcut, 6000 }, { duck, 8 }, { mix, 15 } }),
        P ("Instrumento/Piano", "Tresillo de negra",         { { mode, 2 }, { ids::sync, 1 }, { note, 7 }, { feedback, 35 }, { lowcut, 150 }, { highcut, 5000 }, { drive, 20 }, { wow, 25 }, { mix, 22 } }),
        P ("Instrumento/Piano", "Cinta vieja",               { { mode, 1 }, { ids::sync, 1 }, { note, 9 }, { feedback, 40 }, { lowcut, 200 }, { highcut, 4000 }, { wow, 30 }, { age, 70 }, { mix, 22 } }),
        P ("Instrumento/Teclados y sintes", "Semicorcheas rítmicas", { { mode, 0 }, { ids::sync, 1 }, { note, 2 }, { feedback, 45 }, { routing, 1 }, { lowcut, 300 }, { highcut, 9000 }, { mix, 22 } }),
        P ("Instrumento/Teclados y sintes", "Lead con puntillo", { { mode, 0 }, { ids::sync, 1 }, { note, 6 }, { feedback, 40 }, { routing, 1 }, { lowcut, 300 }, { highcut, 7000 }, { duck, 10 }, { mix, 25 } }),
        P ("Instrumento/Teclados y sintes", "Pad: nube larga", { { mode, 2 }, { ids::sync, 1 }, { note, 11 }, { feedback, 75 }, { routing, 1 }, { lowcut, 200 }, { highcut, 4000 }, { drive, 25 }, { wow, 50 }, { mix, 35 } }),
        P ("Instrumento/Metales", "Slap de club",            { { mode, 2 }, { ids::sync, 0 }, { timeMs, 95 }, { feedback, 8 }, { lowcut, 200 }, { highcut, 5000 }, { mix, 15 } }),
        P ("Instrumento/Metales", "Negra con ducking",       { { mode, 0 }, { ids::sync, 1 }, { note, 8 }, { feedback, 25 }, { lowcut, 250 }, { highcut, 6000 }, { duck, 10 }, { mix, 18 } }),
        P ("Instrumento/Metales", "Trompeta de dub",         { { mode, 1 }, { ids::sync, 1 }, { note, 9 }, { feedback, 60 }, { lowcut, 300 }, { highcut, 3000 }, { drive, 40 }, { wow, 30 }, { age, 50 }, { mix, 30 } }),
        P ("Tarea/Envío de mezcla", "Negra en envío",        { { mode, 0 }, { ids::sync, 1 }, { note, 8 }, { feedback, 30 }, { lowcut, 200 }, { highcut, 6000 }, { mix, 100 }, { wetOnly, 1 } }),
        P ("Tarea/Envío de mezcla", "Cinta en envío",        { { mode, 1 }, { ids::sync, 1 }, { note, 6 }, { feedback, 35 }, { lowcut, 180 }, { highcut, 5000 }, { drive, 30 }, { wow, 25 }, { age, 30 }, { mix, 100 }, { wetOnly, 1 } }),
        P ("Tarea/Envío de mezcla", "Slap en envío",         { { mode, 1 }, { ids::sync, 0 }, { timeMs, 110 }, { feedback, 8 }, { lowcut, 200 }, { highcut, 5000 }, { drive, 25 }, { mix, 100 }, { wetOnly, 1 } }),
        P ("Tarea/Efecto", "Espiral de dub",                 { { mode, 1 }, { ids::sync, 1 }, { note, 9 }, { feedback, 85 }, { lowcut, 250 }, { highcut, 2800 }, { drive, 60 }, { wow, 40 }, { age, 60 }, { mix, 40 } }),
        P ("Tarea/Efecto", "Eco de estadio",                 { { mode, 0 }, { ids::sync, 0 }, { timeMs, 420 }, { feedback, 30 }, { offset, 12 }, { lowcut, 250 }, { highcut, 5000 }, { duck, 8 }, { mix, 20 } }),
        P ("Tarea/Efecto", "Cinta muy gastada",              { { mode, 1 }, { ids::sync, 1 }, { note, 8 }, { feedback, 55 }, { lowcut, 200 }, { highcut, 4000 }, { drive, 45 }, { wow, 60 }, { age, 100 }, { mix, 30 } }),
        P ("Tarea/Postproducción", "Megafonía de estadio",   { { mode, 0 }, { ids::sync, 0 }, { timeMs, 260 }, { feedback, 40 }, { routing, 2 }, { lowcut, 500 }, { highcut, 3500 }, { mix, 30 } }),
        P ("Tarea/Postproducción", "Valle (montañas)",       { { mode, 0 }, { ids::sync, 0 }, { timeMs, 650 }, { feedback, 45 }, { offset, 20 }, { lowcut, 300 }, { highcut, 3000 }, { mix, 25 } }),
    };
}

// ============================================================================
class EcoProcessor : public hs::PluginBase
{
public:
    EcoProcessor() : PluginBase (ecoLayout(), "Eco", ecoPresets(), "Eco Charlie DL") {}

    // Cola: lo que tardan las repeticiones en bajar 60 dB (como mucho 60 s)
    double getTailLengthSeconds() const override
    {
        const double fb = juce::jlimit (0.0, 0.999, v (ids::feedback) / 100.0), t = delayMs() / 1000.0 * (1.0 + std::abs (v (ids::offset)) / 100.0);
        if (fb < 0.001) return t + 0.05;
        return juce::jmin (60.0, t * (1.0 + 60.0 / (-20.0 * std::log10 (fb))) + 0.1);
    }

    // Tiempo actual (ms) del lado izquierdo, segun tempo o mando
    double delayMs() const
    {
        if (bv (ids::sync)) return 60000.0 / bpm.load() * kNoteBeats[juce::jlimit (0, kNumNotes - 1, iv (ids::note))];
        return v (ids::timeMs);
    }

    void prepare (double sr, int, int) override
    {
        int n = 1; while (n < (int) (sr * 4.2)) n <<= 1;
        for (auto& b : buf) b.assign ((size_t) n, 0.0f);
        mask = n - 1;
        resetState();
    }

    void resetState() override
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        w = 0; curD[0] = curD[1] = -1; lastLow = lastHigh = -1; lastMode = -1; duckEnv = 0; wowPh = flPh = 0;
        for (auto& c : filt) for (auto& f : c) f.reset();
        lpZ.fill (0.0); hpZ.fill (0.0); dropG = dropTarget = 1.0; dropCount = 0; lastAge = -1;
        fbL = fbR = 0; wetS = 0.0f; dryS = 1.0f;
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) if (*b > 20.0 && *b < 400.0) bpm = *b;

        const int n = buffer.getNumSamples();
        blockInPk = buffer.getMagnitude (0, n); blockN = n;
        const int m = juce::jlimit (0, 2, iv (ids::mode));
        const bool wetOnlyOn = bv (ids::wetOnly);
        const float mixP = wetOnlyOn ? 1.0f : v (ids::mix) / 100.0f;
        const float dryG = wetOnlyOn ? 0.0f : juce::jmin (1.0f, 2.0f * (1.0f - mixP));
        const float wetG = juce::jmin (1.0f, 2.0f * mixP);
        if (wetG <= 0.0f && wetS <= 0.0f)
        {
            // a 0 % la senal queda intacta, pero la linea sigue grabando: al subir
            // la mezcla los ecos aparecen con naturalidad, sin restos viejos
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                buf[0][(size_t) w] = buffer.getSample (0, i); buf[1][(size_t) w] = buffer.getSample (nCh > 1 ? 1 : 0, i);
                w = (w + 1) & mask;
            }
            pushTaps(); return;
        }

        const double baseMs = juce::jlimit (1.0, 2000.0, delayMs());
        const double off = v (ids::offset) / 100.0;
        double target[2] = { baseMs * fs / 1000.0, baseMs * (1.0 + off) * fs / 1000.0 };
        for (auto& t : target) t = juce::jlimit (2.0, (double) mask - 8.0, t);
        if (curD[0] < 0) { curD[0] = target[0]; curD[1] = target[1]; }
        // Cambio de tiempo: deslizamiento (en cinta, mas lento y con cambio de tono)
        const double glide = 1.0 - std::exp (-1.0 / ((m == 1 ? 0.25 : m == 2 ? 0.12 : 0.05) * fs));

        // Repeticiones: curva como en las unidades de cinta (a medio recorrido cada eco baja ~4-5 dB),
        // no lineal: con el mando lineal los ecos se apagaban de golpe
        const float fb = juce::jmin (1.0f, std::sqrt (v (ids::feedback) / 100.0f));
        const double ageA = m == 0 ? 0.0 : v (ids::age) / 100.0;
        const int routing = iv (ids::routing);
        // filtros: en analogico, el corte de agudos se oscurece mas
        const double lc = v (ids::lowcut);
        const double hc = std::min ((double) v (ids::highcut) * (m == 2 ? 0.55 : m == 1 ? 0.8 : 1.0), 0.45 * fs);
        if (std::abs (lc - lastLow) > 0.5 || std::abs (hc - lastHigh) > 0.5 || m != lastMode)
        {
            // los cortes dan forma al eco a la salida (12 dB/oct)...
            for (auto& c : filt) { c[0].highPass (lc, fs); c[1].lowPass (hc, fs); c[2].lowPass (m == 0 ? std::min (19000.0, 0.45 * fs) : hc * 1.4, fs); }
            lastLow = lc; lastHigh = hc; lastMode = m;
        }
        if (std::abs (ageA - lastAge) > 1e-4 || m != lastMode2 || std::abs (hc - lastHc2) > 0.5 || std::abs (lc - lastLc2) > 0.5)
        {
            // ...y dentro del bucle cada pasada pierde poco (6 dB/oct): el eco se oscurece de forma progresiva.
            // La edad de la cinta baja ese techo: cinta nueva ~14 kHz, muy gastada ~4 kHz
            const double loopTop = m == 0 ? hc : m == 1 ? std::min (hc * 1.3, 14000.0 - 10000.0 * ageA) : std::min (hc * 1.1, 8000.0 - 5000.0 * ageA);
            const double loopLow = std::max (lc * 0.5, m == 0 ? 20.0 : 40.0 + 90.0 * ageA);
            loopLpC = std::exp (-juce::MathConstants<double>::twoPi * std::min (loopTop, 0.45 * fs) / fs);
            loopHpC = std::exp (-juce::MathConstants<double>::twoPi * loopLow / fs);
            lastAge = ageA; lastMode2 = m; lastHc2 = hc; lastLc2 = lc;
        }
        const float drive = m == 0 ? 0.0f : juce::jmin (1.0f, v (ids::drive) / 100.0f + 0.25f * (float) ageA);
        const float driveK = 1.0f + 6.0f * drive;
        const double wowAmt = m == 0 ? 0.0 : v (ids::wow) / 100.0 * (1.0 + 1.2 * ageA);
        const double wowDepth = wowAmt * (m == 1 ? 0.0022 : 0.0012) * fs, flDepth = wowAmt * (m == 1 ? 0.00025 * (1.0 + 1.5 * ageA) : 0.0) * fs;
        const double dropK = 1.0 - std::exp (-1.0 / (0.08 * fs));   // pequenas perdidas de nivel de la cinta gastada (sin soplido)
        const double wowInc = juce::MathConstants<double>::twoPi * (m == 1 ? 0.55 : 0.9) / fs, flInc = juce::MathConstants<double>::twoPi * 6.3 / fs;
        const double duckDb = v (ids::duck);
        const double dA = 1.0 - std::exp (-1.0 / (0.01 * fs)), dR = 1.0 - std::exp (-1.0 / (0.20 * fs));

        const float kMix = 1.0f - std::exp (-1.0f / (0.01f * (float) fs));
        auto sat = [&] (float x) { return drive > 0.0f ? std::tanh (x * driveK) / driveK : x; };

        for (int i = 0; i < n; ++i)
        {
            const float inL = buffer.getSample (0, i), inR = buffer.getSample (nCh > 1 ? 1 : 0, i);
            for (int c = 0; c < 2; ++c) curD[c] += glide * (target[c] - curD[c]);
            wowPh += wowInc; if (wowPh > juce::MathConstants<double>::twoPi) wowPh -= juce::MathConstants<double>::twoPi;
            flPh += flInc; if (flPh > juce::MathConstants<double>::twoPi) flPh -= juce::MathConstants<double>::twoPi;
            const double modS = wowDepth * (1.0 + std::sin (wowPh)) + flDepth * (1.0 + std::sin (flPh));

            float yL = read (0, curD[0] + modS), yR = read (1, curD[1] + modS * (routing == 2 ? 1.0 : 1.03));

            // Realimentacion filtrada (y saturada en cinta y analogico)
            // cinta gastada: el nivel baila un poco (hasta ~1,5 dB) de forma lenta y aleatoria
            if (ageA > 0.0)
            {
                if (--dropCount <= 0) { dropTarget = 1.0 - ageA * 0.16 * rng.nextDouble(); dropCount = (int) (fs * (0.05 + 0.2 * rng.nextDouble())); }
                dropG += dropK * (dropTarget - dropG);
            }
            else dropG = 1.0;
            auto loop = [&] (int c, float x)
            {
                double y = x;
                lpZ[(size_t) c] = y + loopLpC * (lpZ[(size_t) c] - y); y = lpZ[(size_t) c];
                hpZ[(size_t) c] = y + loopHpC * (hpZ[(size_t) c] - y); y -= hpZ[(size_t) c];
                return sat ((float) (y * dropG));
            };
            float wL, wR;
            if (routing == 1)        // ping-pong: entra por la izquierda y rebota
            {
                const float mono = 0.5f * (inL + inR);
                wL = mono + fb * loop (0, yR);
                wR = fb * loop (1, yL);
            }
            else if (routing == 2)   // mono
            {
                const float mono = 0.5f * (inL + inR);
                wL = mono + fb * loop (0, yL); wR = wL; yR = yL;
            }
            else { wL = inL + fb * loop (0, yL); wR = inR + fb * loop (1, yR); }
            buf[0][(size_t) w] = juce::jlimit (-4.0f, 4.0f, wL);
            buf[1][(size_t) w] = juce::jlimit (-4.0f, 4.0f, wR);
            w = (w + 1) & mask;

            // Salida de los ecos: la primera repeticion ya pasa por los filtros
            float oL = (float) filt[0][2].process (filt[0][1].process (filt[0][0].process (yL))), oR = (float) filt[1][2].process (filt[1][1].process (filt[1][0].process (yR)));

            float dg = 1.0f;
            if (duckDb > 0.01)
            {
                const double lv = std::max (std::abs (inL), std::abs (inR));
                duckEnv += (lv > duckEnv ? dA : dR) * (lv - duckEnv);
                dg = (float) dyn::dbToGain (-juce::jlimit (0.0, duckDb, (dyn::gainToDb (duckEnv) + 30.0) * 0.5));
            }
            wetS += kMix * (wetG - wetS); dryS += kMix * (dryG - dryS);   // mezcla suavizada (sin escalones)
            if (std::abs (wetS - wetG) < 1e-6f) wetS = wetG;
            if (std::abs (dryS - dryG) < 1e-6f) dryS = dryG;
            buffer.setSample (0, i, inL * dryS + oL * dg * wetS);
            if (nCh > 1) buffer.setSample (1, i, inR * dryS + oR * dg * wetS);
        }
        pushTaps();
    }

    std::atomic<double> bpm { 120.0 };
    hs::ScopeRing<float, 300> src;   // nivel de entrada (dB) cada ~10 ms: lanza los frentes de onda
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Eco Charlie DL"; }

private:
    void pushTaps()
    {
        accIn = std::max (accIn, blockInPk); accN += blockN;
        const int hop = juce::jmax (1, (int) (fs * 0.01));
        while (accN >= hop) { src.push ((float) dyn::gainToDb (accIn)); accN -= hop; accIn = 0; }
    }
    float blockInPk = 0, accIn = 0; int blockN = 0, accN = 0;

    // Lectura con interpolacion cubica (Hermite)
    inline float read (int c, double d) const
    {
        const double pos = (double) w - d;
        const int i0 = (int) std::floor (pos);
        const float f = (float) (pos - i0);
        const auto& b = buf[(size_t) c];
        const float xm1 = b[(size_t) ((i0 - 1) & mask)], x0 = b[(size_t) (i0 & mask)], x1 = b[(size_t) ((i0 + 1) & mask)], x2 = b[(size_t) ((i0 + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    std::array<std::vector<float>, 2> buf;
    int w = 0, mask = 0, lastMode = -1;
    double curD[2] { -1, -1 }, lastLow = -1, lastHigh = -1, duckEnv = 0, wowPh = 0, flPh = 0;
    float fbL = 0, fbR = 0, wetS = 0.0f, dryS = 1.0f;
    std::array<std::array<dyn::Biquad, 3>, 2> filt;
    std::array<double, 2> lpZ {}, hpZ {};
    double loopLpC = 0, loopHpC = 0, lastAge = -1, lastHc2 = -1, lastLc2 = -1, dropG = 1.0, dropTarget = 1.0;
    int lastMode2 = -1, dropCount = 0;
    juce::Random rng { 1234 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EcoProcessor)
};

// ============================================================================
class EcoDisplay : public juce::Component, private juce::Timer
{
public:
    explicit EcoDisplay (EcoProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); }
    ~EcoDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        static const char* surf[] = { "DIGITAL · DOS PAREDES DE CRISTAL", "CINTA · DOS MONTAÑAS", "ANALÓGICO · DOS MUROS DE LADRILLO" };
        g.drawText (T ("EL ECO REBOTA ENTRE ") + T (surf[juce::jlimit (0, 2, proc.iv (ids::mode))]).fromFirstOccurrenceOf ("· ", false, false)
                    + T ("  ·  ") + T (surf[juce::jlimit (0, 2, proc.iv (ids::mode))]).upToFirstOccurrenceOf (" ·", false, false), title, juce::Justification::centredLeft);
        {
            auto lg = title.withTrimmedRight (10);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (theme::bandColour (5)); g.drawText (T ("■ DERECHA"), lg.removeFromRight (90), juce::Justification::centredRight);
            g.setColour (kAccent); g.drawText (T ("■ IZQUIERDA"), lg.removeFromRight (100), juce::Justification::centredRight);
        }
        a.removeFromTop (6);
        auto scene = a.removeFromTop (a.getHeight() * 0.64f);
        a.removeFromTop (10);
        paintScene (g, scene);
        paintTimeline (g, a);
    }

private:
    // ------------------------------------------------------------------
    //  Frentes de onda: cada golpe sale del avion, va a la pared, vuelve
    //  (eso es un eco) y sale otra vez mas flojo segun las Repeticiones.
    // ------------------------------------------------------------------
    struct Front { double born = -1; float strength = 0; };
    static constexpr int kFronts = 10;
    std::array<Front, kFronts> fronts {};
    double now = 0, lastSpawn = -10;
    float envDb = -100;

    void timerCallback() override
    {
        now += 1.0 / 30.0;
        float inDb = -100;
        for (int i = 0; i < 4; ++i) inDb = std::max (inDb, proc.src.ago (i));
        float floorDb = 0;
        for (int i = 4; i < 24; ++i) floorDb = std::min (floorDb, proc.src.ago (i));
        const float wet = proc.bv (ids::wetOnly) ? 1.0f : proc.v (ids::mix) / 100.0f;
        if (wet > 0.0f && inDb > -45.0f && (inDb > floorDb + 5.0f || inDb > envDb + 6.0f) && now - lastSpawn > 0.15)
        {
            auto& f = *std::min_element (fronts.begin(), fronts.end(), [] (const Front& x, const Front& y) { return x.strength < y.strength || (x.strength == y.strength && x.born < y.born); });
            f.born = now; f.strength = juce::jlimit (0.4f, 1.0f, (inDb + 50.0f) / 35.0f);
            lastSpawn = now;
        }
        envDb = inDb > envDb ? inDb : envDb - 1.2f;
        const double fb = proc.v (ids::feedback) / 100.0, ms = juce::jmax (1.0, proc.delayMs());
        for (auto& f : fronts)
            if (f.strength > 0)
            {
                const int k = (int) ((now - f.born) * 1000.0 / ms);
                if (now - f.born > 30.0 || f.strength * std::pow (fb, k) < 0.03) f.strength = 0;
            }
        repaint();
    }

    // posicion de la pared: escala logaritmica del tiempo (20 ms .. 2 s)
    static float gapFor (double ms, float half)
    {
        const float t = (float) juce::jlimit (0.0, 1.0, std::log (juce::jmax (20.0, ms) / 20.0) / std::log (100.0));
        return half * (0.12f + 0.8f * t);
    }

    static float noise (float x, int seed)   // relieve determinista
    {
        return 0.5f * std::sin (x * 0.021f + seed) + 0.3f * std::sin (x * 0.053f + seed * 2.1f) + 0.2f * std::sin (x * 0.13f + seed * 0.7f);
    }

    void paintSurface (juce::Graphics& g, juce::Rectangle<float> S, float wallX, bool left, int m, float ground)
    {
        using juce::Colour;
        const float edge = left ? S.getX() : S.getRight();
        const float x0 = juce::jmin (edge, wallX), x1 = juce::jmax (edge, wallX);
        const float top = S.getY() + S.getHeight() * 0.08f;
        if (m == 1)   // montana: ladera hacia fuera, cara de roca hacia el valle
        {
            juce::Path mtn; mtn.startNewSubPath (edge, ground);
            const int seed = left ? 3 : 7;
            const float span = x1 - x0;
            for (int i = 0; i <= 40; ++i)
            {
                const float t = i / 40.0f;
                const float xx = left ? x0 + t * span : x1 - t * span;
                const float hgt = (ground - top) * (0.55f + 0.38f * t + 0.1f * noise (xx, seed));
                mtn.lineTo (xx, ground - juce::jmin (ground - top, hgt));
            }
            // cara del acantilado, con salientes
            for (int i = 0; i <= 12; ++i)
            {
                const float t = i / 12.0f;
                const float yy = ground - (ground - top) * (0.93f - 0.93f * t);
                mtn.lineTo (wallX + (left ? -1.0f : 1.0f) * (4.0f + 5.0f * std::abs (noise (yy * 3.0f, seed))), yy);
            }
            mtn.lineTo (wallX, ground); mtn.closeSubPath();
            juce::ColourGradient mg (Colour (0xff9c6b3f), wallX, top, Colour (0xff3d2a1c), edge, ground, false);
            g.setGradientFill (mg); g.fillPath (mtn);
            juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (mtn);
            g.setColour (Colour (0x22000000));
            for (float yy = top; yy < ground; yy += 14.0f) g.drawLine (x0, yy + noise (yy, seed) * 6, x1, yy + 8 + noise (yy + 50, seed) * 6, 1.4f);
            juce::Path snow;   // nieve en lo alto
            g.setColour (Colour (0xccf4f1ea));
            for (int i = 0; i < 3; ++i)
            {
                const float t = 0.7f + 0.1f * i, xx = left ? x0 + t * span : x1 - t * span;
                const float hgt = (ground - top) * (0.55f + 0.38f * t + 0.1f * noise (xx, seed));
                g.fillEllipse (xx - 14, ground - hgt - 2, 28, 9);
            }
            g.setColour (Colour (0xffd9b48a).withAlpha (0.8f)); g.strokePath (mtn, juce::PathStrokeType (1.2f));
        }
        else if (m == 2)   // muro de ladrillo
        {
            auto wall = juce::Rectangle<float> (x0, top + (ground - top) * 0.12f, x1 - x0, ground - top - (ground - top) * 0.12f);
            g.setColour (Colour (0xff8e3b28)); g.fillRect (wall);
            const float bh = juce::jmax (8.0f, wall.getHeight() / 18.0f), bw = bh * 2.4f;
            int row = 0;
            for (float yy = wall.getY(); yy < wall.getBottom(); yy += bh, ++row)
            {
                g.setColour (Colour (0xff4a2015)); g.drawHorizontalLine ((int) yy, wall.getX(), wall.getRight());
                const float shift = (row % 2) * bw * 0.5f;
                for (float xx = (left ? wall.getRight() : wall.getX()) + (left ? -shift : shift); left ? xx > wall.getX() : xx < wall.getRight(); xx += left ? -bw : bw)
                {
                    g.drawVerticalLine ((int) xx, yy, juce::jmin (yy + bh, wall.getBottom()));
                    const float hue = 0.5f + 0.5f * noise (xx + yy * 3.0f, row);
                    g.setColour (Colour (0xffb5543a).withAlpha (0.12f + 0.2f * hue));
                    g.fillRect (left ? xx - bw + 1 : xx + 1, yy + 1, bw - 2, bh - 2);
                    g.setColour (Colour (0xff4a2015));
                }
            }
            g.setColour (Colour (0xffcfc6b8)); g.fillRect (wall.withHeight (6.0f).translated (0, -6));   // albardilla
        }
        else   // cristal y acero
        {
            auto wall = juce::Rectangle<float> (x0, top, x1 - x0, ground - top);
            juce::ColourGradient cg (Colour (0xff5fa8c8).withAlpha (0.55f), wallX, top, Colour (0xff1e4a62).withAlpha (0.8f), edge, ground, false);
            g.setGradientFill (cg); g.fillRect (wall);
            g.setColour (Colour (0xffcfe6f2).withAlpha (0.7f));
            const float pw = juce::jmax (26.0f, wall.getWidth() / 5.0f), ph = wall.getHeight() / 6.0f;
            for (float xx = wallX; left ? xx > x0 : xx < x1; xx += left ? -pw : pw) g.drawLine (xx, top, xx, ground, 2.0f);
            for (float yy = top; yy < ground; yy += ph) g.drawHorizontalLine ((int) yy, x0, x1);
            juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (wall.toNearestInt());
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            for (float k = 0; k < 3; ++k)
            {
                juce::Path hl; const float bx = x0 + (x1 - x0) * (0.2f + 0.3f * k);
                hl.addQuadrilateral (bx, top, bx + 18, top, bx - 40, ground, bx - 58, ground);
                g.fillPath (hl);
            }
            g.setColour (Colour (0xffe8f4fa)); g.drawLine (wallX, top, wallX, ground, 3.0f);
        }
    }

    void paintScene (juce::Graphics& g, juce::Rectangle<float> S)
    {
        using juce::Colour;
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (S.toNearestInt());
        const int m = juce::jlimit (0, 2, proc.iv (ids::mode)), routing = proc.iv (ids::routing);
        const double ms = juce::jmax (1.0, proc.delayMs()), off = proc.v (ids::offset) / 100.0;
        const double msL = ms, msR = routing == 0 ? ms * (1.0 + off) : ms;
        const double fb = proc.v (ids::feedback) / 100.0;
        // en Digital la saturacion y el wow no actuan: tampoco se dibujan
        const float wow = m == 0 ? 0.0f : proc.v (ids::wow) / 100.0f, drive = m == 0 ? 0.0f : proc.v (ids::drive) / 100.0f;
        const float hcN = (float) juce::jlimit (0.0, 1.0, std::log (proc.v (ids::highcut) / 1000.0) / std::log (20.0));   // 0 oscuro .. 1 abierto

        // cielo y suelo del valle
        juce::ColourGradient sky (Colour (0xff0f2236), S.getX(), S.getY(), Colour (0xff2a4d6b), S.getX(), S.getBottom(), false);
        g.setGradientFill (sky); g.fillRoundedRectangle (S, 6.0f);
        const float ground = S.getBottom() - S.getHeight() * 0.13f;
        g.setColour (m == 1 ? Colour (0xff2e3a22) : Colour (0xff1a2633)); g.fillRect (S.withTop (ground));
        const float cx = S.getCentreX(), cy = S.getY() + (ground - S.getY()) * 0.55f;
        const float half = S.getWidth() * 0.5f;
        const float gL = gapFor (msL, half), gR = gapFor (msR, half);
        const float xL = cx - gL, xR = cx + gR;
        paintSurface (g, S, xL, true, m, ground);
        paintSurface (g, S, xR, false, m, ground);

        // distancias reales: el sonido va y vuelve (343 m/s)
        auto dim = [&] (float xa, float xb, double tms, float yy)
        {
            g.setColour (theme::paper.withAlpha (0.55f));
            g.drawLine (xa + 2, yy, xb - 2, yy, 1.0f);
            g.drawLine (xa + 2, yy - 4, xa + 2, yy + 4, 1.0f); g.drawLine (xb - 2, yy - 4, xb - 2, yy + 4, 1.0f);
            const double metres = 343.0 * tms / 2000.0;
            g.setFont (theme::font (9.5f, 700, 0.08f));
            const juce::String txt = (metres >= 100 ? juce::String (juce::roundToInt (metres)) : heq::theme::num (metres, 1)) + " m";
            auto tb = juce::Rectangle<float> (0, 0, 56, 14).withCentre ({ (xa + xb) * 0.5f, yy });
            g.setColour (Colour (0xff142c40)); g.fillRoundedRectangle (tb, 7.0f);
            g.setColour (theme::paper.withAlpha (0.9f)); g.drawText (txt, tb, juce::Justification::centred);
        };
        const float dimY = ground + (S.getBottom() - ground) * 0.5f;
        dim (xL, cx, msL, dimY); dim (cx, xR, msR, dimY);

        // frentes de onda
        const auto colL = routing == 2 ? theme::paper : kAccent, colR = routing == 2 ? theme::paper : theme::bandColour (5);
        float flashL = 0, flashR = 0;
        auto drawFront = [&] (float x, bool facingRight, float amp, int bounce, juce::Colour c)
        {
            if (amp < 0.02f) return;
            const float soft = m == 0 ? 0.0f : (m == 1 ? 1.0f : 0.7f);
            const float dark = juce::jlimit (0.0f, 0.75f, bounce * (0.05f + 0.12f * (1.0f - hcN)) * (0.5f + soft));
            const auto col = c.interpolatedWith (Colour (0xff142c40), dark).interpolatedWith (Colour (0xffe8590c), drive * 0.35f);
            const float H = (ground - S.getY()) * 0.42f, bulge = 16.0f * (facingRight ? 1.0f : -1.0f);
            juce::Path p;
            for (int i = 0; i <= 24; ++i)
            {
                const float t = i / 24.0f, yy = cy - H + 2 * H * t;
                const float w = wow * 4.0f * std::sin (t * 5.0f + (float) now * 3.0f);
                const float xx = x + bulge * std::sin (juce::MathConstants<float>::pi * t) + w;
                if (i == 0) p.startNewSubPath (xx, yy); else p.lineTo (xx, yy);
            }
            const float width = 1.8f + bounce * soft * 1.3f + drive * 1.5f;
            g.setColour (col.withAlpha (amp * 0.22f)); g.strokePath (p, juce::PathStrokeType (width + 6.0f + soft * bounce * 2.0f));
            g.setColour (col.withAlpha (juce::jmin (1.0f, amp))); g.strokePath (p, juce::PathStrokeType (width));
        };
        auto tri = [] (double ph) { const double f = ph - std::floor (ph); return 1.0 - std::abs (2.0 * f - 1.0); };   // 0 -> 1 -> 0
        for (auto& f : fronts)
        {
            if (f.strength <= 0) continue;
            const double tau = (now - f.born) * 1000.0;
            if (routing == 1)   // ping-pong: centro -> izquierda -> derecha -> izquierda...
            {
                const double u = tau / ms;   // en tiempos de eco
                const int k = (int) std::floor (u);
                const float amp = f.strength * (float) std::pow (fb, juce::jmax (0, k));
                const double ph = u + 0.5 - std::floor (u + 0.5);   // 0..1 entre paredes
                const int leg = (int) std::floor (u + 0.5);
                const bool goingRight = (leg % 2) == 1;
                float px;
                if (leg == 0) px = cx - gL * (float) (u * 2.0);   // primer medio tramo
                else px = goingRight ? xL + (xR - xL) * (float) ph : xR - (xR - xL) * (float) ph;
                drawFront (px, leg == 0 ? false : goingRight, amp, k, goingRight ? colR : colL);
                const double near = std::abs (u - std::round (u));
                if (k >= 1 && near < 0.06) { auto& fl = (k % 2) ? flashL : flashR; fl = std::max (fl, amp * (float) (1.0 - near / 0.06)); }
            }
            else
            {
                for (int side = 0; side < 2; ++side)
                {
                    const double sms = side == 0 ? msL : msR;
                    const double u = tau / sms;
                    const int k = (int) std::floor (u);
                    const float amp = f.strength * (float) std::pow (fb, k);
                    const float d = (side == 0 ? gL : gR) * (float) tri (u);
                    const bool outgoing = u - k < 0.5;
                    const float px = side == 0 ? cx - d : cx + d;
                    drawFront (px, side == 0 ? ! outgoing : outgoing, amp, k, side == 0 ? colL : colR);
                    const double near = u - k;
                    if (k >= 1 && near < 0.08) { auto& fl = side == 0 ? flashL : flashR; fl = std::max (fl, amp * (float) (1.0 - near / 0.08)); }
                    if (routing == 2) break;   // mono: un solo eco centrado
                }
            }
        }

        // avion de frente en el centro: se ilumina cuando le llega un eco
        {
            const float ws = juce::jmin (60.0f, S.getWidth() * 0.05f);
            for (int side = 0; side < 2; ++side)
            {
                const float fl = side == 0 ? flashL : flashR;
                if (fl <= 0.02f) continue;
                const auto c = side == 0 ? colL : colR;
                juce::ColourGradient gl (c.withAlpha (0.6f * fl), cx + (side == 0 ? -ws * 0.4f : ws * 0.4f), cy, c.withAlpha (0.0f), cx + (side == 0 ? -ws * 1.6f : ws * 1.6f), cy, true);
                g.setGradientFill (gl); g.fillEllipse (cx - ws * 1.6f, cy - ws * 1.2f, ws * 3.2f, ws * 2.4f);
            }
            g.setColour (theme::paper);
            g.fillRoundedRectangle (cx - ws, cy - 2.5f, ws * 2.0f, 5.0f, 2.5f);          // alas
            g.fillEllipse (cx - 7, cy - 7, 14, 14);                                        // fuselaje
            g.fillRoundedRectangle (cx - ws * 0.35f, cy - 13, ws * 0.7f, 3.5f, 1.5f);      // estabilizador
            g.fillRect (cx - 1.5f, cy - 20, 3.0f, 14.0f);                                   // deriva
            g.setColour (Colour (0xff142c40)); g.fillEllipse (cx - 3.5f, cy - 3.5f, 7, 7);
            g.setColour (theme::paper.withAlpha (0.6f));
            g.fillEllipse (cx - ws * 0.55f - 3, cy + 2, 6, 6); g.fillEllipse (cx + ws * 0.55f - 3, cy + 2, 6, 6);   // motores
        }

        // rotulo de tiempo
        g.setFont (theme::font (10.0f, 700, 0.12f));
        juce::String st;
        if (proc.bv (ids::sync)) st << heq::theme::num (proc.bpm.load(), 1) << " BPM  ·  " << kNoteNames[juce::jlimit (0, kNumNotes - 1, proc.iv (ids::note))] << " = ";
        st << juce::String (ms, ms < 100 ? 1 : 0).replaceCharacter ('.', ',') << " ms";
        if (routing == 0 && std::abs (off) > 0.001) st << T ("  ·  DCHA ") << juce::String (msR, 0) << " ms";
        st << (routing == 1 ? T ("  ·  PING-PONG") : routing == 2 ? T ("  ·  MONO") : juce::String());
        auto box = juce::Rectangle<float> (S.getX() + 10, S.getY() + 8, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), st) + 24, 22);
        g.setColour (Colour (0xff142c40).withAlpha (0.85f)); g.fillRoundedRectangle (box, 11.0f);
        g.setColour (theme::paper.withAlpha (0.9f)); g.drawText (st, box, juce::Justification::centred);
    }

    void paintTimeline (juce::Graphics& g, juce::Rectangle<float> a)
    {
        g.setColour (theme::paper.withAlpha (0.7f)); g.setFont (theme::font (9.0f, 700, 0.15f));
        g.drawText (T ("LÍNEA DE TIEMPO DE LOS ECOS"), a.removeFromTop (14), juce::Justification::centredLeft);
        auto plot = a.withTrimmedBottom (14);
        const double ms = proc.delayMs(), off = proc.v (ids::offset) / 100.0;
        const double fb = proc.v (ids::feedback) / 100.0;
        const int routing = proc.iv (ids::routing), m = proc.iv (ids::mode);
        const double span = juce::jlimit (400.0, 10000.0, std::max (2000.0, ms * 8.5));
        auto x = [&] (double t) { return plot.getX() + plot.getWidth() * (float) (t / span); };
        const float mid = plot.getCentreY(), hh = plot.getHeight() * 0.5f - 3;
        g.setColour (theme::paper.withAlpha (0.12f)); g.drawHorizontalLine ((int) mid, plot.getX(), plot.getRight());
        g.setFont (theme::font (9.0f, 600));
        const double stepMs = span > 6000 ? 1000 : span > 2500 ? 500 : span > 1000 ? 250 : 100;
        for (double t = 0; t <= span; t += stepMs)
        {
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawVerticalLine ((int) x (t), plot.getY(), plot.getBottom());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (t >= 1000 ? heq::theme::num (t / 1000.0, 2) + " s" : juce::String ((int) t) + " ms",
                        juce::Rectangle<float> (x (t) - 30, plot.getBottom() + 1, 60, 12), juce::Justification::centred);
        }
        g.setColour (theme::paper.withAlpha (0.8f));
        g.fillRect (x (0) - 1.5f, mid - hh, 3.0f, 2 * hh);
        auto bar = [&] (double t, double amp, bool right, int k)
        {
            if (t > span || amp < 0.004) return;
            const float hgt = (float) (std::pow (amp, 0.5) * hh);
            const float dark = (float) juce::jlimit (0.0, 0.7, k * (m == 0 ? 0.04 : m == 1 ? 0.08 : 0.11));
            auto col = (right ? theme::bandColour (5) : kAccent).interpolatedWith (theme::navyDeep, dark);
            g.setColour (col);
            if (routing == 2) g.fillRect (x (t) - 2.5f, mid - hgt, 5.0f, 2 * hgt);
            else if (right) g.fillRect (x (t) - 2.5f, mid, 5.0f, hgt);
            else g.fillRect (x (t) - 2.5f, mid - hgt, 5.0f, hgt);
        };
        for (int k = 1; k < 64; ++k)
        {
            const double amp = std::pow (fb, k - 1);
            if (routing == 1) bar (ms * k, amp, (k % 2) == 0, k);
            else
            {
                bar (ms * k, amp, false, k);
                if (routing == 0) bar (ms * (1.0 + off) * k, amp, true, k);
            }
            if (fb <= 0.0) break;
        }
    }

    EcoProcessor& proc;
    juce::Image plane;
};

class EcoPanel : public vintage::ModePanel, private juce::Timer
{
public:
    explicit EcoPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s), state (s)
    {
        mode = combo (ids::mode, T ("CARÁCTER"), T ("Digital: limpio. Cinta: con wow, saturación y ecos que se oscurecen. Analógico: oscuro y redondo"));
        mode->box->setItems ({ "Digital", "Cinta", T ("Analógico") });
        syn = toggle (ids::sync, T ("SINCRONIZAR AL TEMPO"), kAccent, T ("Encendido: el tiempo sigue el tempo de la sesión con la figura elegida"));
        tim = knob (ids::timeMs, T ("TIEMPO"), kAccent, T ("Tiempo entre la fuente y el primer eco, en milisegundos"));
        not_ = combo (ids::note, T ("FIGURA"), T ("Figura musical del eco: tresillo y con puntillo dan los ecos más rítmicos"));
        juce::StringArray notes; for (auto* n : kNoteNames) notes.add (n);
        not_->box->setItems (notes);
        fbk = knob (ids::feedback, T ("REPETICIONES"), kAccent, T ("Cuántas veces se repite. Por encima del 80 % casi no se apaga (dub)"));
        rte = combo (ids::routing, T ("ESTÉREO"), T ("Estéreo: cada lado su eco. Ping-pong: rebota de un lado a otro. Mono: un solo eco centrado"));
        rte->box->setItems ({ T ("Estéreo"), "Ping-pong", "Mono" });
        ofs = knob (ids::offset, T ("DESFASE L/R"), theme::bandColour (5), T ("El eco de la derecha llega antes o después: abre la imagen"));
        lcu = knob (ids::lowcut, T ("CORTE GRAVES"), theme::bandColour (0), T ("Los ecos pierden graves en cada vuelta: no embarran"));
        hcu = knob (ids::highcut, T ("CORTE AGUDOS"), theme::bandColour (0), T ("Los ecos se oscurecen en cada vuelta y se separan de la voz"));
        drv = knob (ids::drive, T ("SATURACIÓN"), theme::bandColour (0), T ("Solo en Cinta y Analógico: los ecos se ensucian un poco en cada vuelta"));
        wow = knob (ids::wow, T ("WOW Y FLUTTER"), theme::bandColour (0), T ("Solo en Cinta y Analógico: vaivén de la velocidad, el tono se mueve un poco"));
        age = knob (ids::age, T ("EDAD CINTA"), theme::bandColour (0), T ("Cinta nueva (0) o muy gastada (100): cada repetición se oscurece más, el vaivén crece y el nivel baila un poco. Sin soplido. Solo en Cinta y Analógico"));
        dck = knob (ids::duck, T ("DUCKING"), theme::bandColour (5), T ("Los ecos bajan mientras canta y salen en los huecos"));
        mix = knob (ids::mix, T ("MEZCLA"), theme::bandColour (5), T ("Cantidad de eco. A 0 no cambia nada"));
        wet = toggle (ids::wetOnly, T ("SOLO EFECTO"), theme::bandColour (5), T ("Para usarlo en un envío (aux): sale solo el eco"));
        startTimerHz (8);
    }
    ~EcoPanel() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("TIEMPO"), kAccent);
        ui::paintGroup (g, g2, T ("COLOR DE LOS ECOS"), theme::bandColour (0));
        ui::paintGroup (g, g3, T ("ESTÉREO Y SALIDA"), theme::bandColour (5));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.36f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.30f)); p.removeFromLeft (12); g3 = p;
        { auto r = g1.reduced (10, 12).withTrimmedTop (4);
          auto top = r.removeFromTop (48); place (top.removeFromLeft (top.getWidth() / 2 - 4), mode); top.removeFromLeft (8);
          syn->button.setBounds (top.removeFromBottom (30));
          r.removeFromTop (6);
          auto rowN = r.removeFromTop (48); place (rowN, not_); r.removeFromTop (4);
          const int w = r.getWidth() / 2; place (r.removeFromLeft (w), tim); place (r, fbk); }
        { auto r = g2.reduced (8, 12).withTrimmedTop (8); auto a = r.removeFromTop (r.getHeight() / 2);
          int w = a.getWidth() / 2; place (a.removeFromLeft (w), lcu); place (a, hcu);
          w = r.getWidth() / 3; place (r.removeFromLeft (w), drv); place (r.removeFromLeft (w), wow); place (r, age); }
        { auto r = g3.reduced (8, 12).withTrimmedTop (4); place (r.removeFromTop (48), rte); r.removeFromTop (4);
          auto bt = r.removeFromBottom (30); wet->button.setBounds (bt.reduced (10, 0)); r.removeFromBottom (6);
          auto a = r.removeFromTop (r.getHeight() / 2);
          int w = a.getWidth() / 2; place (a.removeFromLeft (w), mix); place (a, ofs);
          place (r.withSizeKeepingCentre (r.getWidth() / 2, r.getHeight()), dck); }
    }
private:
    // El tiempo o la figura se atenuan segun este activa la sincronizacion
    void timerCallback() override
    {
        const bool s = state.getRawParameterValue (ids::sync)->load() > 0.5f;
        const bool analogue = state.getRawParameterValue (ids::mode)->load() > 0.5f;
        auto dim = [] (Knob* k, bool on) { k->slider.setAlpha (on ? 1.0f : 0.35f); k->label.setAlpha (on ? 1.0f : 0.35f); };
        dim (tim, ! s); dim (drv, analogue); dim (wow, analogue); dim (age, analogue);
        not_->box->setAlpha (s ? 1.0f : 0.35f); not_->label.setAlpha (s ? 1.0f : 0.35f);
    }
    juce::AudioProcessorValueTreeState& state;
    Combo* mode {}, * not_ {}, * rte {}; Knob* tim {}, * fbk {}, * ofs {}, * lcu {}, * hcu {}, * drv {}, * wow {}, * age {}, * dck {}, * mix {};
    Toggle* syn {}, * wet {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* EcoProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "ECO CHARLIE DL",
        [] { return T ("DELAY · SIN LATENCIA"); },
        std::make_unique<EcoDisplay> (*this), std::make_unique<EcoPanel> (apvts), 1120, 780, 380);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EcoProcessor(); }
#endif
