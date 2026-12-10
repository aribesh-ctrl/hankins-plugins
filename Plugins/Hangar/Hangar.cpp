// ============================================================================
//  Hangar RB, by Hankins Studio
//  Reverb algoritmica (referencias: Lexicon 224/480L, EMT 140, Valhalla
//  VintageVerb y Room):
//   - Red de retardos realimentada de 8 lineas (FDN con matriz de Hadamard)
//     con absorcion por linea: el tiempo de caida (RT60) es exacto.
//   - Cuatro espacios: Sala, Habitacion, Placa y Hangar (enorme y oscuro).
//   - Reflexiones tempranas, difusion de entrada, modulacion lenta (cola sin
//     metalicidad), predelay, ecualizacion de la cola, anchura, congelar y
//     ducking (la cola baja mientras suena la fuente).
//   - Mezcla a 0 al abrir: no cambia el sonido hasta que se sube.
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
    static const juce::String mode { "rb_mode" }, decay { "rb_decay" }, predelay { "rb_predelay" }, size { "rb_size" }, damp { "rb_damp" },
        diff { "rb_diff" }, er { "rb_er" }, mod { "rb_mod" }, lowcut { "rb_lowcut" }, highcut { "rb_highcut" }, width { "rb_width" },
        mix { "rb_mix" }, wetOnly { "rb_wetonly" }, freeze { "rb_freeze" }, duck { "rb_duck" };
}
static const juce::Colour kAccent = theme::bandColour (4);

