// ============================================================================
//  Axial Compressor, by Hankins Studio
//  Todos los compresores de la coleccion en un plugin, con cinco modos:
//   CABINA            compresor moderno con estilos y forma de onda (Pro-C)
//   NIVELADOR         optico: LA-2, LA-2A Gray y LA-2A Silver
//   SESENTA Y SIETE   FET con revisiones: Rev A, Rev E, Rev F y Rev H (1176)
//   MUSTANG           variable-mu con 6 constantes + Constante 7 Hankins,
//                     control de transitorios y modo M/S (Fairchild 670)
//   FORMACION         compresor de bus VCA con saturacion (SSL G Bus)
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Dynamics.h"
#include "VintageEQ.h"     // ModePanel, Saturation
#include "ScopeWindow.h"
#include "BrandUI.h"
#include "HSCommon.h"
#include "PresetBar.h"
#include "LinkHub.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;

enum Mode { mCabina = 0, mNivelador, mFet, mMu, mBus, numModes };

namespace ids
{
    static const juce::String mode { "comp_mode" }, mix { "comp_mix" }, link { "comp_link" };
    // Cabina
    static const juce::String cbThr { "cb_thr" }, cbRatio { "cb_ratio" }, cbKnee { "cb_knee" }, cbAtt { "cb_att" }, cbRel { "cb_rel" },
        cbAuto { "cb_auto" }, cbHold { "cb_hold" }, cbRange { "cb_range" }, cbLook { "cb_look" }, cbStyle { "cb_style" },
        cbHpf { "cb_sc_hpf" }, cbLpf { "cb_sc_lpf" }, cbGain { "cb_gain" };
    // Nivelador
    static const juce::String nvModel { "nv_model" }, nvPeak { "nv_peak" }, nvGain { "nv_gain" }, nvLimit { "nv_limit" }, nvEmph { "nv_emph" };
    // Sesenta y Siete
    static const juce::String ffRev { "ff_rev" }, ffIn { "ff_in" }, ffOut { "ff_out" }, ffAtt { "ff_att" }, ffRel { "ff_rel" }, ffRatio { "ff_ratio" };
    // Mustang
    static const juce::String muIn { "mu_in" }, muThr { "mu_thr" }, muTc { "mu_tc" }, muTrans { "mu_trans" }, muMs { "mu_ms" }, muOut { "mu_out" };
    // Formacion
    static const juce::String buThr { "bu_thr" }, buRatio { "bu_ratio" }, buAtt { "bu_att" }, buRel { "bu_rel" }, buGain { "bu_gain" },
        buHpf { "bu_hpf" }, buSat { "bu_sat" };
}

static const juce::StringArray kModeNames { "CABINA", "NIVELADOR", "SESENTA Y SIETE", "MUSTANG", juce::String::fromUTF8 ("FORMACIÓN") };
static juce::Colour modeColour (int m)
{
    const int c[] { 5, 1, 6, 2, 4 };
    return theme::bandColour (c[juce::jlimit (0, 4, m)]);
}