static juce::String fmtHz (float v) { return v >= 1000.0f ? heq::theme::num (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }

static juce::AudioProcessorValueTreeState::ParameterLayout hangarLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto hz = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return fmtHz (v); });
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, T ("Espacio"), StringArray { "Sala", T ("Habitación"), "Placa", "Hangar" }, 0));
    NormalisableRange<float> dr (0.2f, 20.0f, 0.01f); dr.setSkewForCentre (2.5f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::decay, 1 }, T ("Caída"), dr, 2.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, v < 10 ? 2 : 1).replaceCharacter ('.', ',') + " s"; })));
    NormalisableRange<float> pr (0.0f, 250.0f, 0.1f); pr.setSkewForCentre (40.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::predelay, 1 }, T ("Predelay"), pr, 20.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " ms"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::size, 1 }, T ("Tamaño"), NormalisableRange<float> (50, 150, 0.1f), 100.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::damp, 1 }, T ("Brillo de la cola"), NormalisableRange<float> (10, 100, 0.1f), 50.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::diff, 1 }, T ("Difusión"), NormalisableRange<float> (0, 100, 0.1f), 75.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::er, 1 }, T ("Reflexiones tempranas"), NormalisableRange<float> (0, 100, 0.1f), 50.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::mod, 1 }, T ("Modulación"), NormalisableRange<float> (0, 100, 0.1f), 30.0f, pct));
    NormalisableRange<float> lc (20.0f, 600.0f, 1.0f); lc.setSkewForCentre (120.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::lowcut, 1 }, T ("Corte de graves"), lc, 100.0f, hz));
    NormalisableRange<float> hc (1000.0f, 20000.0f, 1.0f); hc.setSkewForCentre (6000.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::highcut, 1 }, T ("Corte de agudos"), hc, 9000.0f, hz));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::width, 1 }, T ("Anchura"), NormalisableRange<float> (0, 150, 0.1f), 100.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::mix, 1 }, T ("Mezcla"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::wetOnly, 1 }, T ("Solo efecto (envío)"), false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::freeze, 1 }, T ("Congelar"), false));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::duck, 1 }, T ("Ducking"), NormalisableRange<float> (0, 24, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> hangarPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Puntos de partida de Sound On Sound, iZotope y Music Guy Mixing: caidas de 0,5-2 s para la
    // mayoria de pistas (mas cortas cuanto mas rapido y denso el tema); predelay de 20-40 ms en voz
    // para que la palabra quede delante; 40-100 ms en guitarra; poco o ningun predelay en bateria rock;
    // placa para voz y caja; cortes de graves en la cola para que no embarre.
    // Espacios: 0 Sala, 1 Habitacion, 2 Placa, 3 Hangar.
    return {
        P ("Instrumento/Voz", "Placa vocal clásica",        { { mode, 2 }, { decay, 1.8f }, { predelay, 25 }, { damp, 60 }, { lowcut, 180 }, { highcut, 8000 }, { mix, 22 }, { er, 0 } }),
        P ("Instrumento/Voz", "Balada: sala larga",         { { mode, 0 }, { decay, 3.2f }, { predelay, 45 }, { damp, 45 }, { lowcut, 200 }, { highcut, 7000 }, { mix, 20 }, { duck, 6 } }),
        P ("Instrumento/Voz", "Rap: habitación corta",      { { mode, 1 }, { decay, 0.6f }, { predelay, 8 }, { size, 70 }, { damp, 55 }, { lowcut, 250 }, { highcut, 9000 }, { mix, 14 } }),
        P ("Instrumento/Voz", "Pop: placa brillante con ducking", { { mode, 2 }, { decay, 1.5f }, { predelay, 35 }, { damp, 80 }, { lowcut, 250 }, { highcut, 12000 }, { mix, 20 }, { duck, 8 } }),
        P ("Instrumento/Coros", "Detrás de la voz",         { { mode, 0 }, { decay, 2.4f }, { predelay, 15 }, { damp, 40 }, { lowcut, 250 }, { highcut, 6000 }, { mix, 30 } }),
        P ("Instrumento/Coros", "Placa ancha",              { { mode, 2 }, { decay, 2.0f }, { predelay, 20 }, { damp, 60 }, { width, 140 }, { lowcut, 300 }, { highcut, 9000 }, { mix, 28 } }),
        P ("Instrumento/Coros", "Iglesia (gospel)",         { { mode, 0 }, { decay, 3.5f }, { predelay, 30 }, { size, 130 }, { damp, 40 }, { lowcut, 200 }, { highcut, 7000 }, { mix, 30 } }),
        P ("Instrumento/Caja", "Placa brillante",           { { mode, 2 }, { decay, 1.4f }, { predelay, 10 }, { damp, 75 }, { lowcut, 250 }, { highcut, 12000 }, { mix, 25 } }),
        P ("Instrumento/Caja", "Ochentera (gigante)",       { { mode, 3 }, { decay, 2.4f }, { predelay, 5 }, { damp, 70 }, { lowcut, 300 }, { highcut, 9000 }, { mix, 35 }, { diff, 90 } }),
        P ("Instrumento/Caja", "Sala corta",                { { mode, 1 }, { decay, 0.8f }, { predelay, 0 }, { size, 80 }, { er, 70 }, { damp, 55 }, { lowcut, 200 }, { highcut, 10000 }, { mix, 22 } }),
        P ("Instrumento/Caja", "Balada (cola larga)",       { { mode, 2 }, { decay, 3.0f }, { predelay, 20 }, { damp, 55 }, { lowcut, 250 }, { highcut, 8000 }, { mix, 25 } }),
        P ("Instrumento/Bombo", "Un poco de aire",          { { mode, 1 }, { decay, 0.5f }, { predelay, 0 }, { size, 70 }, { er, 60 }, { damp, 40 }, { lowcut, 120 }, { highcut, 5000 }, { mix, 10 } }),
        P ("Instrumento/Bombo", "Sala de bombo",            { { mode, 0 }, { decay, 0.9f }, { predelay, 0 }, { size, 90 }, { damp, 35 }, { lowcut, 80 }, { highcut, 4000 }, { mix, 15 } }),
        P ("Instrumento/Bombo", "Hangar (cine)",            { { mode, 3 }, { decay, 2.5f }, { predelay, 0 }, { damp, 30 }, { lowcut, 60 }, { highcut, 3500 }, { mix, 20 } }),
        P ("Instrumento/Toms", "Sala grande",                { { mode, 0 }, { decay, 1.6f }, { predelay, 5 }, { size, 110 }, { damp, 45 }, { lowcut, 120 }, { highcut, 7000 }, { mix, 22 } }),
        P ("Instrumento/Toms", "Placa",                     { { mode, 2 }, { decay, 1.4f }, { predelay, 5 }, { damp, 60 }, { lowcut, 150 }, { highcut, 9000 }, { mix, 18 } }),
        P ("Instrumento/Toms", "Habitación",                { { mode, 1 }, { decay, 0.7f }, { predelay, 0 }, { er, 70 }, { damp, 50 }, { lowcut, 100 }, { highcut, 8000 }, { mix, 16 } }),
        P ("Instrumento/Bus de batería", "Sala de batería", { { mode, 1 }, { decay, 0.9f }, { predelay, 2 }, { size, 85 }, { er, 80 }, { damp, 50 }, { lowcut, 80 }, { highcut, 10000 }, { mix, 30 } }),
        P ("Instrumento/Bus de batería", "Ambiente sutil",  { { mode, 0 }, { decay, 1.2f }, { predelay, 0 }, { er, 60 }, { damp, 50 }, { lowcut, 150 }, { highcut, 8000 }, { mix, 12 } }),
        P ("Instrumento/Bus de batería", "Nave industrial", { { mode, 3 }, { decay, 2.0f }, { predelay, 10 }, { er, 60 }, { damp, 35 }, { lowcut, 100 }, { highcut, 6000 }, { mix, 20 } }),
        P ("Instrumento/Bajo", "Solo un poco de sala",      { { mode, 1 }, { decay, 0.4f }, { predelay, 0 }, { size, 60 }, { er, 60 }, { damp, 40 }, { lowcut, 300 }, { highcut, 4000 }, { mix, 8 } }),
        P ("Instrumento/Bajo", "Contrabajo en club",        { { mode, 1 }, { decay, 0.9f }, { predelay, 8 }, { size, 80 }, { damp, 40 }, { lowcut, 200 }, { highcut, 5000 }, { mix, 14 } }),
        P ("Instrumento/Bajo", "Ambient (sin graves)",      { { mode, 0 }, { decay, 2.5f }, { predelay, 30 }, { damp, 45 }, { lowcut, 500 }, { highcut, 6000 }, { mix, 15 } }),
        P ("Instrumento/Guitarra eléctrica", "Sala de rock", { { mode, 0 }, { decay, 1.8f }, { predelay, 40 }, { damp, 40 }, { lowcut, 200 }, { highcut, 6000 }, { mix, 18 } }),
        P ("Instrumento/Guitarra eléctrica", "Solo en directo", { { mode, 0 }, { decay, 2.2f }, { predelay, 80 }, { size, 120 }, { damp, 45 }, { lowcut, 250 }, { highcut, 6500 }, { mix, 22 } }),
        P ("Instrumento/Guitarra eléctrica", "Placa limpia", { { mode, 2 }, { decay, 1.6f }, { predelay, 40 }, { damp, 65 }, { lowcut, 200 }, { highcut, 9000 }, { mix, 20 } }),
        P ("Instrumento/Guitarra eléctrica", "Ambiente infinito", { { mode, 3 }, { decay, 8.0f }, { predelay, 60 }, { mod, 60 }, { damp, 40 }, { lowcut, 200 }, { highcut, 6000 }, { mix, 35 } }),
        P ("Instrumento/Guitarra acústica", "Habitación de madera", { { mode, 1 }, { decay, 1.0f }, { predelay, 12 }, { er, 65 }, { damp, 45 }, { lowcut, 150 }, { highcut, 8000 }, { mix, 20 } }),
        P ("Instrumento/Guitarra acústica", "Sala",         { { mode, 0 }, { decay, 1.8f }, { predelay, 40 }, { damp, 50 }, { lowcut, 180 }, { highcut, 8000 }, { mix, 18 } }),
        P ("Instrumento/Guitarra acústica", "Placa abierta", { { mode, 2 }, { decay, 1.5f }, { predelay, 50 }, { damp, 70 }, { lowcut, 200 }, { highcut, 10000 }, { mix, 16 } }),
        P ("Instrumento/Piano", "Sala de conciertos",       { { mode, 0 }, { decay, 2.6f }, { predelay, 30 }, { size, 115 }, { damp, 50 }, { lowcut, 60 }, { highcut, 9000 }, { mix, 22 } }),
        P ("Instrumento/Piano", "Club pequeño",             { { mode, 1 }, { decay, 0.8f }, { predelay, 6 }, { size, 80 }, { er, 70 }, { damp, 40 }, { lowcut, 90 }, { highcut, 7000 }, { mix, 16 } }),
        P ("Instrumento/Piano", "Placa pop",                { { mode, 2 }, { decay, 1.6f }, { predelay, 25 }, { damp, 65 }, { lowcut, 200 }, { highcut, 10000 }, { mix, 18 } }),
        P ("Instrumento/Teclados y sintes", "Pad enorme",   { { mode, 3 }, { decay, 6.0f }, { predelay, 40 }, { mod, 60 }, { damp, 40 }, { lowcut, 200 }, { highcut, 7000 }, { mix, 35 } }),
        P ("Instrumento/Teclados y sintes", "Lead con espacio", { { mode, 2 }, { decay, 1.8f }, { predelay, 60 }, { damp, 60 }, { lowcut, 250 }, { highcut, 9000 }, { mix, 20 }, { duck, 6 } }),
        P ("Instrumento/Teclados y sintes", "Órgano en sala", { { mode, 0 }, { decay, 2.4f }, { predelay, 20 }, { damp, 45 }, { lowcut, 150 }, { highcut, 7000 }, { mix, 22 } }),
        P ("Instrumento/Cuerdas", "Iglesia",                { { mode, 0 }, { decay, 5.5f }, { predelay, 55 }, { size, 140 }, { damp, 35 }, { lowcut, 80 }, { highcut, 7000 }, { mix, 30 } }),
        P ("Instrumento/Cuerdas", "Sala de cámara",         { { mode, 0 }, { decay, 2.2f }, { predelay, 25 }, { size, 100 }, { damp, 45 }, { lowcut, 80 }, { highcut, 8000 }, { mix, 24 } }),
        P ("Instrumento/Cuerdas", "Escenario de cine",      { { mode, 3 }, { decay, 3.5f }, { predelay, 30 }, { size, 130 }, { damp, 40 }, { lowcut, 100 }, { highcut, 7500 }, { mix, 28 } }),
        P ("Instrumento/Metales", "Sala de big band",       { { mode, 0 }, { decay, 1.8f }, { predelay, 20 }, { damp, 45 }, { lowcut, 150 }, { highcut, 7000 }, { mix, 18 } }),
        P ("Instrumento/Metales", "Placa de estudio",       { { mode, 2 }, { decay, 1.4f }, { predelay, 15 }, { damp, 55 }, { lowcut, 200 }, { highcut, 8000 }, { mix, 16 } }),
        P ("Instrumento/Metales", "Saxo de club",           { { mode, 1 }, { decay, 0.9f }, { predelay, 10 }, { er, 65 }, { damp, 40 }, { lowcut, 150 }, { highcut, 7000 }, { mix, 18 } }),
        P ("Tarea/Envío de mezcla", "Sala general",         { { mode, 0 }, { decay, 2.0f }, { predelay, 20 }, { damp, 50 }, { lowcut, 150 }, { highcut, 8000 }, { mix, 100 }, { wetOnly, 1 } }),
        P ("Tarea/Envío de mezcla", "Placa general",        { { mode, 2 }, { decay, 1.6f }, { predelay, 15 }, { damp, 60 }, { lowcut, 200 }, { highcut, 10000 }, { mix, 100 }, { wetOnly, 1 } }),
        P ("Tarea/Envío de mezcla", "Habitación general",   { { mode, 1 }, { decay, 0.7f }, { predelay, 5 }, { er, 70 }, { damp, 50 }, { lowcut, 150 }, { highcut, 9000 }, { mix, 100 }, { wetOnly, 1 } }),
        P ("Tarea/Envío de mezcla", "Hangar largo",         { { mode, 3 }, { decay, 4.0f }, { predelay, 40 }, { mod, 50 }, { damp, 40 }, { lowcut, 200 }, { highcut, 6000 }, { mix, 100 }, { wetOnly, 1 } }),
        P ("Tarea/Postproducción", "Pasillo",               { { mode, 1 }, { decay, 1.1f }, { predelay, 4 }, { size, 60 }, { er, 85 }, { damp, 45 }, { lowcut, 120 }, { highcut, 7000 }, { mix, 25 } }),
        P ("Tarea/Postproducción", "Nave industrial",       { { mode, 3 }, { decay, 4.5f }, { predelay, 40 }, { er, 60 }, { damp, 30 }, { lowcut, 60 }, { highcut, 5000 }, { mix, 30 } }),
        P ("Tarea/Postproducción", "Baño",                  { { mode, 1 }, { decay, 0.6f }, { predelay, 0 }, { size, 50 }, { er, 90 }, { damp, 85 }, { lowcut, 200 }, { highcut, 11000 }, { mix, 30 } }),
        P ("Tarea/Postproducción", "Catedral",              { { mode, 0 }, { decay, 7.0f }, { predelay, 70 }, { size, 150 }, { damp, 35 }, { lowcut, 100 }, { highcut, 6000 }, { mix, 35 } }),
        P ("Tarea/Efecto", "Infinito (congelar)",           { { mode, 3 }, { decay, 14.0f }, { predelay, 80 }, { mod, 70 }, { damp, 40 }, { lowcut, 120 }, { highcut, 6000 }, { mix, 45 } }),
        P ("Tarea/Efecto", "Cola muy oscura",               { { mode, 0 }, { decay, 4.0f }, { predelay, 30 }, { damp, 15 }, { lowcut, 150 }, { highcut, 2500 }, { mix, 30 } }),
    };
}

// ============================================================================
//  Motor
// ============================================================================
namespace verb
{
struct Line
{
    std::vector<float> buf; int w = 0, mask = 0;
    void init (int maxLen) { int n = 1; while (n < maxLen + 4) n <<= 1; buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline float tap (int d) const { return buf[(size_t) ((w - d) & mask)]; }
    inline float tapFrac (double d) const
    {
        const int i = (int) d; const float f = (float) (d - i);
        const float a = tap (i), b = tap (i + 1);
        return a + f * (b - a);
    }
};

struct Allpass
{
    Line l; int len = 1; float g = 0.6f;
    float process (float x) { const float d = l.tap (len); const float v = x + g * d; l.push (v); return d - g * v; }
};

// Datos de cada espacio
struct Space { double lens[8]; double erTimes[12]; double erGain[12]; double scale, diffMax, modDepthMs, bright; };
static const Space spaces[4] = {
    // Sala
    { { 29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.3, 73.1 }, { 7, 11, 17, 19, 23, 29, 31, 37, 41, 47, 53, 61 }, { .8, .7, .65, .6, .55, .5, .45, .4, .35, .3, .26, .22 }, 1.0, 0.72, 0.35, 1.0 },
    // Habitacion
    { { 11.3, 13.7, 16.1, 17.9, 19.3, 23.1, 25.9, 28.7 }, { 2.1, 3.7, 5.3, 6.1, 7.9, 9.7, 11.3, 13.1, 14.9, 17.3, 19.1, 21.7 }, { .9, .85, .8, .7, .65, .6, .55, .5, .45, .4, .35, .3 }, 1.0, 0.65, 0.2, 1.0 },
    // Placa: sin reflexiones tempranas, densa y brillante
    { { 17.3, 19.7, 23.3, 26.1, 29.9, 31.7, 35.3, 38.9 }, { 0 }, { 0 }, 1.0, 0.8, 0.25, 1.25 },
    // Hangar
    { { 61.3, 73.7, 83.9, 97.1, 107.3, 121.9, 131.3, 149.7 }, { 19, 31, 43, 59, 71, 89, 103, 127, 149, 167, 191, 211 }, { .7, .65, .6, .55, .5, .45, .42, .38, .34, .3, .27, .24 }, 1.0, 0.75, 0.6, 0.8 },
};
} // namespace verb

class HangarProcessor : public hs::PluginBase
{
public:
    HangarProcessor() : PluginBase (hangarLayout(), "Hangar", hangarPresets(), "Hangar RB") {}

    double getTailLengthSeconds() const override { return juce::jmin (30.0, (double) v (ids::decay) * 1.2 + 0.3); }

    void prepare (double sr, int, int) override
    {
        const double k = sr / 1000.0;
        for (auto& l : lines) l.init ((int) (160.0 * 1.5 * k) + 64);
        for (auto& l : erLine) l.init ((int) (400.0 * k));
        for (auto& l : preLine) l.init ((int) (260.0 * k));
        const double apMs[4] = { 4.77, 3.59, 12.73, 9.31 };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4; ++i)
            {
                auto& a = diffusers[(size_t) c][(size_t) i];
                a.len = juce::jmax (1, (int) (apMs[i] * (c == 0 ? 1.0 : 1.07) * k));
                a.l.init (a.len + 2);
            }
        resetState();
    }