static juce::NormalisableRange<float> logRange (float a, float b)
{
    return { a, b,
             [] (float s, float e, float n) { return s * std::pow (e / s, n); },
             [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
             [] (float s, float e, float v) { return juce::jlimit (s, e, v); } };
}

static juce::AudioProcessorValueTreeState::ParameterLayout cabinaLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dB  = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    auto ms  = AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return v < 1 ? heq::theme::num (v * 1000.0f, 0) + T (" µs") : v < 10 ? heq::theme::num (v, 1) + " ms" : heq::theme::num (v, 0) + " ms"; });
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto hz  = AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v >= 1000 ? heq::theme::num (v / 1000.0f, 1) + " kHz" : heq::theme::num (v, 0) + " Hz"; });
    auto f = [&] (const String& id, const char* name, NormalisableRange<float> r, float def, AudioParameterFloatAttributes a)
    { l.add (std::make_unique<::hs::SmartFloat> (ParameterID { id, 1 }, T (name), r, def, a)); };
    auto c = [&] (const String& id, const char* name, StringArray items, int def)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, T (name), items, def)); };
    auto b = [&] (const String& id, const char* name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, T (name), def)); };
    auto i = [&] (const String& id, const char* name, int lo, int hi, int def)
    { l.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, T (name), lo, hi, def)); };

    c (ids::mode, "Modo", { "Cabina", "Nivelador", "Sesenta y Siete", "Mustang", T ("Formación") }, 0);
    f (ids::mix, "Mezcla", NormalisableRange<float> (0, 100, 0.1f), 100.0f, pct);

    // --- Cabina ---
    f (ids::cbThr, "Cabina: umbral", NormalisableRange<float> (-60, 0, 0.1f), 0.0f, dB);
    { NormalisableRange<float> r (1.0f, 20.0f, 0.01f); r.setSkewForCentre (4.0f);
      f (ids::cbRatio, "Cabina: ratio", r, 4.0f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 19.95f ? String ("20:1") : heq::theme::num (v, 1) + ":1"; })); }
    f (ids::cbKnee, "Cabina: rodilla", NormalisableRange<float> (0, 24, 0.1f), 0.0f, dB);   // en blanco: nada por debajo de 0 dBFS
    f (ids::cbAtt, "Cabina: ataque", logRange (0.01f, 250.0f), 10.0f, ms);
    f (ids::cbRel, "Cabina: release", logRange (5.0f, 2500.0f), 100.0f, ms);
    b (ids::cbAuto, "Cabina: release automático", false);
    f (ids::cbHold, "Cabina: hold", NormalisableRange<float> (0, 500, 0.1f), 0.0f, ms);
    f (ids::cbRange, "Cabina: rango", NormalisableRange<float> (0, 60, 0.1f), 60.0f, dB);
    f (ids::cbLook, "Cabina: lookahead", NormalisableRange<float> (0, 20, 0.01f), 0.0f, ms);
    c (ids::cbStyle, "Cabina: estilo", { "Limpio", T ("Clásico"), "Opto", "Vocal", "Bus", "Punch", "Bombeo" }, 0);
    f (ids::cbHpf, "Cabina: sidechain, corte de graves", logRange (20.0f, 500.0f), 20.0f, hz);
    f (ids::cbLpf, "Cabina: sidechain, corte de agudos", logRange (1000.0f, 20000.0f), 20000.0f, hz);
    f (ids::cbGain, "Cabina: ganancia", NormalisableRange<float> (-12, 24, 0.01f), 0.0f, dB);

    // --- Nivelador ---
    c (ids::nvModel, "Nivelador: modelo", { "LA-2", "LA-2A Gray", "LA-2A Silver" }, 1);
    f (ids::nvPeak, "Nivelador: reducción de picos", NormalisableRange<float> (0, 100, 0.1f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 0); }));
    f (ids::nvGain, "Nivelador: ganancia", NormalisableRange<float> (-10, 30, 0.01f), 0.0f, dB);
    b (ids::nvLimit, "Nivelador: limitar", false);
    f (ids::nvEmph, "Nivelador: énfasis", NormalisableRange<float> (0, 10, 0.01f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1); }));

    // --- Sesenta y Siete ---
    c (ids::ffRev, "Sesenta y Siete: revisión", { "Rev A (Bluestripe)", "Rev E (Blackface LN)", "Rev F", "Rev H (Silverface)" }, 1);
    f (ids::ffIn, "Sesenta y Siete: entrada", NormalisableRange<float> (-20, 40, 0.01f), 0.0f, dB);
    f (ids::ffOut, "Sesenta y Siete: salida", NormalisableRange<float> (-40, 20, 0.01f), 0.0f, dB);
    i (ids::ffAtt, "Sesenta y Siete: ataque", 1, 7, 4);
    i (ids::ffRel, "Sesenta y Siete: release", 1, 7, 4);
    c (ids::ffRatio, "Sesenta y Siete: ratio", { "4:1", "8:1", "12:1", "20:1", "Todos" }, 0);

    // --- Mustang ---
    f (ids::muIn, "Mustang: entrada", NormalisableRange<float> (-20, 20, 0.01f), 0.0f, dB);
    f (ids::muThr, "Mustang: umbral", NormalisableRange<float> (0, 10, 0.01f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1); }));
    i (ids::muTc, "Mustang: constante de tiempo", 1, 7, 2);
    f (ids::muTrans, "Mustang: transitorios", NormalisableRange<float> (0, 30, 0.01f), 0.0f, ms);
    b (ids::muMs, "Mustang: lateral / vertical (M/S)", false);
    f (ids::muOut, "Mustang: salida", NormalisableRange<float> (-20, 20, 0.01f), 0.0f, dB);

    // --- Formacion ---
    f (ids::buThr, "Formación: umbral", NormalisableRange<float> (-30, 15, 0.01f), 0.0f, dB);
    c (ids::buRatio, "Formación: ratio", { "2:1", "4:1", "10:1" }, 0);
    c (ids::buAtt, "Formación: ataque", { "0,1 ms", "0,3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 5);
    c (ids::buRel, "Formación: release", { "0,1 s", "0,3 s", "0,6 s", "1,2 s", "Auto" }, 4);
    f (ids::buGain, "Formación: ganancia", NormalisableRange<float> (-5, 20, 0.01f), 0.0f, dB);
    c (ids::buHpf, "Formación: filtro del sidechain", { "Apagado", "60 Hz", "90 Hz", "150 Hz" }, 0);
    c (ids::link, "Clave", { "Propia", "Envía a 1", "Envía a 2", "Envía a 3", "Envía a 4", "Escucha 1", "Escucha 2", "Escucha 3", "Escucha 4" }, 0);
    f (ids::buSat, "Formación: saturación VCA", NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct);

    hs::addCommonParameters (l);
    return l;
}

// ============================================================================
//  Presets. Bases publicadas: tiempos y usos del 1176, LA-2A (UA), SSL G Bus
//  (30 ms / auto / 2:1 en mezcla), constantes del 670 (estudio de la hoja de
//  ruta) y los estilos de Pro-C.
// ============================================================================
using PV = std::vector<std::pair<juce::String, float>>;
static hs::Preset P (const char* section, int mode, const char* cat, const char* name, PV v)
{
    v.insert (v.begin(), { ids::mode, (float) mode });
    return hs::Preset { T (cat), T (name), v, T (section) };
}

static std::vector<hs::Preset> cabinaPresets()
{
    using namespace ids;
    // Puntos de partida de las guias de compresion (Music Guy Mixing, Sound On Sound, MusicRadar,
    // manuales de UA para 1176 / LA-2A / Fairchild y del bus SSL): bombo 5:1, 15 ms / 40 ms;
    // caja 6:1, 5 ms / 80 ms; toms 5:1, 5 ms / 45 ms; bajo 8:1, 20 ms / 50 ms (8-10 dB de reduccion);
    // guitarra 3:1 rasgueo y 6:1 punteo, 3-5 ms / 50 ms; acustica 4-5:1, 10-15 ms / 50 ms;
    // piano 3:1, 5 ms / 50 ms; voz FET 4:1-8:1; opto 1-3 dB; bus 2:1, 30 ms y release auto.
    return {
        // --- Cabina (moderno) ---
        P ("Cabina", mCabina, "Instrumento/Voz", "Control suave",      { { cbStyle, 3 }, { cbThr, -24 }, { cbRatio, 3 }, { cbKnee, 12 }, { cbAtt, 10 }, { cbRel, 120 }, { cbAuto, 1 }, { cbGain, 6 } }),
        P ("Cabina", mCabina, "Instrumento/Voz", "Al frente",           { { cbStyle, 1 }, { cbThr, -22 }, { cbRatio, 4 }, { cbAtt, 5 }, { cbRel, 80 }, { cbGain, 7 }, { cbHpf, 100 } }),
        P ("Cabina", mCabina, "Instrumento/Voz", "Pop moderno",         { { cbStyle, 3 }, { cbThr, -24 }, { cbRatio, 4 }, { cbKnee, 10 }, { cbAtt, 3 }, { cbRel, 90 }, { cbGain, 8 }, { cbHpf, 120 } }),
        P ("Cabina", mCabina, "Instrumento/Voz", "Rap (picos fuera)",   { { cbStyle, 0 }, { cbThr, -20 }, { cbRatio, 6 }, { cbAtt, 1 }, { cbRel, 60 }, { cbLook, 1 }, { cbGain, 7 }, { cbHpf, 120 } }),
        P ("Cabina", mCabina, "Instrumento/Coros", "Juntos y atrás",    { { cbStyle, 2 }, { cbThr, -26 }, { cbRatio, 4 }, { cbKnee, 12 }, { cbAtt, 15 }, { cbRel, 150 }, { cbAuto, 1 }, { cbGain, 7 }, { cbHpf, 150 } }),
        P ("Cabina", mCabina, "Instrumento/Coros", "Pared constante",   { { cbStyle, 1 }, { cbThr, -30 }, { cbRatio, 8 }, { cbAtt, 5 }, { cbRel, 80 }, { cbGain, 10 }, { cbHpf, 150 } }),
        P ("Cabina", mCabina, "Instrumento/Coros", "Natural",           { { cbStyle, 0 }, { cbThr, -18 }, { cbRatio, 2.5f }, { cbKnee, 12 }, { cbAtt, 20 }, { cbRel, 150 }, { cbGain, 4 } }),
        P ("Cabina", mCabina, "Instrumento/Bombo", "Pegada",            { { cbStyle, 5 }, { cbThr, -20 }, { cbRatio, 5 }, { cbAtt, 15 }, { cbRel, 40 }, { cbHold, 20 }, { cbGain, 6 } }),
        P ("Cabina", mCabina, "Instrumento/Bombo", "Controlado",        { { cbStyle, 0 }, { cbThr, -18 }, { cbRatio, 4 }, { cbAtt, 5 }, { cbRel, 60 }, { cbGain, 4 } }),
        P ("Cabina", mCabina, "Instrumento/Bombo", "Más cola",          { { cbStyle, 1 }, { cbThr, -26 }, { cbRatio, 6 }, { cbAtt, 25 }, { cbRel, 150 }, { cbGain, 8 } }),
        P ("Cabina", mCabina, "Instrumento/Caja", "Cuerpo",             { { cbStyle, 1 }, { cbThr, -22 }, { cbRatio, 6 }, { cbAtt, 5 }, { cbRel, 80 }, { cbHold, 20 }, { cbGain, 7 } }),
        P ("Cabina", mCabina, "Instrumento/Caja", "Chasquido",          { { cbStyle, 5 }, { cbThr, -20 }, { cbRatio, 4 }, { cbAtt, 20 }, { cbRel, 60 }, { cbGain, 5 } }),
        P ("Cabina", mCabina, "Instrumento/Caja", "Aplastada",          { { cbStyle, 1 }, { cbThr, -30 }, { cbRatio, 10 }, { cbAtt, 1 }, { cbRel, 60 }, { cbGain, 10 }, { mix, 60 } }),
        P ("Cabina", mCabina, "Instrumento/Toms", "Toms",               { { cbStyle, 0 }, { cbThr, -20 }, { cbRatio, 5 }, { cbKnee, 6 }, { cbAtt, 5 }, { cbRel, 45 }, { cbHold, 40 }, { cbGain, 5 } }),
        P ("Cabina", mCabina, "Instrumento/Toms", "Más cuerpo",         { { cbStyle, 5 }, { cbThr, -24 }, { cbRatio, 4 }, { cbAtt, 25 }, { cbRel, 120 }, { cbGain, 6 } }),
        P ("Cabina", mCabina, "Instrumento/Toms", "Redobles rápidos",   { { cbStyle, 0 }, { cbThr, -20 }, { cbRatio, 5 }, { cbAtt, 5 }, { cbRel, 45 }, { cbAuto, 1 }, { cbGain, 5 } }),
        P ("Cabina", mCabina, "Instrumento/Bus de batería", "Pegamento", { { cbStyle, 4 }, { cbThr, -18 }, { cbRatio, 2 }, { cbAtt, 30 }, { cbRel, 200 }, { cbAuto, 1 }, { cbGain, 4 } }),
        P ("Cabina", mCabina, "Instrumento/Bus de batería", "Aplastada en paralelo", { { cbStyle, 5 }, { cbThr, -35 }, { cbRatio, 10 }, { cbAtt, 1 }, { cbRel, 50 }, { cbGain, 10 }, { mix, 40 } }),
        P ("Cabina", mCabina, "Instrumento/Bus de batería", "Bombeo con sala", { { cbStyle, 6 }, { cbThr, -24 }, { cbRatio, 6 }, { cbAtt, 10 }, { cbRel, 120 }, { cbGain, 7 }, { mix, 70 } }),
        P ("Cabina", mCabina, "Instrumento/Bajo", "Nivelado",           { { cbStyle, 2 }, { cbThr, -24 }, { cbRatio, 4 }, { cbAtt, 15 }, { cbRel, 200 }, { cbAuto, 1 }, { cbGain, 8 } }),
        P ("Cabina", mCabina, "Instrumento/Bajo", "Firme (8:1)",        { { cbStyle, 0 }, { cbThr, -28 }, { cbRatio, 8 }, { cbKnee, 6 }, { cbAtt, 20 }, { cbRel, 50 }, { cbHold, 15 }, { cbGain, 9 } }),
        P ("Cabina", mCabina, "Instrumento/Bajo", "Slap",               { { cbStyle, 1 }, { cbThr, -24 }, { cbRatio, 8 }, { cbAtt, 2 }, { cbRel, 60 }, { cbGain, 8 } }),
        P ("Cabina", mCabina, "Instrumento/Bajo", "808 controlado",     { { cbStyle, 2 }, { cbThr, -18 }, { cbRatio, 3 }, { cbAtt, 25 }, { cbRel, 250 }, { cbGain, 5 } }),
        P ("Cabina", mCabina, "Instrumento/Guitarra eléctrica", "Rasgueo", { { cbStyle, 0 }, { cbThr, -16 }, { cbRatio, 3 }, { cbAtt, 4 }, { cbRel, 50 }, { cbGain, 3 } }),
        P ("Cabina", mCabina, "Instrumento/Guitarra eléctrica", "Punteo", { { cbStyle, 1 }, { cbThr, -22 }, { cbRatio, 6 }, { cbAtt, 10 }, { cbRel, 50 }, { cbGain, 6 } }),
        P ("Cabina", mCabina, "Instrumento/Guitarra eléctrica", "Limpia con sustain", { { cbStyle, 2 }, { cbThr, -28 }, { cbRatio, 4 }, { cbAtt, 15 }, { cbRel, 300 }, { cbGain, 8 } }),
        P ("Cabina", mCabina, "Instrumento/Guitarra acústica", "Natural", { { cbStyle, 0 }, { cbThr, -20 }, { cbRatio, 2.5f }, { cbKnee, 12 }, { cbAtt, 15 }, { cbRel, 150 }, { cbGain, 5 } }),
        P ("Cabina", mCabina, "Instrumento/Guitarra acústica", "Rasgueo uniforme", { { cbStyle, 0 }, { cbThr, -24 }, { cbRatio, 4.5f }, { cbKnee, 12 }, { cbAtt, 12 }, { cbRel, 50 }, { cbGain, 7 } }),
        P ("Cabina", mCabina, "Instrumento/Guitarra acústica", "Punteo", { { cbStyle, 2 }, { cbThr, -20 }, { cbRatio, 3 }, { cbAtt, 20 }, { cbRel, 120 }, { cbGain, 4 } }),
        P ("Cabina", mCabina, "Instrumento/Piano", "Piano en la mezcla", { { cbStyle, 0 }, { cbThr, -20 }, { cbRatio, 3 }, { cbAtt, 5 }, { cbRel, 50 }, { cbHold, 50 }, { cbGain, 5 } }),
        P ("Cabina", mCabina, "Instrumento/Piano", "Piano solo",        { { cbStyle, 2 }, { cbThr, -16 }, { cbRatio, 2 }, { cbKnee, 12 }, { cbAtt, 20 }, { cbRel, 200 }, { cbAuto, 1 }, { cbGain, 3 } }),
        P ("Cabina", mCabina, "Instrumento/Piano", "Piano pop",         { { cbStyle, 1 }, { cbThr, -24 }, { cbRatio, 4 }, { cbAtt, 3 }, { cbRel, 40 }, { cbGain, 7 } }),
        P ("Cabina", mCabina, "Instrumento/Teclados y sintes", "Bajo sinte", { { cbStyle, 0 }, { cbThr, -18 }, { cbRatio, 4 }, { cbAtt, 10 }, { cbRel, 80 }, { cbGain, 4 } }),
        P ("Cabina", mCabina, "Instrumento/Teclados y sintes", "Pad que respira", { { cbStyle, 6 }, { cbThr, -22 }, { cbRatio, 6 }, { cbAtt, 1 }, { cbRel, 200 }, { cbGain, 6 } }),
        P ("Cabina", mCabina, "Instrumento/Teclados y sintes", "Lead firme", { { cbStyle, 1 }, { cbThr, -20 }, { cbRatio, 4 }, { cbAtt, 5 }, { cbRel, 80 }, { cbGain, 5 } }),
        P ("Cabina", mCabina, "Tarea/Paralelo", "Compresión New York",  { { cbStyle, 1 }, { cbThr, -40 }, { cbRatio, 10 }, { cbAtt, 1 }, { cbRel, 80 }, { cbGain, 12 }, { mix, 35 } }),
        P ("Cabina", mCabina, "Tarea/Paralelo", "Voz en paralelo",      { { cbStyle, 0 }, { cbThr, -40 }, { cbRatio, 20 }, { cbAtt, 1 }, { cbRel, 100 }, { cbGain, 14 }, { mix, 25 } }),
        P ("Cabina", mCabina, "Tarea/Picos", "Cazar picos",             { { cbStyle, 0 }, { cbThr, -6 }, { cbRatio, 20 }, { cbKnee, 0 }, { cbAtt, 0.05f }, { cbRel, 50 }, { cbLook, 2 } }),
        P ("Cabina", mCabina, "Tarea/Picos", "Recortar transitorios",   { { cbStyle, 0 }, { cbThr, -12 }, { cbRatio, 10 }, { cbAtt, 0.1f }, { cbRel, 30 }, { cbLook, 1 }, { cbGain, 2 } }),
        P ("Cabina", mCabina, "Tarea/Sidechain", "Sin graves en el detector", { { cbStyle, 0 }, { cbThr, -20 }, { cbRatio, 3 }, { cbAtt, 10 }, { cbRel, 120 }, { cbHpf, 150 }, { cbGain, 5 } }),
        P ("Cabina", mCabina, "Tarea/Sidechain", "Bombeo (con clave)",  { { cbStyle, 6 }, { cbThr, -18 }, { cbRatio, 8 }, { cbKnee, 0 }, { cbAtt, 1 }, { cbRel, 150 }, { cbHold, 20 }, { cbGain, 8 } }),
        P ("Cabina", mCabina, "Tarea/Máster", "Glue suave",             { { cbStyle, 4 }, { cbThr, -12 }, { cbRatio, 1.5f }, { cbKnee, 12 }, { cbAtt, 30 }, { cbRel, 300 }, { cbAuto, 1 }, { cbGain, 2 } }),

        // --- Nivelador (opto, LA-2A) ---
        P ("Nivelador", mNivelador, "Instrumento/Voz", "Nivelado clásico (Gray)", { { nvModel, 1 }, { nvPeak, 45 }, { nvGain, 6 } }),
        P ("Nivelador", mNivelador, "Instrumento/Voz", "Directo (Silver)",        { { nvModel, 2 }, { nvPeak, 40 }, { nvGain, 5 } }),
        P ("Nivelador", mNivelador, "Instrumento/Voz", "Voz delante",             { { nvModel, 2 }, { nvPeak, 55 }, { nvGain, 8 }, { nvEmph, 3 } }),
        P ("Nivelador", mNivelador, "Instrumento/Voz", "Con cuerpo (LA-2)",       { { nvModel, 0 }, { nvPeak, 50 }, { nvGain, 7 } }),
        P ("Nivelador", mNivelador, "Instrumento/Coros", "Suaves",                { { nvModel, 1 }, { nvPeak, 50 }, { nvGain, 6 }, { nvEmph, 4 } }),
        P ("Nivelador", mNivelador, "Instrumento/Coros", "Muy juntos",            { { nvModel, 2 }, { nvPeak, 65 }, { nvGain, 9 } }),
        P ("Nivelador", mNivelador, "Instrumento/Coros", "Cálidos (LA-2)",        { { nvModel, 0 }, { nvPeak, 45 }, { nvGain, 6 } }),
        P ("Nivelador", mNivelador, "Instrumento/Bajo", "Cálido (LA-2)",          { { nvModel, 0 }, { nvPeak, 50 }, { nvGain, 7 } }),
        P ("Nivelador", mNivelador, "Instrumento/Bajo", "Uniforme (Gray)",        { { nvModel, 1 }, { nvPeak, 60 }, { nvGain, 9 } }),
        P ("Nivelador", mNivelador, "Instrumento/Bajo", "Limitado (Silver)",      { { nvModel, 2 }, { nvPeak, 55 }, { nvGain, 7 }, { nvLimit, 1 } }),
        P ("Nivelador", mNivelador, "Instrumento/Guitarra acústica", "Rasgueo",   { { nvModel, 1 }, { nvPeak, 38 }, { nvGain, 4 } }),
        P ("Nivelador", mNivelador, "Instrumento/Guitarra acústica", "Punteo",    { { nvModel, 2 }, { nvPeak, 30 }, { nvGain, 3 } }),
        P ("Nivelador", mNivelador, "Instrumento/Guitarra acústica", "Brillo controlado", { { nvModel, 1 }, { nvPeak, 40 }, { nvGain, 5 }, { nvEmph, 6 } }),
        P ("Nivelador", mNivelador, "Instrumento/Cuerdas", "Suave (LA-2)",        { { nvModel, 0 }, { nvPeak, 35 }, { nvGain, 4 } }),
        P ("Nivelador", mNivelador, "Instrumento/Cuerdas", "Frase uniforme",      { { nvModel, 1 }, { nvPeak, 45 }, { nvGain, 5 } }),
        P ("Nivelador", mNivelador, "Instrumento/Cuerdas", "Solista",             { { nvModel, 2 }, { nvPeak, 35 }, { nvGain, 4 }, { nvEmph, 3 } }),
        P ("Nivelador", mNivelador, "Instrumento/Metales", "Sección",             { { nvModel, 1 }, { nvPeak, 40 }, { nvGain, 4 }, { nvEmph, 5 } }),
        P ("Nivelador", mNivelador, "Instrumento/Metales", "Saxo",                { { nvModel, 0 }, { nvPeak, 45 }, { nvGain, 6 } }),
        P ("Nivelador", mNivelador, "Instrumento/Metales", "Trompeta (picos)",    { { nvModel, 2 }, { nvPeak, 50 }, { nvGain, 5 }, { nvLimit, 1 } }),
        P ("Nivelador", mNivelador, "Instrumento/Bus de batería", "Rápido (Silver)", { { nvModel, 2 }, { nvPeak, 55 }, { nvGain, 6 }, { nvLimit, 1 } }),
        P ("Nivelador", mNivelador, "Instrumento/Piano", "Piano suave",           { { nvModel, 1 }, { nvPeak, 35 }, { nvGain, 3 } }),
        P ("Nivelador", mNivelador, "Tarea/Limitar", "Picos de la voz",           { { nvModel, 1 }, { nvPeak, 40 }, { nvGain, 4 }, { nvLimit, 1 } }),
        P ("Nivelador", mNivelador, "Tarea/Paralelo", "Densidad",                 { { nvModel, 0 }, { nvPeak, 70 }, { nvGain, 12 }, { mix, 50 } }),
        P ("Nivelador", mNivelador, "Tarea/Sibilancia", "Menos sensible al brillo", { { nvModel, 1 }, { nvPeak, 45 }, { nvGain, 6 }, { nvEmph, 8 } }),
        P ("Nivelador", mNivelador, "Tarea/Nivelar", "1-2 dB, solo asentar",      { { nvModel, 1 }, { nvPeak, 25 }, { nvGain, 2 } }),

        // --- Sesenta y Siete (FET, 1176) ---  ataque y release: 1 = lento, 7 = rapido
        P ("Sesenta y Siete", mFet, "Instrumento/Voz", "Clásico 4:1",           { { ffRev, 1 }, { ffIn, 8 }, { ffOut, 1 }, { ffAtt, 3 }, { ffRel, 5 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Voz", "Agresivo 8:1",          { { ffRev, 1 }, { ffIn, 12 }, { ffOut, 2 }, { ffAtt, 5 }, { ffRel, 5 }, { ffRatio, 1 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Voz", "Rock (Rev F)",          { { ffRev, 2 }, { ffIn, 12 }, { ffOut, 2 }, { ffAtt, 4 }, { ffRel, 6 }, { ffRatio, 1 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Voz", "Rap al frente",         { { ffRev, 1 }, { ffIn, 12 }, { ffOut, 3 }, { ffAtt, 6 }, { ffRel, 7 }, { ffRatio, 2 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bombo", "Ataque",              { { ffRev, 1 }, { ffIn, 6 }, { ffOut, 1.5f }, { ffAtt, 1 }, { ffRel, 6 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bombo", "Gordo",               { { ffRev, 0 }, { ffIn, 10 }, { ffOut, 2 }, { ffAtt, 2 }, { ffRel, 4 }, { ffRatio, 1 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bombo", "Seco y corto",        { { ffRev, 1 }, { ffIn, 8 }, { ffOut, 1 }, { ffAtt, 3 }, { ffRel, 7 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Caja", "Chasquido",            { { ffRev, 3 }, { ffIn, 8 }, { ffOut, 1 }, { ffAtt, 2 }, { ffRel, 7 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Caja", "Gorda (8:1)",          { { ffRev, 1 }, { ffIn, 12 }, { ffOut, 2 }, { ffAtt, 3 }, { ffRel, 6 }, { ffRatio, 1 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Caja", "Explosiva (todos)",    { { ffRev, 0 }, { ffIn, 14 }, { ffOut, 2 }, { ffAtt, 5 }, { ffRel, 7 }, { ffRatio, 4 }, { mix, 50 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bus de batería", "Todos los botones (sala)", { { ffRev, 0 }, { ffIn, 14 }, { ffOut, 2 }, { ffAtt, 5 }, { ffRel, 7 }, { ffRatio, 4 }, { mix, 60 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bus de batería", "Paralelo 4:1", { { ffRev, 1 }, { ffIn, 16 }, { ffOut, 3 }, { ffAtt, 4 }, { ffRel, 6 }, { ffRatio, 0 }, { mix, 35 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bus de batería", "Pegada",     { { ffRev, 1 }, { ffIn, 6 }, { ffOut, 1 }, { ffAtt, 2 }, { ffRel, 6 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bajo", "Gruñido (Rev A)",      { { ffRev, 0 }, { ffIn, 8 }, { ffOut, 1 }, { ffAtt, 3 }, { ffRel, 5 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bajo", "Uniforme 8:1",         { { ffRev, 1 }, { ffIn, 12 }, { ffOut, 2 }, { ffAtt, 3 }, { ffRel, 4 }, { ffRatio, 1 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Bajo", "Slap 12:1",            { { ffRev, 1 }, { ffIn, 10 }, { ffOut, 2 }, { ffAtt, 6 }, { ffRel, 5 }, { ffRatio, 2 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Guitarra eléctrica", "Más sustain", { { ffRev, 1 }, { ffIn, 10 }, { ffOut, 2 }, { ffAtt, 4 }, { ffRel, 4 }, { ffRatio, 1 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Guitarra eléctrica", "Limpia con chispa", { { ffRev, 0 }, { ffIn, 8 }, { ffOut, 1 }, { ffAtt, 2 }, { ffRel, 5 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Guitarra eléctrica", "Funk",    { { ffRev, 1 }, { ffIn, 12 }, { ffOut, 2 }, { ffAtt, 5 }, { ffRel, 6 }, { ffRatio, 1 } }),
        P ("Sesenta y Siete", mFet, "Instrumento/Piano", "Piano rockero",       { { ffRev, 3 }, { ffIn, 8 }, { ffOut, 1 }, { ffAtt, 3 }, { ffRel, 5 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Tarea/Limitar", "Limitador rápido 20:1",   { { ffRev, 2 }, { ffIn, 6 }, { ffOut, -4 }, { ffAtt, 7 }, { ffRel, 7 }, { ffRatio, 3 } }),
        P ("Sesenta y Siete", mFet, "Tarea/Color", "Solo color (Rev A)",        { { ffRev, 0 }, { ffIn, 2 }, { ffOut, -2 }, { ffAtt, 3 }, { ffRel, 7 }, { ffRatio, 0 } }),
        P ("Sesenta y Siete", mFet, "Tarea/Color", "Distorsión de FET",         { { ffRev, 0 }, { ffIn, 20 }, { ffOut, -2 }, { ffAtt, 7 }, { ffRel, 7 }, { ffRatio, 4 }, { mix, 40 } }),

        // --- Mustang (variable-mu, Fairchild 670) ---
        P ("Mustang", mMu, "Instrumento/Bus de batería", "1 · Punch",          { { muTc, 1 }, { muThr, 5 }, { muIn, 3 }, { muOut, 5 } }),
        P ("Mustang", mMu, "Instrumento/Bus de batería", "2 · Denso",          { { muTc, 2 }, { muThr, 7 }, { muIn, 4 }, { muOut, 7 } }),
        P ("Mustang", mMu, "Instrumento/Bus de batería", "Sala respirando",    { { muTc, 3 }, { muThr, 6 }, { muIn, 3 }, { muOut, 6 }, { mix, 60 } }),
        P ("Mustang", mMu, "Instrumento/Bajo", "2 · Pulso",                     { { muTc, 2 }, { muThr, 6 }, { muIn, 2 }, { muOut, 6 } }),
        P ("Mustang", mMu, "Instrumento/Bajo", "1 · Rápido",                    { { muTc, 1 }, { muThr, 5 }, { muIn, 2 }, { muOut, 5 } }),
        P ("Mustang", mMu, "Instrumento/Bajo", "4 · Cálido",                    { { muTc, 4 }, { muThr, 5 }, { muIn, 4 }, { muOut, 4 } }),
        P ("Mustang", mMu, "Instrumento/Voz", "3 · Voz",                        { { muTc, 3 }, { muThr, 6 }, { muIn, 2 }, { muOut, 6 } }),
        P ("Mustang", mMu, "Instrumento/Voz", "2 · Voz con golpe",              { { muTc, 2 }, { muThr, 5 }, { muTrans, 10 }, { muOut, 4 } }),
        P ("Mustang", mMu, "Instrumento/Voz", "5 · Balada",                     { { muTc, 5 }, { muThr, 5 }, { muIn, 2 }, { muOut, 4 } }),
        P ("Mustang", mMu, "Instrumento/Cuerdas", "3 · Frase con golpe",       { { muTc, 3 }, { muThr, 5 }, { muTrans, 12 }, { muOut, 2 } }),
        P ("Mustang", mMu, "Instrumento/Cuerdas", "5 · Lento",                 { { muTc, 5 }, { muThr, 4 }, { muOut, 2 } }),
        P ("Mustang", mMu, "Instrumento/Cuerdas", "4 · Sección",               { { muTc, 4 }, { muThr, 4 }, { muTrans, 8 }, { muOut, 2 } }),
        P ("Mustang", mMu, "Instrumento/Piano", "4 · Piano",                   { { muTc, 4 }, { muThr, 4 }, { muTrans, 10 }, { muOut, 2 } }),
        P ("Mustang", mMu, "Tarea/Máster", "4 · Pegamento",                    { { muTc, 4 }, { muThr, 4 }, { muOut, 1.5f } }),
        P ("Mustang", mMu, "Tarea/Máster", "5 · Auto lento",                   { { muTc, 5 }, { muThr, 4 }, { muOut, 1.5f } }),
        P ("Mustang", mMu, "Tarea/Máster", "6 · Auto profundo",                { { muTc, 6 }, { muThr, 5 }, { muOut, 2 } }),
        P ("Mustang", mMu, "Tarea/Máster", "7 · Constante Hankins",            { { muTc, 7 }, { muThr, 4 }, { muTrans, 8 }, { muOut, 1.5f } }),
        P ("Mustang", mMu, "Tarea/M-S", "Centro firme, lados libres",          { { muTc, 3 }, { muThr, 5 }, { muMs, 1 }, { muOut, 1 } }),
        P ("Mustang", mMu, "Tarea/Color", "Solo válvulas",                     { { muTc, 4 }, { muThr, 1 }, { muIn, 6 }, { muOut, -6 } }),

        // --- Formación (bus VCA, SSL) ---
        P ("Formación", mBus, "Instrumento/Bus de batería", "Golpe",            { { buThr, -18 }, { buRatio, 1 }, { buAtt, 4 }, { buRel, 0 }, { buGain, 4 } }),
        P ("Formación", mBus, "Instrumento/Bus de batería", "Aplastado en paralelo", { { buThr, -25 }, { buRatio, 2 }, { buAtt, 1 }, { buRel, 0 }, { buGain, 10 }, { mix, 40 } }),
        P ("Formación", mBus, "Instrumento/Bus de batería", "Pegamento 2:1",    { { buThr, -14 }, { buRatio, 0 }, { buAtt, 5 }, { buRel, 4 }, { buGain, 3 }, { buHpf, 1 } }),
        P ("Formación", mBus, "Instrumento/Bus de batería", "Bombeo",           { { buThr, -20 }, { buRatio, 1 }, { buAtt, 4 }, { buRel, 1 }, { buGain, 5 } }),
        P ("Formación", mBus, "Instrumento/Bus de guitarras", "Unidas",         { { buThr, -14 }, { buRatio, 0 }, { buAtt, 3 }, { buRel, 2 }, { buGain, 3 } }),
        P ("Formación", mBus, "Instrumento/Bus de guitarras", "Muro (4:1)",     { { buThr, -16 }, { buRatio, 1 }, { buAtt, 4 }, { buRel, 4 }, { buGain, 4 }, { buSat, 20 } }),
        P ("Formación", mBus, "Instrumento/Bus de guitarras", "Acústicas",      { { buThr, -10 }, { buRatio, 0 }, { buAtt, 5 }, { buRel, 3 }, { buGain, 2 } }),
        P ("Formación", mBus, "Instrumento/Bus de voces", "Coros juntos",       { { buThr, -14 }, { buRatio, 1 }, { buAtt, 3 }, { buRel, 4 }, { buGain, 3 }, { buHpf, 3 } }),
        P ("Formación", mBus, "Instrumento/Bus de voces", "Voces suaves",       { { buThr, -10 }, { buRatio, 0 }, { buAtt, 4 }, { buRel, 4 }, { buGain, 2 }, { buHpf, 3 } }),
        P ("Formación", mBus, "Instrumento/Bus de voces", "Voces delante",      { { buThr, -16 }, { buRatio, 1 }, { buAtt, 2 }, { buRel, 2 }, { buGain, 4 } }),
        P ("Formación", mBus, "Tarea/Máster", "Clásico 2:1",                    { { buThr, -10 }, { buRatio, 0 }, { buAtt, 5 }, { buRel, 4 }, { buGain, 2 } }),
        P ("Formación", mBus, "Tarea/Máster", "Pegamento suave",                { { buThr, -6 }, { buRatio, 0 }, { buAtt, 5 }, { buRel, 4 }, { buGain, 1 } }),
        P ("Formación", mBus, "Tarea/Máster", "El bombo manda",                 { { buThr, -12 }, { buRatio, 1 }, { buAtt, 5 }, { buRel, 1 }, { buGain, 3 }, { buHpf, 2 } }),
        P ("Formación", mBus, "Tarea/Máster", "Con energía",                    { { buThr, -14 }, { buRatio, 1 }, { buAtt, 4 }, { buRel, 4 }, { buGain, 3 }, { buSat, 25 } }),
        P ("Formación", mBus, "Tarea/Color", "Saturación VCA",                  { { buThr, -4 }, { buRatio, 0 }, { buAtt, 5 }, { buRel, 4 }, { buSat, 60 } }),
    };
}

// ============================================================================
//  Datos para la pantalla (hilo de audio -> interfaz, sin bloqueos)
// ============================================================================
struct ScopeFrame { float in = 0, out = 0, gr = 0; };

class CabinaProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    static constexpr int scopeFrames = 32768, frameLen = 128;   // cabe la vista de 30 s

    CabinaProcessor()
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "Cabina", cabinaLayout())
    {
        presets = std::make_unique<hs::PresetManager> (*this, cabinaPresets(), "Axial Compressor");
        presets->onLoaded = [this] { resetPending = true; };
    }

    float v (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    int iv (const juce::String& id) const { return juce::roundToInt (v (id)); }
    bool bv (const juce::String& id) const { return v (id) > 0.5f; }
    int getMode() const { return juce::jlimit (0, numModes - 1, iv (ids::mode)); }

    // --- Ajustes de cada modo (tambien los usa la pantalla para la curva) ---
    dyn::cabina::Params cabinaParams() const
    {
        dyn::cabina::Params p;
        p.thr = v (ids::cbThr); p.ratio = v (ids::cbRatio); p.knee = v (ids::cbKnee); p.attMs = v (ids::cbAtt); p.relMs = v (ids::cbRel);
        p.autoRel = bv (ids::cbAuto); p.holdMs = v (ids::cbHold); p.range = v (ids::cbRange); p.style = iv (ids::cbStyle);
        return p;
    }
    dyn::nivelador::Params nivParams() const { return { (double) v (ids::nvPeak), bv (ids::nvLimit), (double) v (ids::nvEmph), iv (ids::nvModel) }; }
    dyn::fet::Params fetParams() const { return { (double) v (ids::ffIn), iv (ids::ffAtt), iv (ids::ffRel), iv (ids::ffRatio), iv (ids::ffRev) }; }
    dyn::mu::Params muParams() const { return { (double) v (ids::muIn), (double) v (ids::muThr), iv (ids::muTc), (double) v (ids::muTrans), bv (ids::muMs) }; }
    dyn::bus::Params busParams() const { return { (double) v (ids::buThr), iv (ids::buRatio), iv (ids::buAtt), iv (ids::buRel) }; }

    // Curva estatica: entrada (dBFS) -> salida (dBFS) sin la ganancia de salida
    double staticOut (double xDb) const
    {
        switch (getMode())
        {
            case mNivelador: return xDb - dyn::nivelador::staticGR (xDb, nivParams());
            case mFet:       { auto p = fetParams(); return xDb + p.inputDb - dyn::fet::staticGR (xDb, p); }
            case mMu:        { auto p = muParams(); return xDb + p.inputDb - dyn::mu::staticGR (xDb, p); }
            case mBus:       return xDb - dyn::bus::staticGR (xDb, busParams());
            default:         return xDb - dyn::cabina::staticGR (xDb, cabinaParams());
        }
    }

    // Umbral para dibujar la linea en la forma de onda
    double thresholdDb() const
    {
        switch (getMode())
        {
            case mNivelador: return dyn::nivelador::threshold (nivParams());
            case mFet:       return dyn::fet::kThreshold - v (ids::ffIn);
            case mMu:        return dyn::mu::thresholdDb (muParams()) - v (ids::muIn);
            case mBus:       return v (ids::buThr);
            default:         return v (ids::cbThr);
        }
    }

    int requestedLookahead() const { return (getMode() == mCabina && apvts.getRawParameterValue (hs::cid::live)->load() < 0.5f) ? juce::jlimit (0, maxLook - 1, juce::roundToInt (v (ids::cbLook) * 0.001 * fs.load())) : 0; }
    // el lookahead en uso cambia con fundido (cambiarlo de golpe salta el audio)
    int lookaheadSamples() const { return juce::jlimit (0, maxLook - 1, output.structure (1)); }

    void prepareToPlay (double sr, int bs) override
    {
        fs.store (sr);
        const int nCh = juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels()));
        const int maxB = juce::jmax (bs, 512);
        cabina.prepare (sr); niv.prepare (sr); fet.prepare (sr); mu.prepare (sr); bus.prepare (sr);
        sat.prepare (sr, maxB, nCh);
        maxLook = juce::roundToInt (0.021 * sr) + 1;
        for (auto& d : delay) d.assign ((size_t) maxLook, 0.0f);
        delayPos = 0;
        dry.setSize (2, maxB);
        keyScratch.assign ((size_t) maxB, 0.0f);   // tantas muestras como el trozo mas grande que llega (antes, fijo en 16384)
        output.prepare (sr, maxB, nCh);
        lastMode = -1;
        for (auto& f : scHp) f.reset();
        for (auto& f : scLp) f.reset();
        for (auto& f : tone) f.reset();
        const int lat = lookaheadSamples();
        reportedLatency = lat;
        setLatencySamples (lat);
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

        output.requestStructure ({ getMode(), requestedLookahead(), juce::roundToInt (apvts.getRawParameterValue (hs::cid::quality)->load()) });   // cambio de modo con fundido, sin clic
        const int lat = lookaheadSamples();
        if (lat != reportedLatency.load()) { reportedLatency = lat; triggerAsyncUpdate(); }
        output.setLatency (lat);
        output.process (buffer, nCh, bv (hs::cid::bypass), bv (hs::cid::autoGain), bv (hs::cid::delta),
                        [&] (juce::AudioBuffer<float>& b) { processInner (b, nCh, lat); }, bv (hs::cid::phase), juce::roundToInt (apvts.getRawParameterValue (hs::cid::channel)->load()));
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh, int look)
    {
        const int mode = juce::jlimit (0, numModes - 1, output.structure (0));
        sat.setHighQuality (output.structure (2) == 1);   // calidad: sobremuestreo x2 o x4 en el color
        const double sr = fs.load();
        if (resetPending.exchange (false)) { lastMode = -1; outGain = -1.0f; wet = -1.0f; }
        if (mode != lastMode)
        {
            cabina.reset(); niv.reset(); fet.reset(); mu.reset(); bus.reset();
            for (auto& f : scHp) f.reset();
            for (auto& f : scLp) f.reset();
            lastMode = mode;
        }

        // Filtros del sidechain y de tono segun el modo
        for (int c = 0; c < 2; ++c)
        {
            scHp[(size_t) c].identity(); scLp[(size_t) c].identity(); tone[(size_t) c].identity();
            if (mode == mCabina)
            {
                if (v (ids::cbHpf) > 21.0f) scHp[(size_t) c].highPass (v (ids::cbHpf), sr);
                if (v (ids::cbLpf) < 19900.0f) scLp[(size_t) c].lowPass (v (ids::cbLpf), sr);
            }
            else if (mode == mNivelador && v (ids::nvEmph) > 0.01f)
                scHp[(size_t) c].highShelf (3000.0, sr, -1.2 * v (ids::nvEmph));   // enfasis: el brillo empuja menos
            else if (mode == mBus && iv (ids::buHpf) > 0)
            {
                const double f[] { 0, 60, 90, 150 };
                scHp[(size_t) c].highPass (f[juce::jlimit (0, 3, iv (ids::buHpf))], sr);
            }
            if (mode == mNivelador && iv (ids::nvModel) == dyn::nivelador::LA2) tone[(size_t) c].lowPass (11000.0, sr, 0.6);   // LA-2: mas apagado
        }

        const auto cp = cabinaParams(); const auto np = nivParams(); const auto fp = fetParams(); const auto mp = muParams(); const auto bp = busParams();
        const int n = buffer.getNumSamples();
        float* L = buffer.getWritePointer (0);
        float* R = nCh > 1 ? buffer.getWritePointer (1) : nullptr;

        // Clave enlazada: enviar la entrada a un grupo o comprimir con la de otra pista
        const int lk = juce::roundToInt (apvts.getRawParameterValue (ids::link)->load());
        bool timelineOk = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto t = pos->getTimeInSamples()) { timelineOk = true; if (*t != lastHostTime) { timeline = *t; lastHostTime = *t; } }
        const int sendGroup = (timelineOk && lk >= 1 && lk <= 4) ? lk : 0, listenGroup = (timelineOk && lk >= 5) ? lk - 4 : 0;
        if (sendGroup > 0)
        {
            for (int i = 0; i < n; ++i) keyScratch[(size_t) i] = 0.5f * (L[i] + (R != nullptr ? R[i] : L[i]));
            hs::KeyHub::get().write (sendGroup, timeline, keyScratch.data(), n);
        }
        const int64_t keyLag = listenGroup > 0 ? hs::KeyHub::get().lagFor (listenGroup, timeline, n) : -1;
        keyStatus = listenGroup > 0 ? (keyLag < 0 ? 3 : keyLag == 0 ? 1 : 2) : (sendGroup > 0 ? 4 : 0);

        // Copia seca (para la mezcla) alineada con el lookahead
        for (int c = 0; c < nCh; ++c) dry.copyFrom (c, 0, buffer, c, 0, n);

        const double inGain = mode == mFet ? dyn::dbToGain (v (ids::ffIn)) : (mode == mMu ? dyn::dbToGain (v (ids::muIn)) : 1.0);
        double grSum = 0, grMax = 0;

        for (int i = 0; i < n; ++i)
        {
            const double xl = L[i], xr = R != nullptr ? R[i] : L[i];

            // Retardo de lookahead (solo Cabina)
            double dl = xl, dr = xr;
            if (look > 0)
            {
                const int rd = (delayPos - look + maxLook) % maxLook;
                dl = delay[0][(size_t) rd]; dr = delay[1][(size_t) rd];
                delay[0][(size_t) delayPos] = (float) xl; delay[1][(size_t) delayPos] = (float) xr;
                delayPos = (delayPos + 1) % maxLook;
                dry.setSample (0, i, (float) dl);
                if (nCh > 1) dry.setSample (1, i, (float) dr);
            }

            double kl = xl, kr = xr;
            if (keyLag >= 0) kl = kr = hs::KeyHub::get().read (listenGroup, timeline + i - keyLag);   // la clave de la otra pista
            const double sl = scLp[0].process (scHp[0].process (kl)), sr2 = scLp[1].process (scHp[1].process (kr));
            double gl = 0, gr = 0;   // reduccion (dB)
            switch (mode)
            {
                case mNivelador: gl = gr = niv.process (sl, sr2, np); break;
                case mFet:       gl = gr = fet.process (sl, sr2, fp); break;
                case mMu:
                    if (mp.ms) mu.process (0.5 * (sl + sr2), 0.5 * (sl - sr2), mp, gl, gr);
                    else       mu.process (sl, sr2, mp, gl, gr);
                    break;
                case mBus:       gl = gr = bus.process (sl, sr2, bp); break;
                default:         gl = gr = cabina.process (sl, sr2, cp); break;
            }

            double ol, orr;
            if (mode == mMu && mp.ms)
            {
                const double m = 0.5 * (dl + dr) * inGain * dyn::dbToGain (-gl), s = 0.5 * (dl - dr) * inGain * dyn::dbToGain (-gr);
                ol = m + s; orr = m - s;
            }
            else
            {
                ol = dl * inGain * dyn::dbToGain (-gl);
                orr = dr * inGain * dyn::dbToGain (-gr);
            }
            L[i] = (float) tone[0].process (ol);
            if (R != nullptr) R[i] = (float) tone[1].process (orr);

            const double g = std::max (gl, gr);
            grSum += g; grMax = std::max (grMax, g);
            if (i < (int) grTrace.size()) grTrace[(size_t) i] = (float) g;
            pushScope (std::max (std::abs (dl), std::abs (dr)), std::max (std::abs (L[i]), R != nullptr ? std::abs (R[i]) : 0.0f), g);
        }
        currentGR = (float) grMax;
        timeline += n;

        // Color propio de cada modo, ligado a la reduccion media del bloque
        // Color propio de cada modo, ligado a la reduccion: se aplica en trozos fijos
        // de 64 muestras con la reduccion suavizada (50 ms), asi no depende del
        // tamano de bloque del DAW
        for (int pos = 0; pos < n; pos += 64)
        {
            const int len = juce::jmin (64, n - pos);
            double sum = 0; for (int i = pos; i < pos + len; ++i) sum += grTrace[(size_t) i];
            grColour += (1.0 - std::exp (-(double) len / (0.05 * fs.load()))) * (sum / len - grColour);
            const double grAvg = grColour;
            juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) nCh, (size_t) n);
            auto sub = block.getSubBlock ((size_t) pos, (size_t) len);
            switch (mode)
            {
                case mNivelador: sat.process (sub, (float) (0.06 + std::min (0.25, grAvg / 40.0)), 0.15); break;
                case mFet:
                {
                    const auto ri = dyn::fet::revInfo (fp.revision);
                    const double amt = ri.distortion * std::min (1.0, grAvg / 12.0) * (dyn::fet::allButtons (fp.ratio) ? 2.0 : 1.0) + 0.03;
                    sat.process (sub, (float) std::min (0.9, amt), fp.revision == dyn::fet::RevH ? 0.1 : 0.03, 3.5);
                    break;
                }
                case mMu:  sat.process (sub, (float) std::min (0.6, 0.05 + grAvg / 30.0), 0.01); break;
                case mBus: sat.process (sub, v (ids::buSat) / 100.0f, 0.05, 3.5); break;
                default:   sat.process (sub, 0.0f, 0.0); break;
            }
            // la senal seca de la mezcla en paralelo, con el mismo retraso que la saturada
            juce::dsp::AudioBlock<float> dryBlock (dry.getArrayOfWritePointers(), (size_t) nCh, (size_t) n);
            sat.alignDry (dryBlock.getSubBlock ((size_t) pos, (size_t) len));
        }

        // Ganancia de salida y mezcla en paralelo
        double outDb = 0;
        switch (mode)
        {
            case mNivelador: outDb = v (ids::nvGain); break;
            case mFet:       outDb = v (ids::ffOut); break;
            case mMu:        outDb = v (ids::muOut); break;
            case mBus:       outDb = v (ids::buGain); break;
            default:         outDb = v (ids::cbGain); break;
        }
        const float target = (float) dyn::dbToGain (outDb);
        const float wetT = v (ids::mix) / 100.0f;
        if (lastMode == mode && outGain < 0) outGain = target;
        for (int c = 0; c < nCh; ++c)
        {
            float* x = buffer.getWritePointer (c);
            const float* d = dry.getReadPointer (c);
            float g = outGain < 0 ? target : outGain, w = wet < 0 ? wetT : wet;
            const float gs = (target - g) / (float) n, ws = (wetT - w) / (float) n;
            for (int i = 0; i < n; ++i) { g += gs; w += ws; x[i] = x[i] * g * w + d[i] * (1.0f - w); }
        }
        outGain = target; wet = wetT;
    }

    void pushScope (double in, double out, double gr)
    {
        frameIn = std::max (frameIn, (float) in); frameOut = std::max (frameOut, (float) out); frameGr = std::max (frameGr, (float) gr);
        if (++frameCount >= frameLen)
        {
            const int w = scopeWrite.load (std::memory_order_relaxed);
            scope[(size_t) w] = { frameIn, frameOut, frameGr };
            scopeWrite.store ((w + 1) % scopeFrames, std::memory_order_release);
            frameIn = frameOut = frameGr = 0; frameCount = 0;
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Axial Compressor"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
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
        resetPending = true;
    }

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<bool> resetPending { false };
    std::atomic<double> fs { 48000.0 };
    hs::OutputStage output;
    std::unique_ptr<hs::PresetManager> presets;
    std::array<ScopeFrame, scopeFrames> scope {};
    std::atomic<int> scopeWrite { 0 };
    std::atomic<float> currentGR { 0.0f };
    std::atomic<int> keyStatus { 0 };   // 0 propia, 1 escuchando a tiempo, 2 escuchando con retraso, 3 sin emisor, 4 enviando
    double grColour = 0.0;
    std::vector<float> grTrace = std::vector<float> (16384, 0.0f);
    std::vector<float> keyScratch = std::vector<float> (16384, 0.0f);
    int64_t timeline = 0, lastHostTime = INT64_MIN;

private:
    void handleAsyncUpdate() override { setLatencySamples (reportedLatency.load()); }

    dyn::cabina::Engine cabina;
    dyn::nivelador::Engine niv;
    dyn::fet::Engine fet;
    dyn::mu::Engine mu;
    dyn::bus::Engine bus;
    vintage::Saturation sat;
    std::array<dyn::Biquad, 2> scHp, scLp, tone;
    std::array<std::vector<float>, 2> delay;
    int maxLook = 1024, delayPos = 0;
    juce::AudioBuffer<float> dry;
    std::atomic<int> reportedLatency { 0 };
    int lastMode = -1;
    float outGain = -1.0f, wet = -1.0f;
    float frameIn = 0, frameOut = 0, frameGr = 0;
    int frameCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabinaProcessor)
};

// ============================================================================
//  Pantalla: forma de onda (entrada, salida y reduccion) + curva de
//  transferencia + medidor de reduccion
// ============================================================================
class DynamicsDisplay : public juce::Component, private juce::Timer
{
public:
    explicit DynamicsDisplay (CabinaProcessor& p) : proc (p), window (p.apvts.state)
    {
        setOpaque (true); planeImage = theme::plane(); startTimerHz (30);
        addAndMakeVisible (window);
    }
    void resized() override
    {
        auto area = getLocalBounds().toFloat().reduced (12, 10);
        area.removeFromLeft (juce::jmin (area.getHeight() * 0.92f, area.getWidth() * 0.27f) + 16.0f);
        area.removeFromRight (juce::jmin (area.getHeight(), area.getWidth() * 0.34f) + 16.0f);
        window.setBounds (juce::Rectangle<float> (area.getRight() - 30.0f - 168.0f, area.getY() - 1.0f, 168.0f, 18.0f).toNearestInt());
    }
    ~DynamicsDisplay() override { stopTimer(); }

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
            g.drawImage (planeImage, juce::Rectangle<float> (s * 1.4f, s).withCentre ({ r.getWidth() * 0.38f, r.getCentreY() }), juce::RectanglePlacement::centred);
            g.setOpacity (1.0f);
        }

        const auto accent = modeColour (proc.getMode());
        auto area = r.reduced (12, 10);
        // Turbina (beta): medidor de reduccion con forma de compresor axial, a la izquierda
        auto turbine = area.removeFromLeft (juce::jmin (area.getHeight() * 0.92f, area.getWidth() * 0.27f));
        area.removeFromLeft (16);
        auto curve = area.removeFromRight (juce::jmin (area.getHeight(), area.getWidth() * 0.34f));
        area.removeFromRight (16);
        paintWave (g, area, accent);
        paintCurve (g, curve, accent);
        paintTurbine (g, turbine);
    }

private:
    static float levelY (juce::Rectangle<float> a, double db)   // -60..0 dBFS de abajo arriba
    {
        return a.getBottom() - (float) juce::jlimit (0.0, 1.0, (db + 60.0) / 60.0) * a.getHeight();
    }

    void paintWave (juce::Graphics& g, juce::Rectangle<float> a, juce::Colour accent)
    {
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("ENTRADA · SALIDA · REDUCCIÓN"), a.removeFromTop (16), juce::Justification::centredLeft);
        a.removeFromTop (4);
        auto plot = a.withTrimmedRight (30);

        g.setFont (theme::font (9.5f, 600));
        for (int db = 0; db >= -60; db -= 12)
        {
            g.setColour (theme::paper.withAlpha (0.07f));
            g.drawHorizontalLine ((int) levelY (plot, db), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (juce::String (db), juce::Rectangle<float> (plot.getRight() + 3, levelY (plot, db) - 7, 28, 14), juce::Justification::centredLeft);
        }

        const int w = proc.scopeWrite.load (std::memory_order_acquire);
        const int count = juce::jmax (2, (int) plot.getWidth() / 2);
        juce::Path pin, pout, pgr;
        pin.startNewSubPath (plot.getRight(), plot.getBottom());
        pout.startNewSubPath (plot.getRight(), plot.getBottom());
        hs::forEachScopeColumn (proc.scope, w, window.seconds(), proc.fs.load(),
                                CabinaProcessor::frameLen, count,
            [&] (int i, float fin, float fout, float fgr)
            {
                const float x = plot.getRight() - (float) i * plot.getWidth() / (float) (count - 1);
                pin.lineTo (x, levelY (plot, dyn::gainToDb (fin)));
                pout.lineTo (x, levelY (plot, dyn::gainToDb (fout)));
                const float gy = plot.getY() + (float) juce::jlimit (0.0, 1.0, fgr / 24.0) * plot.getHeight() * 0.5f;
                if (i == 0) pgr.startNewSubPath (x, gy); else pgr.lineTo (x, gy);
            });
        pin.lineTo (plot.getX(), plot.getBottom()); pin.closeSubPath();
        pout.lineTo (plot.getX(), plot.getBottom()); pout.closeSubPath();
        g.setColour (accent.withAlpha (0.45f));
        g.fillPath (pout);
        g.setColour (theme::paper.withAlpha (0.10f));
        g.fillPath (pin);
        g.setColour (theme::paper.withAlpha (0.55f));
        g.strokePath (pin, juce::PathStrokeType (0.8f));
        g.setColour (theme::bandColour (0));
        g.strokePath (pgr, juce::PathStrokeType (2.0f));

        // Umbral
        const double thr = proc.thresholdDb();
        if (thr > -60 && thr < 0)
        {
            const float ty = levelY (plot, thr);
            const float dashes[] { 6.0f, 4.0f };
            g.setColour (theme::paper.withAlpha (0.7f));
            g.drawDashedLine ({ plot.getX(), ty, plot.getRight(), ty }, dashes, 2, 1.0f);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.drawText (T ("UMBRAL ") + heq::theme::num (thr, 1), juce::Rectangle<float> (plot.getX() + 6, ty - 15, 160, 14), juce::Justification::centredLeft);
        }
        g.setFont (theme::font (9.5f, 700, 0.1f));
        g.setColour (theme::bandColour (0));
        g.drawText (T ("REDUCCIÓN (0-24 dB)"), juce::Rectangle<float> (plot.getRight() - 170, plot.getY() + 2, 166, 14), juce::Justification::centredRight);
        g.setColour (theme::paper.withAlpha (0.7f));
        g.drawText (T ("— ENTRADA"), juce::Rectangle<float> (plot.getRight() - 170, plot.getY() + 16, 166, 14), juce::Justification::centredRight);
        g.setColour (accent);
        g.drawText (T ("■ SALIDA"), juce::Rectangle<float> (plot.getRight() - 170, plot.getY() + 30, 166, 14), juce::Justification::centredRight);
    }

    void paintCurve (juce::Graphics& g, juce::Rectangle<float> a, juce::Colour accent)
    {
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("CURVA"), a.removeFromTop (16), juce::Justification::centredLeft);
        a.removeFromTop (4);
        const float side = juce::jmin (a.getWidth(), a.getHeight());
        auto sq = a.withSizeKeepingCentre (side, side);
        g.setColour (theme::navyDeep.withAlpha (0.6f));
        g.fillRoundedRectangle (sq, 6.0f);
        auto px = [&] (double db) { return sq.getX() + (float) juce::jlimit (0.0, 1.0, (db + 60.0) / 60.0) * sq.getWidth(); };
        auto py = [&] (double db) { return sq.getBottom() - (float) juce::jlimit (0.0, 1.0, (db + 60.0) / 60.0) * sq.getHeight(); };
        g.setColour (theme::paper.withAlpha (0.08f));
        for (int db = -48; db < 0; db += 12) { g.drawVerticalLine ((int) px (db), sq.getY(), sq.getBottom()); g.drawHorizontalLine ((int) py (db), sq.getX(), sq.getRight()); }
        g.setColour (theme::paper.withAlpha (0.2f));
        g.drawLine (sq.getX(), sq.getBottom(), sq.getRight(), sq.getY());
        juce::Path p;
        for (int i = 0; i <= 120; ++i)
        {
            const double x = -60.0 + i * 0.5;
            const auto pt = juce::Point<float> (px (x), py (proc.staticOut (x)));
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        g.setColour (accent);
        g.strokePath (p, juce::PathStrokeType (2.2f));
        // Nivel actual
        const int N = CabinaProcessor::scopeFrames, w = proc.scopeWrite.load();
        const double lvl = dyn::gainToDb (proc.scope[(size_t) ((w - 1 + N) % N)].in);
        if (lvl > -60)
        {
            g.setColour (theme::paper);
            g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre ({ px (lvl), py (proc.staticOut (lvl)) }));
        }
    }

    // ------------------------------------------------------------------
    //  Turbina: el disco del ventilador gira mas rapido cuanto mas comprime.
    //  La lectura exacta la dan el arco con escala (0-24 dB) y la cifra.
    // ------------------------------------------------------------------
    void paintTurbine (juce::Graphics& g, juce::Rectangle<float> a)
    {
        using juce::Colour;
        const float twoPi = juce::MathConstants<float>::twoPi;
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("REDUCCIÓN"), a.removeFromTop (16), juce::Justification::centredLeft);
        auto readout = a.removeFromBottom (34);
        const float side = juce::jmin (a.getWidth(), a.getHeight());
        const auto c = a.withSizeKeepingCentre (side, side).getCentre();
        const float R = side * 0.5f - 4.0f;

        held = std::max (proc.currentGR.load(), held * 0.92f);
        const float grNorm = juce::jlimit (0.0f, 1.0f, held / 24.0f);

        // Escala y arco de reduccion (de 0 a 24 dB, en el sentido de las agujas)
        const float a0 = -juce::MathConstants<float>::pi * 0.75f, a1 = juce::MathConstants<float>::pi * 0.75f;
        auto pol = [&] (float rad, float ang) { return juce::Point<float> (c.x + std::sin (ang) * rad, c.y - std::cos (ang) * rad); };
        { juce::Path bg; bg.addCentredArc (c.x, c.y, R - 3, R - 3, 0.0f, a0, a1, true);
          g.setColour (theme::paper.withAlpha (0.12f)); g.strokePath (bg, juce::PathStrokeType (5.0f)); }
        { juce::Path val; val.addCentredArc (c.x, c.y, R - 3, R - 3, 0.0f, a0, a0 + grNorm * (a1 - a0), true);
          g.setColour (theme::bandColour (0)); g.strokePath (val, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt)); }
        g.setFont (theme::font (8.5f, 700));
        for (int k = 0; k <= 4; ++k)
        {
            const float ang = a0 + (a1 - a0) * k / 4.0f;
            g.setColour (theme::paper.withAlpha (0.6f));
            g.drawLine ({ pol (R - 9, ang), pol (R - 14, ang) }, 1.2f);
            g.drawText (juce::String (k * 6), juce::Rectangle<float> (18, 10).withCentre (pol (R - 22, ang)), juce::Justification::centred);
        }

        // Fondo del medidor (tapa el paisaje del fondo)
        g.setColour (theme::navyDeep.withAlpha (0.55f)); g.fillEllipse (juce::Rectangle<float> ((R - 6) * 2, (R - 6) * 2).withCentre (c));
        // Gondola y disco del ventilador
        const float nac = R - 30.0f, fan = nac - 5.0f, hub = fan * 0.30f;
        g.setColour (Colour (0xff0b1422)); g.fillEllipse (juce::Rectangle<float> (nac * 2, nac * 2).withCentre (c));
        g.setColour (theme::paper.withAlpha (0.35f)); g.drawEllipse (juce::Rectangle<float> (nac * 2, nac * 2).withCentre (c), 1.5f);

        // Velocidad: ralenti suave y mas rapido con la reduccion (limitada para que no "gire hacia atras" a 30 fps)
        const float speed = juce::jmin (3.8f, 0.35f + grNorm * 3.6f);
        spin = std::fmod (spin + speed / 30.0f, twoPi);

        // Aspas: 20 aspas en cimitarra, anchas en la punta, con canto de ataque claro y torsion sombreada
        const int blades = 20;
        const Colour bladeLight (0xffd9e1ec), bladeDark (0xff7d8ea6);
        for (int i = 0; i < blades; ++i)
        {
            const float base = spin + twoPi * i / blades;
            juce::Path p;
            // raiz estrecha junto al cubo; la punta se curva y se ensancha (forma de aspa de turbofan)
            const int steps = 10;
            for (int k = 0; k <= steps; ++k)   // canto de ataque, de la raiz a la punta
            {
                const float t = (float) k / steps, rad = hub + (fan - hub) * t;
                const float sweep = 0.10f + 0.32f * t * t;                 // se curva hacia delante
                const auto pt = pol (rad, base + sweep);
                if (k == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            for (int k = steps; k >= 0; --k)   // canto de salida, de la punta a la raiz
            {
                const float t = (float) k / steps, rad = hub + (fan - hub) * t;
                const float sweep = 0.10f + 0.32f * t * t - (0.09f + 0.20f * t);   // mas ancha hacia la punta: casi se tocan, como en un turbofan
                p.lineTo (pol (rad, base + sweep));
            }
            p.closeSubPath();
            const auto lead = pol (fan * 0.8f, base + 0.30f), trail = pol (fan * 0.8f, base + 0.12f);
            g.setGradientFill (juce::ColourGradient (bladeLight, lead.x, lead.y, bladeDark, trail.x, trail.y, false));
            g.fillPath (p);
            g.setColour (Colour (0xff0b1422).withAlpha (0.55f));
            g.strokePath (p, juce::PathStrokeType (0.8f));
        }

        // Cono (spinner) con la espiral blanca de los motores reales: deja ver bien el giro
        g.setColour (Colour (0xff1b2737)); g.fillEllipse (juce::Rectangle<float> (hub * 2, hub * 2).withCentre (c));
        {
            juce::Path sp;
            for (int k = 0; k <= 40; ++k)
            {
                const float t = (float) k / 40.0f;
                const auto pt = pol (hub * 0.92f * t, spin * 1.0f + t * 4.2f);
                if (k == 0) sp.startNewSubPath (pt); else sp.lineTo (pt);
            }
            g.setColour (theme::white.withAlpha (0.9f));
            g.strokePath (sp, juce::PathStrokeType (juce::jmax (1.5f, hub * 0.14f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (theme::paper.withAlpha (0.5f)); g.drawEllipse (juce::Rectangle<float> (hub * 2, hub * 2).withCentre (c), 1.0f);

        // Lectura exacta
        g.setColour (theme::bandColour (0));
        g.setFont (theme::font (17.0f, 700, 0.04f));
        g.drawText ((held > 0.05f ? "-" : "") + heq::theme::num (held, 1) + " dB", readout, juce::Justification::centred);
    }

    void timerCallback() override { repaint(); }

    float spin = 0.0f;
    CabinaProcessor& proc;
    hs::ScopeWindowSelector window;
    juce::Image planeImage;
    float held = 0.0f;
};

// ============================================================================
//  Paneles de mandos de cada modo
// ============================================================================
namespace panels
{
using vintage::ModePanel;

class CabinaPanel : public ModePanel
{
public:
    explicit CabinaPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        const auto c = modeColour (mCabina);
        style = combo (ids::cbStyle, T ("ESTILO"), T ("Limpio, clásico (realimentación), opto, vocal, bus, punch o bombeo"));
        style->box->setItems ({ "Limpio", T ("Clásico"), "Opto", "Vocal", "Bus", "Punch", "Bombeo" });
        thr = knob (ids::cbThr, T ("UMBRAL"), c, T ("Nivel a partir del que comprime"));
        ratio = knob (ids::cbRatio, "RATIO", c, T ("Cuánto comprime lo que pasa del umbral"));
        knee = knob (ids::cbKnee, T ("RODILLA"), c, T ("Transición suave alrededor del umbral"));
        att = knob (ids::cbAtt, T ("ATAQUE"), c, T ("Lo que tarda en empezar a comprimir"));
        rel = knob (ids::cbRel, "RELEASE", c, T ("Lo que tarda en soltar"));
        autoRel = toggle (ids::cbAuto, "AUTO", c, T ("Release automático: rápido tras golpes sueltos, lento si la compresión se mantiene"));
        hold = knob (ids::cbHold, "HOLD", c, T ("Mantiene la reducción antes de soltar"));
        range = knob (ids::cbRange, "RANGO", c, T ("Reducción máxima permitida"));
        look = knob (ids::cbLook, "LOOKAHEAD", c, T ("Ve venir los picos (añade latencia)"));
        hpf = knob (ids::cbHpf, T ("SC GRAVES"), theme::neutral(), T ("Filtro de graves del detector: el bombo deja de disparar la compresión"));
        lpf = knob (ids::cbLpf, T ("SC AGUDOS"), theme::neutral(), T ("Filtro de agudos del detector"));
        gain = knob (ids::cbGain, T ("GANANCIA"), theme::neutral(), T ("Ganancia de salida"));
        mix = knob (ids::mix, T ("MEZCLA"), theme::neutral(), T ("Compresión en paralelo: mezcla con la señal original"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("COMPRESIÓN"), modeColour (mCabina));
        ui::paintGroup (g, g2, T ("TIEMPOS"), modeColour (mCabina));
        ui::paintGroup (g, g3, T ("DETECTOR Y SALIDA"));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const int gap = 12;
        const float t = (float) p.getWidth() - 2 * gap;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.36f)); p.removeFromLeft (gap);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.36f)); p.removeFromLeft (gap);
        g3 = p;
        auto in = [] (juce::Rectangle<int> r) { return r.reduced (10, 14).withTrimmedTop (4); };
        { auto r = in (g1); place (r.removeFromTop (48).withSizeKeepingCentre (juce::jmin (r.getWidth(), 220), 48), style); r.removeFromTop (6);
          const int w = r.getWidth() / 3; place (r.removeFromLeft (w), thr); place (r.removeFromLeft (w), ratio); place (r, knee); }
        { auto r = in (g2); auto top = r.removeFromTop (r.getHeight() / 2); const int w = top.getWidth() / 3;
          place (top.removeFromLeft (w), att); place (top.removeFromLeft (w), rel); autoRel->button.setBounds (top.withSizeKeepingCentre (juce::jmin (top.getWidth(), 86), 26));
          const int w2 = r.getWidth() / 3; place (r.removeFromLeft (w2), hold); place (r.removeFromLeft (w2), range); place (r, look); }
        { auto r = in (g3); auto top = r.removeFromTop (r.getHeight() / 2); const int w = top.getWidth() / 2;
          place (top.removeFromLeft (w), hpf); place (top, lpf); place (r.removeFromLeft (w), gain); place (r, mix); }
    }
private:
    Combo* style {}; Knob* thr {}, * ratio {}, * knee {}, * att {}, * rel {}, * hold {}, * range {}, * look {}, * hpf {}, * lpf {}, * gain {}, * mix {};
    Toggle* autoRel {};
    juce::Rectangle<int> g1, g2, g3;
};

class NiveladorPanel : public ModePanel
{
public:
    explicit NiveladorPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        const auto c = modeColour (mNivelador);
        model = combo (ids::nvModel, "MODELO", T ("LA-2: el más lento y cálido. Gray: el clásico. Silver: el más rápido y directo"));
        model->box->setItems ({ "LA-2", "LA-2A Gray", "LA-2A Silver" });
        peak = knob (ids::nvPeak, T ("REDUCCIÓN DE PICOS"), c, T ("Cuánto comprime. Ataque y release los decide la célula óptica según la música"));
        gain = knob (ids::nvGain, T ("GANANCIA"), c, T ("Ganancia de salida"));
        emph = knob (ids::nvEmph, T ("ÉNFASIS"), c, T ("Hace el detector menos sensible a los agudos (sibilantes, platos)"));
        limit = toggle (ids::nvLimit, "LIMITAR", c, T ("Compresión (3:1) o limitación"));
        mix = knob (ids::mix, T ("MEZCLA"), theme::neutral(), T ("Compresión en paralelo"));
        styleKnobs ("optico");   // mandos como los de la maquina original
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("CÉLULA ÓPTICA"), modeColour (mNivelador));
        ui::paintGroup (g, g2, T ("SALIDA"));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        g1 = p.removeFromLeft (juce::roundToInt (p.getWidth() * 0.66f)); p.removeFromLeft (12); g2 = p;
        auto r = g1.reduced (10, 14).withTrimmedTop (4);
        auto left = r.removeFromLeft (r.getWidth() / 3);
        place (left.removeFromTop (48), model); left.removeFromTop (14);
        limit->button.setBounds (left.removeFromTop (28).withSizeKeepingCentre (juce::jmin (left.getWidth(), 120), 26));
        const int w = r.getWidth() / 2;
        place (r.removeFromLeft (w).withTrimmedTop (10), peak); place (r.withTrimmedTop (10), emph);
        auto o = g2.reduced (10, 14).withTrimmedTop (14); const int w2 = o.getWidth() / 2;
        place (o.removeFromLeft (w2), gain); place (o, mix);
    }
private:
    Combo* model {}; Knob* peak {}, * gain {}, * emph {}, * mix {}; Toggle* limit {};
    juce::Rectangle<int> g1, g2;
};

class FetPanel : public ModePanel
{
public:
    explicit FetPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        const auto c = modeColour (mFet);
        rev = combo (ids::ffRev, T ("REVISIÓN"), T ("Rev A: agresivo, más distorsión. Rev E: el clásico. Rev F: el más limpio. Rev H: más mordida"));
        rev->box->setItems ({ "Rev A (Bluestripe)", "Rev E (Blackface LN)", "Rev F", "Rev H (Silverface)" });
        ratio = combo (ids::ffRatio, "RATIO", T ("4, 8, 12, 20:1 o todos los botones a la vez"));
        ratio->box->setItems ({ "4:1", "8:1", "12:1", "20:1", "Todos" });
        in = knob (ids::ffIn, T ("ENTRADA"), c, T ("El umbral es fijo: cuanto más entra, más comprime"));
        out = knob (ids::ffOut, T ("SALIDA"), c, T ("Ganancia de salida"));
        att = knob (ids::ffAtt, T ("ATAQUE"), c, T ("1 = lento (800 µs), 7 = rapidísimo (20 µs)"));
        rel = knob (ids::ffRel, "RELEASE", c, T ("1 = lento (1,1 s), 7 = rápido (50 ms)"));
        mix = knob (ids::mix, T ("MEZCLA"), theme::neutral(), T ("Compresión en paralelo"));
        styleKnobs ("fet");   // mandos como los de la maquina original
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("CIRCUITO"), modeColour (mFet));
        ui::paintGroup (g, g2, T ("NIVELES Y TIEMPOS"), modeColour (mFet));
        ui::paintGroup (g, g3, T ("PARALELO"));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.26f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.58f)); p.removeFromLeft (12); g3 = p;
        auto r = g1.reduced (10, 14).withTrimmedTop (4);
        place (r.removeFromTop (48), rev); r.removeFromTop (20); place (r.removeFromTop (48), ratio);
        auto k = g2.reduced (10, 14).withTrimmedTop (20); const int w = k.getWidth() / 4;
        place (k.removeFromLeft (w), in); place (k.removeFromLeft (w), att); place (k.removeFromLeft (w), rel); place (k, out);
        place (g3.reduced (10, 14).withTrimmedTop (20), mix);
    }
private:
    Combo* rev {}, * ratio {}; Knob* in {}, * out {}, * att {}, * rel {}, * mix {};
    juce::Rectangle<int> g1, g2, g3;
};

class MuPanel : public ModePanel
{
public:
    explicit MuPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        const auto c = modeColour (mMu);
        tc = knob (ids::muTc, T ("CONSTANTE DE TIEMPO"), c,
                   T ("1 Punch · 2 Pulso · 3 Voz · 4 Pegamento · 5 Auto lento · 6 Auto profundo · 7 Constante Hankins (ataque lento que respeta el golpe)"));
        thr = knob (ids::muThr, T ("UMBRAL"), c, T ("De 0 a 10: cuanto más alto, antes comprime"));
        in = knob (ids::muIn, T ("ENTRADA"), c, T ("Más entrada: más compresión y más color de válvula"));
        trans = knob (ids::muTrans, T ("TRANSITORIOS"), c, T ("Deja pasar los primeros milisegundos de cada golpe antes de comprimir"));
        out = knob (ids::muOut, T ("SALIDA"), theme::neutral(), T ("Ganancia de salida"));
        mix = knob (ids::mix, T ("MEZCLA"), theme::neutral(), T ("Compresión en paralelo"));
        ms = toggle (ids::muMs, T ("LAT / VERT (M/S)"), c, T ("Comprime por separado el centro y los lados, como el modo lateral/vertical del original"));
        tc->slider.textFromValueFunction = [] (double x)
        {
            const char* n[] { "1 Punch", "2 Pulso", "3 Voz", "4 Pegamento", "5 Auto lento", "6 Auto profundo", "7 Hankins" };
            return juce::String (n[juce::jlimit (0, 6, juce::roundToInt (x) - 1)]);
        };
        tc->slider.updateText();
        styleKnobs ("mustang");   // mandos como los de la maquina original
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("VARIABLE-MU"), modeColour (mMu));
        ui::paintGroup (g, g2, T ("SALIDA"));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        g1 = p.removeFromLeft (juce::roundToInt (p.getWidth() * 0.68f)); p.removeFromLeft (12); g2 = p;
        auto r = g1.reduced (10, 14).withTrimmedTop (4);
        ms->button.setBounds (r.removeFromBottom (28).withSizeKeepingCentre (juce::jmin (r.getWidth(), 180), 26));
        const int w = r.getWidth() / 4;
        place (r.removeFromLeft (w), tc); place (r.removeFromLeft (w), thr); place (r.removeFromLeft (w), in); place (r, trans);
        auto o = g2.reduced (10, 14).withTrimmedTop (20); const int w2 = o.getWidth() / 2;
        place (o.removeFromLeft (w2), out); place (o, mix);
    }
private:
    Knob* tc {}, * thr {}, * in {}, * trans {}, * out {}, * mix {}; Toggle* ms {};
    juce::Rectangle<int> g1, g2;
};

class BusPanel : public ModePanel
{
public:
    explicit BusPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        const auto c = modeColour (mBus);
        thr = knob (ids::buThr, T ("UMBRAL"), c, T ("Nivel a partir del que comprime"));
        ratio = combo (ids::buRatio, "RATIO", T ("2:1 para mezcla, 4:1 para buses, 10:1 para aplastar"));
        ratio->box->setItems ({ "2:1", "4:1", "10:1" });
        att = combo (ids::buAtt, T ("ATAQUE"), T ("30 ms deja pasar el golpe; 0,1 ms lo controla"));
        att->box->setItems ({ "0,1 ms", "0,3 ms", "1 ms", "3 ms", "10 ms", "30 ms" });
        rel = combo (ids::buRel, "RELEASE", T ("Auto: rápido tras golpes, lento cuando la compresión se mantiene"));
        rel->box->setItems ({ "0,1 s", "0,3 s", "0,6 s", "1,2 s", "Auto" });
        hpf = combo (ids::buHpf, T ("FILTRO SC"), T ("El bombo deja de disparar la compresión"));
        hpf->box->setItems ({ "Apagado", "60 Hz", "90 Hz", "150 Hz" });
        gain = knob (ids::buGain, T ("GANANCIA"), theme::neutral(), T ("Ganancia de salida"));
        sat = knob (ids::buSat, T ("SATURACIÓN VCA"), c, T ("Color del VCA y de los amplificadores de la consola"));
        mix = knob (ids::mix, T ("MEZCLA"), theme::neutral(), T ("Compresión en paralelo"));
        styleKnobs ("formacion");   // mandos como los de la maquina original
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("COMPRESOR DE BUS"), modeColour (mBus));
        ui::paintGroup (g, g2, T ("COLOR Y SALIDA"));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        g1 = p.removeFromLeft (juce::roundToInt (p.getWidth() * 0.6f)); p.removeFromLeft (12); g2 = p;
        auto r = g1.reduced (10, 14).withTrimmedTop (4);
        auto left = r.removeFromLeft (r.getWidth() / 3);
        place (left, thr);
        auto grid = r; const int w = grid.getWidth() / 2; auto top = grid.removeFromTop (grid.getHeight() / 2);
        place (top.removeFromLeft (w).withTrimmedTop (16), ratio); place (top.withTrimmedTop (16), hpf);
        place (grid.removeFromLeft (w).withTrimmedTop (16), att); place (grid.withTrimmedTop (16), rel);
        auto o = g2.reduced (10, 14).withTrimmedTop (20); const int w2 = o.getWidth() / 3;
        place (o.removeFromLeft (w2), sat); place (o.removeFromLeft (w2), gain); place (o, mix);
    }
private:
    Knob* thr {}, * gain {}, * sat {}, * mix {}; Combo* ratio {}, * att {}, * rel {}, * hpf {};
    juce::Rectangle<int> g1, g2;
};
} // namespace panels

// ============================================================================
class CabinaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CabinaEditor (CabinaProcessor& p) : AudioProcessorEditor (&p), proc (p), display (p)
    {
        setLookAndFeel (&lnf);
        presetBar = std::make_unique<hs::PresetBar> (p.apvts, *p.presets, p.output, *this);
        presetBar->setQualityVisible (true);
        presetBar->setLiveVisible (true);
        addAndMakeVisible (*presetBar);
        addAndMakeVisible (display);

        const char* tips[] { "Compresor moderno con estilos, forma de onda y lookahead",
                             "Óptico: LA-2, LA-2A Gray y LA-2A Silver",
                             "FET con revisiones: Rev A, E, F y H",
                             "Variable-mu lento con siete constantes de tiempo y control de transitorios",
                             "Compresor de bus VCA con saturación" };
        for (int m = 0; m < numModes; ++m)
        {
            auto* b = tabs.add (new juce::ToggleButton (kModeNames[m]));
            b->setRadioGroupId (4545);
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

        keyBox.addItemList ({ T ("Propia"), T ("Envía a 1"), T ("Envía a 2"), T ("Envía a 3"), T ("Envía a 4"),
                              "Escucha 1", "Escucha 2", "Escucha 3", "Escucha 4" }, 1);
        keyBox.setTooltip (T ("Comprimir con lo que suena en otra pista sin rutear sidechain: en esa pista pon Cabina en \"Envía a 1\" (aunque no comprima) y aquí \"Escucha 1\""));
        keyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ids::link, keyBox);
        addAndMakeVisible (keyBox);

        setResizable (true, true);
        setResizeLimits (1060, 720, 1800, 1200);
        setSize (1140, 780);
        showMode (p.getMode());
        sendLookAndFeelChange();
        startTimerHz (10);
    }

    ~CabinaEditor() override { stopTimer(); setLookAndFeel (nullptr); }
    juce::ComboBox keyBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt;
    juce::Rectangle<int> keyArea;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg());
        ui::paintHeader (g, header, "Axial Compressor");
        g.setColour (theme::fg().withAlpha (0.75f));
        g.setFont (theme::font (10.0f, 700, 0.28f));
        g.drawText (T ("MODO"), modeRow.withWidth (70).withTrimmedLeft (16), juce::Justification::centredLeft);
        {
            const char* st[] { "CLAVE", "CLAVE · RECIBIENDO", "CLAVE · CON RETRASO", "CLAVE · NADIE ENVÍA", "CLAVE · ENVIANDO" };
            const int k = juce::jlimit (0, 4, proc.keyStatus.load());
            g.setColour (k == 3 ? theme::bandColour (0) : k == 2 ? theme::bandColour (1) : theme::fg().withAlpha (0.7f));
            g.setFont (theme::font (10.0f, 700, 0.14f));
            g.drawText (T (st[k]), keyArea.withTrimmedRight (8), juce::Justification::centredRight);
        }
        const char* desc[] { "Moderno · estilos y lookahead", "Óptico · LA-2 / Gray / Silver", "FET · revisiones A / E / F / H",
                             "Variable-mu · 7 constantes", "Bus VCA · saturación" };
        g.setFont (theme::font (10.5f, 600, 0.12f));
        g.drawText (T (desc[juce::jlimit (0, 4, shownMode)]), header.reduced (20, 0).withTrimmedRight (250).withTrimmedBottom (8), juce::Justification::centredRight);
        {
            // Panel con el tono de la maquina de cada modo: LA-2A (opto), 1176 (FET), Fairchild (mu), bus SSL
            using M = theme::Machine;
            const M m[] { M::None, M::Opto, M::Fet, M::Vari, M::SslBus };
            theme::paintMachinePanel (g, panelArea.withTrimmedTop (5), m[juce::jlimit (0, 4, shownMode)]);
        }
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
        modeRow = a.removeFromTop (36);
        {
            auto r = modeRow.reduced (16, 5).withTrimmedLeft (54);
            keyBox.setBounds (r.removeFromRight (150));
            keyArea = r.removeFromRight (170);
            for (int i = 0; i < tabs.size(); ++i) { tabs[i]->setBounds (r.removeFromLeft (i == 2 ? 170 : 130)); r.removeFromLeft (8); }
        }
        presetBar->setBounds (a.removeFromTop (40));
        panelArea = a.removeFromBottom (290);
        display.setBounds (a);
        if (panel != nullptr) panel->setBounds (panelArea.reduced (14, 0).withTrimmedTop (12).withTrimmedBottom (26));
    }

private:
    void showMode (int m)
    {
        for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState (i == m, juce::dontSendNotification);
        if (m == shownMode) return;
        shownMode = m;
        auto& s = proc.apvts;
        switch (m)
        {
            case mNivelador: panel = std::make_unique<panels::NiveladorPanel> (s); break;
            case mFet:       panel = std::make_unique<panels::FetPanel> (s); break;
            case mMu:        panel = std::make_unique<panels::MuPanel> (s); break;
            case mBus:       panel = std::make_unique<panels::BusPanel> (s); break;
            default:         panel = std::make_unique<panels::CabinaPanel> (s); break;
        }
        addAndMakeVisible (*panel);
        panel->sendLookAndFeelChange();
        resized();
        repaint();
    }

    void timerCallback() override { if (proc.getMode() != shownMode) showMode (proc.getMode()); repaint (keyArea); }

    CabinaProcessor& proc;
    theme::LookAndFeel lnf;
    std::unique_ptr<hs::PresetBar> presetBar;
    juce::OwnedArray<juce::ToggleButton> tabs;
    DynamicsDisplay display;
    std::unique_ptr<juce::Component> panel;
    int shownMode = -1;
    juce::Rectangle<int> header, modeRow, panelArea;
};

juce::AudioProcessorEditor* CabinaProcessor::createEditor() { return new CabinaEditor (*this); }

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CabinaProcessor(); }
#endif