    void resetState() override
    {
        dryS = wetS = -1.0f;
        for (auto& l : lines) l.clear();
        for (auto& l : erLine) l.clear();
        for (auto& l : preLine) l.clear();
        for (auto& c : diffusers) for (auto& a : c) a.l.clear();
        for (auto& s : lpState) s = 0; apX.fill (0); apY.fill (0);
        for (auto& c : eq) for (auto& f : c) f.reset();
        lastLow = lastHigh = -1; duckEnv = 0;
        for (int i = 0; i < 8; ++i) lfoPhase[(size_t) i] = i * 0.785;
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        const float inPk = buffer.getMagnitude (0, n);
        const int m = juce::jlimit (0, 3, iv (ids::mode));
        const auto& sp = verb::spaces[m];
        const double k = fs / 1000.0;
        const double sizeK = v (ids::size) / 100.0;
        const bool freeze = bv (ids::freeze);
        const double rt = v (ids::decay);
        const double hfRatio = juce::jlimit (0.05, 1.0, (double) v (ids::damp) / 100.0 * sp.bright);
        const float mixP = bv (ids::wetOnly) ? 1.0f : v (ids::mix) / 100.0f;
        const float dryG = bv (ids::wetOnly) ? 0.0f : juce::jmin (1.0f, 2.0f * (1.0f - mixP));
        const float wetG = juce::jmin (1.0f, 2.0f * mixP);
        // mezcla en rampa dentro del bloque (sin clics al moverla). A 0 % la senal queda intacta,
        // pero solo cuando la rampa ya ha llegado a 0 y la cola se ha apagado
        if (dryS < 0.0f) { dryS = dryG; wetS = wetG; }
        if (wetG <= 0.0f && wetS <= 0.0f) { dryS = dryG; meter (0.0f, inPk, n); return; }
        const float dStep = (dryG - dryS) / (float) n, wStep = (wetG - wetS) / (float) n;

        // Lineas: longitud, ganancia (RT60 exacto) y absorcion de agudos (Jot)
        double len[8]; float g[8], p[8];
        for (int i = 0; i < 8; ++i)
        {
            len[i] = sp.lens[i] * sizeK * k;
            const double gLo = std::pow (10.0, -3.0 * len[i] / (rt * fs));
            const double gHi = std::pow (10.0, -3.0 * len[i] / (rt * hfRatio * fs));
            g[i] = freeze ? 1.0f : (float) gLo;
            p[i] = freeze ? 0.0f : (float) ((gLo - gHi) / (gLo + gHi));
        }
        const float diffG = (float) (sp.diffMax * v (ids::diff) / 100.0);
        for (auto& c : diffusers) for (auto& a : c) a.g = diffG;
        const double modMs = sp.modDepthMs * v (ids::mod) / 100.0 * sizeK;
        const double modAmp = modMs * k;
        const int pre = juce::jlimit (0, (int) (255 * k), (int) (v (ids::predelay) * k));
        const float erLevel = m == 2 ? 0.0f : v (ids::er) / 100.0f;
        const float width = v (ids::width) / 100.0f;
        const double lc = v (ids::lowcut), hc = std::min ((double) v (ids::highcut), 0.45 * fs);
        if (std::abs (lc - lastLow) > 0.5 || std::abs (hc - lastHigh) > 0.5)
        {
            for (auto& c : eq) { c[0].highPass (lc, fs); c[1].highPass (lc, fs); c[2].lowPass (hc, fs); c[3].lowPass (hc, fs); }
            lastLow = lc; lastHigh = hc;
        }
        const double duckDb = v (ids::duck);
        const double dA = 1.0 - std::exp (-1.0 / (0.01 * fs)), dR = 1.0 - std::exp (-1.0 / (0.25 * fs));
        const float inGain = freeze ? 0.0f : 1.0f;
        static constexpr float h = 0.35355339f;   // 1/sqrt(8)

        float peakWet = 0;
        for (int i = 0; i < n; ++i)
        {
            const float inL = buffer.getSample (0, i), inR = buffer.getSample (nCh > 1 ? 1 : 0, i);

            // Predelay
            preLine[0].push (inL * inGain); preLine[1].push (inR * inGain);
            float xl = preLine[0].tap (pre + 1), xr = preLine[1].tap (pre + 1);   // tap(1) = muestra recien escrita

            // Reflexiones tempranas (mono por lado, patrones distintos en L y R)
            erLine[0].push (xl); erLine[1].push (xr);
            float erL = 0, erR = 0;
            if (erLevel > 0.0f)
                for (int t = 0; t < 12; ++t)
                {
                    const int dl = (int) (sp.erTimes[t] * sizeK * k), dr = (int) (sp.erTimes[t] * sizeK * 1.13 * k);
                    const float gg = (float) sp.erGain[t] * ((t & 1) ? -1.0f : 1.0f);
                    erL += gg * (0.7f * erLine[0].tap (dl) + 0.3f * erLine[1].tap (dr));
                    erR += gg * (0.7f * erLine[1].tap (dr) + 0.3f * erLine[0].tap (dl));
                }
            erL *= 0.35f * erLevel; erR *= 0.35f * erLevel;

            // Difusion de entrada
            for (auto& a : diffusers[0]) xl = a.process (xl);
            for (auto& a : diffusers[1]) xr = a.process (xr);

            // FDN: leer, absorber, mezclar (Hadamard), escribir
            float o[8];
            for (int j = 0; j < 8; ++j)
            {
                lfoPhase[(size_t) j] += juce::MathConstants<double>::twoPi * (0.31 + 0.13 * j) / fs;
                if (lfoPhase[(size_t) j] > juce::MathConstants<double>::twoPi) lfoPhase[(size_t) j] -= juce::MathConstants<double>::twoPi;
                const double d = len[j] - 1.0 + (modAmp > 0 ? modAmp * (1.0 + std::sin (lfoPhase[(size_t) j])) : 0.0);
                // Retardo fraccionario con paso todo (Thiran de 1.er orden): no
                // pierde agudos en cada vuelta, asi el RT60 es exacto
                const double dd = std::max (2.0, d);
                const int D = (int) std::floor (dd - 0.5);
                const float fr = (float) (dd - D), ca = (1.0f - fr) / (1.0f + fr);
                const float xin = lines[(size_t) j].tap (D);
                const float raw = ca * xin + apX[(size_t) j] - ca * apY[(size_t) j];
                apX[(size_t) j] = xin; apY[(size_t) j] = raw;
                lpState[(size_t) j] = g[j] * (1.0f - p[j]) * raw + p[j] * lpState[(size_t) j];
                o[j] = lpState[(size_t) j];
            }
            // Hadamard 8x8 rapido (ortogonal con el factor 1/sqrt(8))
            float a8[8]; for (int j = 0; j < 8; ++j) a8[j] = o[j];
            for (int len2 = 1; len2 < 8; len2 <<= 1)
                for (int i0 = 0; i0 < 8; i0 += len2 << 1)
                    for (int j = i0; j < i0 + len2; ++j) { const float u = a8[j], w2 = a8[j + len2]; a8[j] = u + w2; a8[j + len2] = u - w2; }
            for (int j = 0; j < 8; ++j)
            {
                const float inj = (j & 1) ? xr : xl;
                lines[(size_t) j].push (a8[j] * h + inj * 0.5f);
            }
            float wl = (o[0] - o[2] + o[4] - o[6] + 0.5f * (o[1] - o[5])) * 0.5f + erL;
            float wr = (o[1] - o[3] + o[5] - o[7] + 0.5f * (o[2] - o[6])) * 0.5f + erR;

            // Ecualizacion de la cola
            wl = (float) eq[0][2].process (eq[0][0].process (wl)); wl = (float) eq[0][3].process (eq[0][1].process (wl));
            wr = (float) eq[1][2].process (eq[1][0].process (wr)); wr = (float) eq[1][3].process (eq[1][1].process (wr));

            // Anchura
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * width;
            wl = mid + side; wr = mid - side;

            // Ducking: la cola se aparta mientras suena la fuente
            float dg = 1.0f;
            if (duckDb > 0.01)
            {
                const double lv = std::max (std::abs (inL), std::abs (inR));
                duckEnv += (lv > duckEnv ? dA : dR) * (lv - duckEnv);
                const double over = dyn::gainToDb (duckEnv) + 30.0;   // empieza a apartarse por encima de -30 dBFS
                dg = (float) dyn::dbToGain (-juce::jlimit (0.0, duckDb, over * 0.5));
            }
            dryS += dStep; wetS += wStep;
            wl *= dg * wetS; wr *= dg * wetS;
            peakWet = std::max (peakWet, std::max (std::abs (wl), std::abs (wr)));

            buffer.setSample (0, i, inL * dryS + wl);
            if (nCh > 1) buffer.setSample (1, i, inR * dryS + wr);
        }
        dryS = dryG; wetS = wetG;
        meter (peakWet, inPk, n);
    }

    hs::ScopeRing<float, 300> tail;   // nivel de la cola (dB) cada ~10 ms
    hs::ScopeRing<float, 300> src;    // nivel de lo que entra (dB) cada ~10 ms: dispara las ondas
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Hangar RB"; }

private:
    void meter (float pk, float inPk, int n)
    {
        accPk = std::max (accPk, pk); accIn = std::max (accIn, inPk); accN += n;
        const int hop = (int) (fs * 0.01);
        while (accN >= hop) { tail.push ((float) dyn::gainToDb (accPk)); src.push ((float) dyn::gainToDb (accIn)); accN -= hop; accPk = 0; accIn = 0; }
    }

    std::array<verb::Line, 8> lines;
    std::array<verb::Line, 2> erLine, preLine;
    std::array<std::array<verb::Allpass, 4>, 2> diffusers;
    std::array<float, 8> lpState {}, apX {}, apY {};
    std::array<double, 8> lfoPhase {};
    std::array<std::array<dyn::Biquad, 4>, 2> eq;
    double lastLow = -1, lastHigh = -1, duckEnv = 0;
    float dryS = -1.0f, wetS = -1.0f;
    float accPk = 0, accIn = 0; int accN = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HangarProcessor)
};

// ============================================================================
class HangarDisplay : public juce::Component, private juce::Timer
{
public:
    explicit HangarDisplay (HangarProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (60); lastMs = juce::Time::getMillisecondCounterHiRes(); }
    ~HangarDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("EL ESPACIO · LAS ONDAS SALEN CON CADA GOLPE"), title, juce::Justification::centredLeft);
        a.removeFromTop (6);
        auto side = a.removeFromRight (juce::jmin (330.0f, a.getWidth() * 0.3f));
        a.removeFromRight (16);
        paintScene (g, a);
        auto top = side.removeFromTop (side.getHeight() * 0.5f - 6); side.removeFromTop (12);
        paintRt (g, top);
        paintTail (g, side);
    }

private:
    // ------------------------------------------------------------------
    //  Ondas: nacen con cada golpe de la fuente (tras el predelay), viajan
    //  por la nave, rebotan en la boveda y se apagan al ritmo del RT60.
    // ------------------------------------------------------------------
    struct Wave { double born = -1; float strength = 0; };
    static constexpr int kWaves = 12;
    std::array<Wave, kWaves> waves {};
    double now = 0, lastSpawn = -10, lastMs = 0;
    float envDb = -100, hazeLevel = 0;

    void timerCallback() override
    {
        const bool frozen = proc.bv (ids::freeze);
        // tiempo real transcurrido (no "un fotograma"): el movimiento es suave aunque el temporizador se retrase
        const double ms = juce::Time::getMillisecondCounterHiRes();
        const double dt = juce::jlimit (0.0, 0.1, (ms - lastMs) / 1000.0);
        lastMs = ms;
        if (! frozen) now += dt;
        float inDb = -100;
        for (int i = 0; i < 4; ++i) inDb = std::max (inDb, proc.src.ago (i));
        const float wet = proc.bv (ids::wetOnly) ? 1.0f : proc.v (ids::mix) / 100.0f;
        // golpe: lo de ahora supera en 5 dB al minimo de los ultimos ~200 ms
        float floorDb = 0;
        for (int i = 4; i < 24; ++i) floorDb = std::min (floorDb, proc.src.ago (i));
        if (! frozen && wet > 0.0f && inDb > -45.0f && (inDb > floorDb + 5.0f || inDb > envDb + 6.0f) && now - lastSpawn > 0.2)
        {
            // hueco libre o, si no lo hay, la onda mas antigua
            auto& w = *std::min_element (waves.begin(), waves.end(), [] (const Wave& x, const Wave& y)
                                         { return (x.strength <= 0) != (y.strength <= 0) ? x.strength <= 0 : x.born < y.born; });
            w.born = now + proc.v (ids::predelay) / 1000.0;
            w.strength = juce::jlimit (0.35f, 1.0f, (inDb + 50.0f) / 35.0f) * juce::jmin (1.0f, 0.65f + wet);
            lastSpawn = now;
        }
        envDb = inDb > envDb ? inDb : envDb - 1.2f;   // ~36 dB/s de caida
        // bruma: la cola que suena ahora mismo
        const float tailDb = proc.tail.ago (0);
        const float hz = juce::jlimit (0.0f, 1.0f, (tailDb + 60.0f) / 54.0f);
        const double rt = juce::jmax (0.1, (double) proc.v (ids::decay));
        // la bruma sube rapido y baja exactamente al ritmo del RT60 (60 dB en RT segundos)
        const float up = 1.0f - (float) std::exp (-dt / 0.05), down = 1.0f - (float) std::exp (-dt * 6.9 / rt);
        hazeLevel += (hz > hazeLevel ? up : down) * (hz - hazeLevel);
        for (auto& w : waves)
            if (w.strength > 0 && ! frozen && now - w.born > rt) w.strength = 0;   // -60 dB: se apaga
        repaint();
    }

    static juce::Colour lightColour (float damp)   // brillo de la cola -> color de la luz
    {
        const float t = juce::jlimit (0.0f, 1.0f, (damp - 10.0f) / 90.0f);
        return juce::Colour (0xffe0913c).interpolatedWith (juce::Colour (0xffd4ecff), t);
    }

    void paintScene (juce::Graphics& g, juce::Rectangle<float> S)
    {
        using juce::Colour;
        const int m = juce::jlimit (0, 3, proc.iv (ids::mode));
        const bool frozen = proc.bv (ids::freeze);
        const float sizeP = proc.v (ids::size), widthP = proc.v (ids::width), damp = proc.v (ids::damp);
        const double rt = proc.v (ids::decay);
        const auto light = frozen ? Colour (0xffbfe6ff) : lightColour (damp);

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (S.toNearestInt());
        // cielo nocturno y pista
        g.setColour (Colour (0x22000000)); g.fillRoundedRectangle (S, 6.0f);
        const float gy = S.getBottom() - S.getHeight() * 0.18f;
        auto apron = S.withTop (gy);
        g.setColour (Colour (0xff10202f).withAlpha (0.85f)); g.fillRect (apron);
        const float cx = S.getCentreX();
        g.setColour (Colour (0x33ffffff));
        for (int k = -6; k <= 6; ++k) g.drawLine (cx + k * S.getWidth() * 0.02f, gy, cx + k * S.getWidth() * 0.16f, S.getBottom(), 1.0f);
        g.setColour (Colour (0xfff2b544).withAlpha (0.55f));   // linea de rodaje
        for (float yy = gy + 6; yy < S.getBottom(); yy += 10) g.fillRect (cx - 1.5f, yy, 3.0f, 5.0f + (yy - gy) * 0.08f);
        g.setColour (theme::paper.withAlpha (0.25f));
        for (int k = 0; k < 18; ++k)   // estrellas fijas
            g.fillEllipse (S.getX() + std::fmod (k * 97.3f, S.getWidth()), S.getY() + std::fmod (k * 41.7f, (gy - S.getY()) * 0.55f), 1.6f, 1.6f);

        // tamano de la nave: tipo de espacio x TAMANO
        static const float modeW[] = { 0.62f, 0.42f, 0.55f, 0.92f };
        const float W = juce::jmin (S.getWidth() * 0.96f, S.getWidth() * modeW[m] * (0.78f + 0.44f * (sizeP - 50.0f) / 100.0f));
        const float wall = W * 0.07f, Ha = juce::jmin (W * 0.40f, gy - S.getY() - wall - 14.0f);
        const float wy = gy - wall;
        auto shell = [&] (float scale) {
            const float w2 = W * 0.5f * scale, h = Ha * scale, wl = wall * scale;
            const float base = gy - (1.0f - scale) * (wall + Ha * 0.25f);   // fondo: sube hacia el punto de fuga
            juce::Path p; p.startNewSubPath (cx - w2, base); p.lineTo (cx - w2, base - wl);
            p.addCentredArc (cx, base - wl, w2, h, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
            p.lineTo (cx + w2, base); p.closeSubPath(); return p;
        };
        const auto facade = shell (1.0f);
        // profundidad: cuanto mas larga la caida, mas costillas hacia el fondo
        const int ribs = juce::jlimit (2, 7, 2 + juce::roundToInt (std::log2 (juce::jmax (0.25, rt) * 4.0)));
        const float depthStep = 0.42f / ribs;

        // sombra en el suelo
        g.setColour (Colour (0x55000000)); g.fillEllipse (cx - W * 0.56f, gy - 6, W * 1.12f, 16);
        // chapa ondulada de la fachada
        {
            juce::ColourGradient cg (Colour (0xff5d6f82), cx, wy - Ha, Colour (0xff2f3e4f), cx, gy, false);
            g.setGradientFill (cg); g.fillPath (facade);
            juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (facade);
            g.setColour (Colour (0x22ffffff));
            for (float xx = cx - W * 0.5f; xx < cx + W * 0.5f; xx += juce::jmax (5.0f, W / 70.0f)) g.drawVerticalLine ((int) xx, wy - Ha, gy);
            if (frozen) { g.setColour (Colour (0x55d9f2ff)); g.fillPath (facade); }
        }
        g.setColour (frozen ? Colour (0xffd9f2ff) : Colour (0xffc9d3dc)); g.strokePath (facade, juce::PathStrokeType (2.0f));

        // puerta: se abre con la ANCHURA (0 %: casi cerrada, 150 %: abierta del todo)
        const float doorFull = W * 0.78f, openW = doorFull * (0.14f + 0.86f * juce::jlimit (0.0f, 1.0f, widthP / 150.0f));
        const float doorH = juce::jmin (wall + Ha * 0.62f, (gy - S.getY()) * 0.8f);
        auto door = juce::Rectangle<float> (cx - openW * 0.5f, gy - doorH, openW, doorH);
        auto doorway = juce::Rectangle<float> (cx - doorFull * 0.5f, gy - doorH, doorFull, doorH);
        {   // interior iluminado + costillas del fondo
            juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (door.toNearestInt());
            juce::ColourGradient ig (light.withAlpha (0.55f), cx, door.getY(), Colour (0xff0b1724), cx, gy, false);
            g.setGradientFill (ig); g.fillRect (door);
            for (int k = 1; k <= ribs; ++k)
            {
                const float sc = 1.0f - k * depthStep;
                g.setColour (light.withAlpha (0.10f + 0.25f * (1.0f - sc))); g.strokePath (shell (sc), juce::PathStrokeType (1.5f));
            }
            // suelo interior y fondo
            g.setColour (Colour (0x55000000)); g.fillRect (door.withTop (gy - doorH * 0.16f));
            // la placa: una chapa colgada dentro
            if (m == 2)
            {
                auto pl = juce::Rectangle<float> (cx - openW * 0.22f, door.getY() + doorH * 0.12f, openW * 0.44f, doorH * 0.34f);
                g.setColour (theme::paper.withAlpha (0.5f)); g.drawLine (pl.getX() + 6, door.getY(), pl.getX() + 6, pl.getY(), 1.0f); g.drawLine (pl.getRight() - 6, door.getY(), pl.getRight() - 6, pl.getY(), 1.0f);
                juce::ColourGradient pg (Colour (0xffb8c2cc), pl.getX(), 0, Colour (0xff7c8792), pl.getRight(), 0, false); pg.addColour (0.45, Colour (0xffe9eef2));
                g.setGradientFill (pg); g.fillRect (pl);
            }
            // lamparas colgadas con su cono de luz
            for (int k = -1; k <= 1; ++k)
            {
                const float lx = cx + k * openW * 0.3f, ly = door.getY() + 8;
                juce::Path cone; cone.addTriangle (lx, ly, lx - openW * 0.14f, gy, lx + openW * 0.14f, gy);
                g.setColour (light.withAlpha (0.10f + 0.12f * hazeLevel)); g.fillPath (cone);
                g.setColour (light); g.fillEllipse (lx - 4, ly - 2, 8, 5);
            }
        }
        // hojas de la puerta corridas a los lados
        for (int sd : { -1, 1 })
        {
            const float x0 = sd < 0 ? doorway.getX() : door.getRight(), x1 = sd < 0 ? door.getX() : doorway.getRight();
            if (x1 - x0 < 1.0f) continue;
            auto leaf = juce::Rectangle<float> (x0, doorway.getY(), x1 - x0, doorH);
            g.setColour (Colour (0xff42546a)); g.fillRect (leaf);
            g.setColour (Colour (0x33000000));
            for (float xx = leaf.getX() + 6; xx < leaf.getRight(); xx += 12) g.drawVerticalLine ((int) xx, leaf.getY(), leaf.getBottom());
            g.setColour (Colour (0xfff2b544).withAlpha (0.8f)); g.fillRect (leaf.withHeight (4.0f).withY (leaf.getBottom() - 10));
        }
        g.setColour (Colour (0xffc9d3dc)); g.drawRect (doorway, 1.5f);

        // rotulo sobre la puerta
        static const char* names[] = { "SALA", "HABITACIÓN", "PLACA", "HANGAR" };
        {
            auto sign = juce::Rectangle<float> (0, 0, juce::jmin (W * 0.5f, 170.0f), 20).withCentre ({ cx, doorway.getY() - 18 });
            if (sign.getY() > wy - Ha + 8)
            {
                g.setColour (Colour (0xff1b2733)); g.fillRoundedRectangle (sign, 3.0f);
                g.setColour (frozen ? Colour (0xffd9f2ff) : Colour (0xfff2b544)); g.setFont (theme::font (10.5f, 800, 0.2f));
                g.drawText (frozen ? T ("CONGELADA") : T (names[m]), sign, juce::Justification::centred);
            }
        }

        // avion de perfil en la puerta
        const float pw = juce::jmin (doorFull * 0.5f, W * 0.34f), ph = pw * 0.32f;
        const juce::Point<float> P (cx, gy - doorH * 0.08f - ph * 0.55f);
        {
            juce::Path fus;
            fus.startNewSubPath (P.x - pw * 0.5f, P.y - ph * 0.05f);
            fus.quadraticTo (P.x - pw * 0.5f, P.y - ph * 0.28f, P.x - pw * 0.3f, P.y - ph * 0.3f);
            fus.lineTo (P.x + pw * 0.22f, P.y - ph * 0.25f);
            fus.lineTo (P.x + pw * 0.44f, P.y - ph * 0.75f);   // deriva
            fus.lineTo (P.x + pw * 0.5f, P.y - ph * 0.75f);
            fus.lineTo (P.x + pw * 0.48f, P.y - ph * 0.05f);
            fus.quadraticTo (P.x, P.y + ph * 0.1f, P.x - pw * 0.5f, P.y - ph * 0.05f);
            fus.closeSubPath();
            g.setColour (theme::paper); g.fillPath (fus);
            g.setColour (Colour (0xff1b2733));
            g.fillRoundedRectangle (P.x - pw * 0.16f, P.y - ph * 0.12f, pw * 0.36f, ph * 0.1f, 2.0f);   // ala
            for (int k = 0; k < 6; ++k) g.fillEllipse (P.x - pw * 0.32f + k * pw * 0.08f, P.y - ph * 0.22f, 3.5f, 3.5f);   // ventanillas
            const float wr = ph * 0.2f, groundY = gy - doorH * 0.08f;
            g.drawLine (P.x - pw * 0.02f, P.y - ph * 0.06f, P.x - pw * 0.02f, groundY - wr, 3.0f);   // tren principal
            g.fillEllipse (P.x - pw * 0.02f - wr * 0.5f, groundY - wr, wr, wr);
            g.drawLine (P.x - pw * 0.4f, P.y - ph * 0.08f, P.x - pw * 0.4f, groundY - wr * 0.7f, 2.0f);  // rueda de morro
            g.fillEllipse (P.x - pw * 0.4f - wr * 0.35f, groundY - wr * 0.7f, wr * 0.7f, wr * 0.7f);
            g.setColour (kAccent); g.fillRect (P.x - pw * 0.48f, P.y - ph * 0.14f, pw * 0.96f, 2.0f);
        }

        // ONDAS: dentro de la nave (recortadas por la boveda), rebotan en las paredes
        {
            juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (facade);
            // bruma de la cola
            if (hazeLevel > 0.01f)
            {
                juce::ColourGradient hg (light.withAlpha (0.28f * hazeLevel), P.x, P.y, light.withAlpha (0.0f), P.x + W * 0.55f, P.y, true);
                g.setGradientFill (hg); g.fillPath (facade);
            }
            const float Rw = juce::jmax (W * 0.5f, Ha + wall);
            // velocidad del sonido a escala: una nave mas grande tarda mas en cruzarse
            const float speed = Rw * 1.6f * (100.0f / juce::jmax (40.0f, sizeP));
            const float diff = proc.v (ids::diff) / 100.0f, modA = proc.v (ids::mod) / 100.0f;
            const float er = m == 2 ? 0.0f : proc.v (ids::er) / 100.0f;
            for (auto& w : waves)
            {
                if (w.strength <= 0) continue;
                const double age = now - w.born;
                if (age < 0) continue;   // aun en el predelay
                // la intensidad baja en dB, en linea recta: llega a -60 dB justo al cumplirse el RT60,
                // asi lo que se ve dura lo mismo que la cola que se oye
                const float levelDb = (float) (-60.0 * age / juce::jmax (0.1, rt));
                const float lin = juce::jlimit (0.0f, 1.0f, 1.0f + levelDb / 60.0f);
                const float amp = w.strength * lin * lin;   // llega a cero al cumplirse el RT60, sin saturar la nave
                const float soften = juce::jlimit (0.0f, 1.0f, (float) (age / juce::jmax (0.1, rt)));   // se ensancha al difundirse
                const float r = (float) age * speed;
                const float rEff = Rw - std::abs (std::fmod (r, 2.0f * Rw) - Rw);   // rebote en la boveda
                const int lines = diff < 0.35f ? 1 : (diff < 0.7f ? 2 : 3);
                for (int l = 0; l < lines; ++l)
                {
                    const float rr = rEff - l * 6.0f * diff;
                    if (rr < 3) continue;
                    juce::Path arc;
                    for (float an = -1.65f; an <= 1.65f; an += 0.05f)
                    {
                        const float wob = 1.0f + modA * 0.045f * std::sin (an * 7.0f + (float) now * 3.0f + l);
                        const juce::Point<float> q (P.x + std::sin (an) * rr * wob, P.y - std::cos (an) * rr * wob * 0.9f);
                        if (an == -1.65f) arc.startNewSubPath (q); else arc.lineTo (q);
                    }
                    const float al = juce::jlimit (0.0f, 1.0f, amp * (l == 0 ? 0.95f : 0.45f));
                    if (diff < 0.35f)
                    {
                        juce::Path dashed; const float dl[] = { 7.0f, 5.0f };
                        juce::PathStrokeType (1.6f).createDashedStroke (dashed, arc, dl, 2);
                        g.setColour (Colour (0xfff2b544).withAlpha (al)); g.fillPath (dashed);
                    }
                    else
                    {
                        g.setColour (Colour (0xfff2b544).withAlpha (al * 0.22f)); g.strokePath (arc, juce::PathStrokeType (7.0f + 6.0f * diff + 10.0f * soften));
                        g.setColour (Colour (0xffffd27a).withAlpha (al)); g.strokePath (arc, juce::PathStrokeType (1.6f + 1.4f * diff));
                    }
                }
                // reflexiones tempranas: rayos a las paredes en el primer cuarto de segundo
                if (er > 0.01f && age < 0.25)
                {
                    const float al = er * w.strength * (1.0f - (float) age / 0.25f);
                    g.setColour (theme::paper.withAlpha (0.8f * al));
                    for (float an : { -1.2f, -0.55f, 0.15f, 0.8f, 1.35f })
                    {
                        const juce::Point<float> e (P.x + std::sin (an) * W * 0.5f, P.y - std::cos (an) * (Ha + wall) * 0.95f);
                        juce::Path ray; ray.startNewSubPath (P); ray.lineTo (e); ray.lineTo (e.x + (P.x - e.x) * 0.4f, P.y - (Ha + wall) * 0.15f);
                        juce::Path d; const float dl[] = { 3.0f, 3.0f }; juce::PathStrokeType (1.0f).createDashedStroke (d, ray, dl, 2); g.fillPath (d);
                    }
                }
            }
        }

        // leyenda
        g.setColour (theme::paper.withAlpha (0.85f)); g.setFont (theme::font (10.0f, 700, 0.12f));
        juce::String st = T ("RT60 ") + heq::theme::num (rt, 1) + " s" + T ("  ·  PREDELAY ") + heq::theme::num (proc.v (ids::predelay), 0) + " ms";
        g.drawText (st, S.reduced (10, 8).removeFromTop (14), juce::Justification::centredLeft);
        // reloj de la caida: de 0 a RT60; el punto marca la ultima onda y cuanto ha bajado ya
        {
            auto row = S.reduced (10, 8).removeFromTop (14);
            auto bar = row.removeFromRight (juce::jmin (220.0f, row.getWidth() * 0.4f)).withSizeKeepingCentre (juce::jmin (220.0f, row.getWidth() * 0.4f), 4.0f);
            const auto end = bar.getRight();
            bar.removeFromRight (62.0f);
            g.setColour (theme::paper.withAlpha (0.15f)); g.fillRoundedRectangle (bar, 2.0f);
            double youngest = -1;
            for (auto& w : waves) if (w.strength > 0 && now >= w.born) youngest = youngest < 0 ? now - w.born : std::min (youngest, now - w.born);
            if (youngest >= 0)
            {
                const float t = juce::jlimit (0.0f, 1.0f, (float) (youngest / juce::jmax (0.1, rt)));
                juce::ColourGradient cg (Colour (0xffffd27a), bar.getX(), 0, Colour (0xffffd27a).withAlpha (0.15f), bar.getRight(), 0, false);
                g.setGradientFill (cg); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * t), 2.0f);
                g.setColour (Colour (0xffffd27a)); g.fillEllipse (bar.getX() + bar.getWidth() * t - 4.0f, bar.getCentreY() - 4.0f, 8.0f, 8.0f);
                g.setFont (theme::font (9.5f, 700, 0.05f));
                g.drawText (heq::theme::num (-60.0 * t, 0) + " dB", juce::Rectangle<float> (bar.getRight() + 6.0f, row.getY(), end - bar.getRight() - 6.0f, row.getHeight()), juce::Justification::centredLeft);
            }
        }
        g.setColour (theme::paper.withAlpha (0.5f)); g.setFont (theme::font (9.0f, 600, 0.1f));
        g.drawText (T ("PUERTA = ANCHURA  ·  LUZ = BRILLO  ·  PROFUNDIDAD = CAÍDA"), S.reduced (10, 6).removeFromBottom (12), juce::Justification::centredLeft);
    }

    void paintRt (juce::Graphics& g, juce::Rectangle<float> box)
    {
        g.setColour (theme::paper.withAlpha (0.7f)); g.setFont (theme::font (9.0f, 700, 0.15f));
        g.drawText (T ("CAÍDA POR FRECUENCIA"), box.removeFromTop (14), juce::Justification::centredLeft);
        box.removeFromTop (10);
        auto plot = box.withTrimmedBottom (14).withTrimmedLeft (34);
        const double rt = proc.v (ids::decay), hfR = proc.v (ids::damp) / 100.0 * verb::spaces[juce::jlimit (0, 3, proc.iv (ids::mode))].bright;
        const double maxRt = std::max (1.0, rt * 1.25);
        auto x = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
        auto y = [&] (double t) { return plot.getBottom() - plot.getHeight() * (float) juce::jlimit (0.0, 1.0, t / maxRt); };
        g.setFont (theme::font (9.0f, 600));
        for (double f : { 100.0, 1000.0, 10000.0 })
        {
            g.setColour (theme::paper.withAlpha (0.08f)); g.drawVerticalLine ((int) x (f), plot.getY(), plot.getBottom());
            g.setColour (theme::paper.withAlpha (0.45f)); g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), juce::Rectangle<float> (x (f) - 20, plot.getBottom() + 2, 40, 12), juce::Justification::centred);
        }
        for (int s = 0; s <= 2; ++s)
        {
            const double t = maxRt * s / 2.0;
            g.setColour (theme::paper.withAlpha (0.08f)); g.drawHorizontalLine ((int) y (t), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.drawText (heq::theme::num (t, 1) + " s", juce::Rectangle<float> (box.getX(), y (t) - 6, 32, 12), juce::Justification::centredLeft);
        }
        const double lc = proc.v (ids::lowcut), hc = proc.v (ids::highcut);
        juce::Path pth;
        for (float px = plot.getX(); px <= plot.getRight(); px += 2)
        {
            const double f = 20.0 * std::pow (1000.0, (px - plot.getX()) / plot.getWidth());
            const double w = f / (proc.fs * 0.5);
            const double t = rt / (1.0 + (1.0 / hfR - 1.0) * std::pow (std::sin (juce::MathConstants<double>::halfPi * w), 2) * 4.0);
            const double cut = 1.0 / std::sqrt (1.0 + std::pow (lc / f, 4)) / std::sqrt (1.0 + std::pow (f / hc, 4));
            if (px == plot.getX()) pth.startNewSubPath (px, y (t * cut)); else pth.lineTo (px, y (t * cut));
        }
        juce::Path fill (pth); fill.lineTo (plot.getRight(), plot.getBottom()); fill.lineTo (plot.getX(), plot.getBottom()); fill.closeSubPath();
        g.setColour (kAccent.withAlpha (0.3f)); g.fillPath (fill);
        g.setColour (kAccent); g.strokePath (pth, juce::PathStrokeType (1.6f));
    }

    void paintTail (juce::Graphics& g, juce::Rectangle<float> box)
    {
        g.setColour (theme::paper.withAlpha (0.7f)); g.setFont (theme::font (9.0f, 700, 0.15f));
        g.drawText (T ("NIVEL DE LA COLA · 3 s"), box.removeFromTop (14), juce::Justification::centredLeft);
        box.removeFromTop (8);
        auto p2 = box.withTrimmedBottom (4).withTrimmedRight (30);
        auto yd = [&] (float db) { return p2.getY() + juce::jlimit (0.0f, 1.0f, -db / 72.0f) * p2.getHeight(); };
        g.setFont (theme::font (9.0f, 600));
        for (int db = 0; db >= -72; db -= 24)
        {
            g.setColour (theme::paper.withAlpha (0.08f)); g.drawHorizontalLine ((int) yd ((float) db), p2.getX(), p2.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.drawText (juce::String (db), juce::Rectangle<float> (p2.getRight() + 4, yd ((float) db) - 6, 28, 12), juce::Justification::centredLeft);
        }
        const int N = 300;
        juce::Path tp; const float dx = p2.getWidth() / (float) (N - 1);
        for (int i = 0; i < N; ++i)
        {
            const float px = p2.getX() + i * dx, py = yd (proc.tail.ago (N - 1 - i));
            if (i == 0) tp.startNewSubPath (px, p2.getBottom());
            tp.lineTo (px, py);
        }
        tp.lineTo (p2.getRight(), p2.getBottom()); tp.closeSubPath();
        g.setColour (theme::bandColour (5).withAlpha (0.45f)); g.fillPath (tp);
        g.setColour (theme::bandColour (5)); g.strokePath (tp, juce::PathStrokeType (1.0f));
    }

    HangarProcessor& proc;
    juce::Image plane;
};

class HangarPanel : public vintage::ModePanel
{
public:
    explicit HangarPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        mode = combo (ids::mode, T ("ESPACIO"), T ("Sala: natural. Habitación: corta y cercana. Placa: densa y brillante, la clásica de voces. Hangar: enorme y oscura"));
        mode->box->setItems ({ "Sala", T ("Habitación"), "Placa", "Hangar" });
        dec = knob (ids::decay, T ("CAÍDA"), kAccent, T ("Tiempo que tarda la cola en bajar 60 dB (RT60)"));
        pre = knob (ids::predelay, T ("PREDELAY"), kAccent, T ("Espera antes de la reverb: separa la fuente de la cola y la deja más clara"));
        siz = knob (ids::size, T ("TAMAÑO"), kAccent, T ("Tamaño del espacio dentro del tipo elegido"));
        dif = knob (ids::diff, T ("DIFUSIÓN"), theme::bandColour (2), T ("Baja: se oyen los primeros ecos. Alta: cola lisa desde el principio"));
        erl = knob (ids::er, T ("TEMPRANAS"), theme::bandColour (2), T ("Nivel de las primeras reflexiones (las paredes cercanas). La placa no tiene"));
        mod = knob (ids::mod, T ("MODULACIÓN"), theme::bandColour (2), T ("Movimiento lento de la cola: quita el sonido metálico. Alto: efecto coro"));
        dmp = knob (ids::damp, T ("BRILLO"), theme::bandColour (0), T ("Cuánto duran los agudos respecto a los graves. Bajo: cola oscura, como una sala con cortinas"));
        lcu = knob (ids::lowcut, T ("CORTE GRAVES"), theme::bandColour (0), T ("Quita graves de la cola para que no embarre la mezcla"));
        hcu = knob (ids::highcut, T ("CORTE AGUDOS"), theme::bandColour (0), T ("Quita agudos de la cola"));
        wid = knob (ids::width, T ("ANCHURA"), theme::bandColour (5), T ("0 %: mono. 100 %: estéreo natural. Más: abre la cola"));
        dck = knob (ids::duck, T ("DUCKING"), theme::bandColour (5), T ("Baja la cola mientras suena la fuente y la deja salir en los huecos"));
        mix = knob (ids::mix, T ("MEZCLA"), theme::bandColour (5), T ("Cantidad de reverb. A 0 no cambia nada"));
        wet = toggle (ids::wetOnly, T ("SOLO EFECTO"), theme::bandColour (5), T ("Para usarla en un envío (aux): sale solo la reverb, sin la señal original"));
        frz = toggle (ids::freeze, T ("CONGELAR"), kAccent, T ("Mantiene la cola sonando para siempre y deja de recibir señal nueva"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("ESPACIO"), kAccent);
        ui::paintGroup (g, g2, T ("CARÁCTER"), theme::bandColour (2));
        ui::paintGroup (g, g3, T ("COLOR DE LA COLA"), theme::bandColour (0));
        ui::paintGroup (g, g4, T ("SALIDA"), theme::bandColour (5));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 36;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.30f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.22f)); p.removeFromLeft (12);
        g3 = p.removeFromLeft (juce::roundToInt (t * 0.22f)); p.removeFromLeft (12); g4 = p;
        auto grid = [this] (juce::Rectangle<int> r, std::initializer_list<Knob*> top, std::initializer_list<Knob*> bottom)
        {
            auto rt = r.removeFromTop (r.getHeight() / 2);
            int w = rt.getWidth() / (int) top.size(); for (auto* k : top) place (rt.removeFromLeft (w), k);
            if (bottom.size() > 0) { w = r.getWidth() / (int) bottom.size(); for (auto* k : bottom) place (r.removeFromLeft (w), k); }
        };
        { auto r = g1.reduced (10, 12).withTrimmedTop (4); place (r.removeFromTop (48), mode); r.removeFromTop (4);
          auto bt = r.removeFromBottom (30); frz->button.setBounds (bt.reduced (20, 0)); r.removeFromBottom (6);
          const int w = r.getWidth() / 3; place (r.removeFromLeft (w), dec); place (r.removeFromLeft (w), pre); place (r, siz); }
        grid (g2.reduced (8, 12).withTrimmedTop (8), { dif, erl }, { mod });
        grid (g3.reduced (8, 12).withTrimmedTop (8), { dmp }, { lcu, hcu });
        { auto r = g4.reduced (8, 12).withTrimmedTop (8);
          auto bt = r.removeFromBottom (30); wet->button.setBounds (bt.reduced (10, 0)); r.removeFromBottom (6);
          grid (r, { mix }, { wid, dck }); }
    }
private:
    Combo* mode {}; Knob* dec {}, * pre {}, * siz {}, * dif {}, * erl {}, * mod {}, * dmp {}, * lcu {}, * hcu {}, * wid {}, * dck {}, * mix {};
    Toggle* wet {}, * frz {};
    juce::Rectangle<int> g1, g2, g3, g4;
};

juce::AudioProcessorEditor* HangarProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "HANGAR RB",
        [] { return T ("REVERB ALGORÍTMICA · SIN LATENCIA"); },
        std::make_unique<HangarDisplay> (*this), std::make_unique<HangarPanel> (apvts), 1180, 760, 360);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HangarProcessor(); }
#endif
