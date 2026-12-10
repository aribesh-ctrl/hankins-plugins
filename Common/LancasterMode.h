#pragma once

// ============================================================================
//  Modo Lancaster de Vuelo EQ: EQ de consola britanica en la linea de los
//  modulos Neve 1073, 1084 y 1081, con selector de modelo.
//
//  Frecuencias de los modelos (Vintage King, AMS Neve, Sound On Sound):
//   1073: filtro de graves 50/80/160/300 Hz; graves 35/60/110/220 Hz;
//         medios 0,36/0,7/1,6/3,2/4,8/7,2 kHz; agudos fijos en 12 kHz.
//   1084: filtro de graves 45/70/160/360 Hz; filtro de agudos 6-18 kHz;
//         medios con Hi-Q; agudos 10/12/16 kHz.
//   1081: filtros de graves 27-270 Hz y de agudos 3,9-18 kHz; graves
//         33-330 Hz (estanteria o campana); dos bandas de medios de 10
//         frecuencias con Hi-Q; agudos 3,3-15 kHz (estanteria o campana).
//  Filtros de 18 dB/oct. Ganancias de +-16 dB en estanterias (1073/1084) y
//  +-18 dB en campanas y en el 1081.
//  Saturacion "clase A": mas armonicos impares que la valvula de Pulso.
// ============================================================================

#include "VintageEQ.h"
#include "HSCommon.h"

namespace vintage::lancaster
{
enum Model { m1073 = 0, m1084, m1081 };

struct Tables
{
    std::vector<double> hpf, lpf, low, lowMid, mid, high;
};

inline const Tables& tables (int model)
{
    static const Tables t1073 { { 50, 80, 160, 300 }, {}, { 35, 60, 110, 220 }, {},
                                { 360, 700, 1600, 3200, 4800, 7200 }, { 12000 } };
    static const Tables t1084 { { 45, 70, 160, 360 }, { 6000, 8000, 10000, 14000, 18000 }, { 35, 60, 110, 220 }, {},
                                { 360, 700, 1600, 3200, 4800, 7200 }, { 10000, 12000, 16000 } };
    static const Tables t1081 { { 27, 47, 82, 150, 270 }, { 3900, 5600, 8200, 12000, 18000 }, { 33, 56, 100, 180, 330 },
                                { 220, 270, 330, 390, 470, 560, 680, 820, 1000, 1200 },
                                { 1500, 1800, 2200, 2700, 3300, 3900, 4700, 5600, 6800, 8200 }, { 3300, 4700, 6800, 10000, 15000 } };
    return model == m1084 ? t1084 : (model == m1081 ? t1081 : t1073);
}

// Agudos del 1073: el original los tiene fijos en 12 kHz; aqui se pueden elegir
// 8, 10, 12 o 16 kHz (como en las versiones con selector y los 1073 modificados).
inline const std::vector<double>& high1073() { static const std::vector<double> v { 8000, 10000, 12000, 16000 }; return v; }

namespace ids
{
    static const juce::String model { "la_model" }, hpf { "la_hpf" }, lpf { "la_lpf" },
                              loF { "la_lo_freq" }, loG { "la_lo_gain" }, loPeak { "la_lo_peak" },
                              lmF { "la_lm_freq" }, lmG { "la_lm_gain" }, lmHiQ { "la_lm_hiq" },
                              midF { "la_mid_freq" }, midG { "la_mid_gain" }, midHiQ { "la_mid_hiq" },
                              hiF { "la_hi_freq" }, hi73 { "la_hi73_freq" }, hiG { "la_hi_gain" }, hiPeak { "la_hi_peak" },
                              drive { "la_drive" }, output { "la_output" };
}

inline void addParams (juce::AudioProcessorValueTreeState::ParameterLayout& l)
{
    using namespace juce;
    auto group = std::make_unique<AudioProcessorParameterGroup> ("lancaster", T ("Lancaster"), "|");
    auto idx = [&] (const String& id, const char* name, int max, int def)
    {
        group->addChild (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, T (name), 0, max, def));
    };
    auto gain = [&] (const String& id, const char* name)
    {
        group->addChild (std::make_unique<::hs::SmartFloat> (ParameterID { id, 1 }, T (name), NormalisableRange<float> (-18.0f, 18.0f, 0.01f), 0.0f,
                 AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + heq::theme::num (v, 1) + " dB"; })));
    };
    auto flag = [&] (const String& id, const char* name) { group->addChild (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, T (name), false)); };

    group->addChild (std::make_unique<AudioParameterChoice> (ParameterID { ids::model, 1 }, T ("Lancaster: modelo"), StringArray { "1073", "1084", "1081" }, 0));
    idx (ids::hpf, "Lancaster: filtro de graves", 5, 0);
    idx (ids::lpf, "Lancaster: filtro de agudos", 5, 0);
    idx (ids::loF, "Lancaster: graves, frecuencia", 4, 1);
    gain (ids::loG, "Lancaster: graves, ganancia");
    flag (ids::loPeak, "Lancaster: graves en campana");
    idx (ids::lmF, "Lancaster: medios graves, frecuencia", 9, 3);
    gain (ids::lmG, "Lancaster: medios graves, ganancia");
    flag (ids::lmHiQ, "Lancaster: medios graves, Hi-Q");
    idx (ids::midF, "Lancaster: medios, frecuencia", 9, 2);
    gain (ids::midG, "Lancaster: medios, ganancia");
    flag (ids::midHiQ, "Lancaster: medios, Hi-Q");
    idx (ids::hiF, "Lancaster: agudos, frecuencia", 4, 0);
    idx (ids::hi73, "Lancaster: agudos del 1073, frecuencia", 3, 2);   // 12 kHz, como el original
    gain (ids::hiG, "Lancaster: agudos, ganancia");
    flag (ids::hiPeak, "Lancaster: agudos en campana");
    group->addChild (std::make_unique<::hs::SmartFloat> (ParameterID { ids::drive, 1 }, T ("Lancaster: saturación"), NormalisableRange<float> (0, 100, 0.1f), 0.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));
    group->addChild (std::make_unique<::hs::SmartFloat> (ParameterID { ids::output, 1 }, T ("Lancaster: salida"), NormalisableRange<float> (-18, 12, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    l.add (std::move (group));
}

inline int model (const juce::AudioProcessorValueTreeState& s) { return juce::jlimit (0, 2, juce::roundToInt (s.getRawParameterValue (ids::model)->load())); }

inline Sections design (const juce::AudioProcessorValueTreeState& s, double fs)
{
    using namespace heq;
    const int m = model (s);
    const auto& t = tables (m);
    auto f = [&] (const juce::String& id) { return (double) s.getRawParameterValue (id)->load(); };
    auto on = [&] (const juce::String& id) { return s.getRawParameterValue (id)->load() > 0.5f; };
    auto pick = [&] (const std::vector<double>& tbl, const juce::String& id)
    {
        return tbl[(size_t) juce::jlimit (0, (int) tbl.size() - 1, juce::roundToInt (s.getRawParameterValue (id)->load()))];
    };
    const double shelfMax = m == m1081 ? 18.0 : 16.0;
    Sections c {};

    // Filtros de 18 dB/oct: primer orden + segundo orden con Q 1 (Butterworth de 3.er orden)
    if (const int h = juce::roundToInt (f (ids::hpf)); h > 0)
    {
        const double w = omega (t.hpf[(size_t) juce::jmin (h, (int) t.hpf.size()) - 1], fs);
        c[0] = firstOrderHP (w);
        c[1] = designHighPass (w, 1.0);
    }
    if (const int lp = juce::roundToInt (f (ids::lpf)); lp > 0 && ! t.lpf.empty())
    {
        const double w = omega (t.lpf[(size_t) juce::jmin (lp, (int) t.lpf.size()) - 1], fs);
        c[2] = firstOrderLP (w);
        c[3] = designLowPass (w, 1.0);
    }

    // Graves
    {
        const double g = juce::jlimit (-shelfMax, shelfMax, f (ids::loG));
        const double w = omega (pick (t.low, ids::loF), fs);
        c[4] = (m == m1081 && on (ids::loPeak)) ? designBell (w, 0.9, g) : designLowShelf (w, 0.8, g);
    }
    // Medios graves (solo 1081)
    if (m == m1081)
        c[5] = designBell (omega (pick (t.lowMid, ids::lmF), fs), on (ids::lmHiQ) ? 2.5 : 0.9, f (ids::lmG));
    // Medios (1073/1084) o medios agudos (1081)
    {
        double q = m == m1081 ? 0.9 : 1.2;
        if (m != m1073 && on (ids::midHiQ)) q = m == m1081 ? 2.5 : 2.8;
        c[6] = designBell (omega (pick (t.mid, ids::midF), fs), q, f (ids::midG));
    }
    // Agudos. El de 12 kHz del 1073 es muy ancho y se nota bastante por debajo.
    {
        const double g = juce::jlimit (-shelfMax, shelfMax, f (ids::hiG));
        const double w = omega (m == m1073 ? pick (high1073(), ids::hi73) : pick (t.high, ids::hiF), fs);
        if (m == m1081 && on (ids::hiPeak)) c[7] = designBell (w, 0.9, g);
        else c[7] = designHighShelf (w, m == m1073 ? 0.4 : 0.6, g);
    }
    return c;
}

inline float saturation (const juce::AudioProcessorValueTreeState& s) { return s.getRawParameterValue (ids::drive)->load() / 100.0f; }
inline double saturationBias() { return 0.06; }   // clase A / transformador: mas impares
inline float outputDb (const juce::AudioProcessorValueTreeState& s) { return s.getRawParameterValue (ids::output)->load(); }

inline std::vector<CurvePart> parts()
{
    return { { { 4 }, theme::bandColour (0), T ("GRAVES") },
             { { 0, 1, 2, 3 }, theme::paper.withAlpha (0.8f), T ("FILTROS") },
             { { 5, 6 }, theme::bandColour (2), T ("MEDIOS") },
             { { 7 }, theme::bandColour (5), T ("AGUDOS") } };
}

// ---------------------------------------------------------------------------
//  Presets. Base: ajustes publicados por Vintage King para el 1073 (bombo,
//  caja con 220 Hz de cuerpo, acustica con filtro en 80 Hz y recorte en
//  110/220 Hz, mas agudos para aire), MusicRadar (caja con filtro en 50 Hz)
//  y usos habituales: 1073 en overheads y bajo con "nariz" en medios.
// ---------------------------------------------------------------------------
struct LV
{
    int model = m1073, hpf = 0, lpf = 0;
    double loF = 60, loG = 0; bool loPeak = false;
    double lmF = 390, lmG = 0; bool lmHiQ = false;
    double midF = 1600, midG = 0; bool midHiQ = false;
    double hiF = 12000, hiG = 0; bool hiPeak = false;
    double drive = 0;
};

inline std::vector<hs::Preset> presets (const juce::String& modeId, float modeValue)
{
    auto P = [&] (const char* cat, const char* name, auto fill)
    {
        LV v; fill (v);
        const auto& t = tables (v.model);
        auto ix = [] (const std::vector<double>& tbl, double f) { return tbl.empty() ? 0.0f : (float) nearestIndex (tbl, f); };
        return hs::Preset { T (cat), T (name), {
            { modeId, modeValue }, { ids::model, (float) v.model }, { ids::hpf, (float) v.hpf }, { ids::lpf, (float) v.lpf },
            { ids::loF, ix (t.low, v.loF) }, { ids::loG, (float) v.loG }, { ids::loPeak, v.loPeak ? 1.0f : 0.0f },
            { ids::lmF, ix (t.lowMid, v.lmF) }, { ids::lmG, (float) v.lmG }, { ids::lmHiQ, v.lmHiQ ? 1.0f : 0.0f },
            { ids::midF, ix (t.mid, v.midF) }, { ids::midG, (float) v.midG }, { ids::midHiQ, v.midHiQ ? 1.0f : 0.0f },
            { ids::hiF, ix (t.high, v.hiF) }, { ids::hi73, ix (high1073(), v.model == m1073 ? v.hiF : 12000.0) }, { ids::hiG, (float) v.hiG }, { ids::hiPeak, v.hiPeak ? 1.0f : 0.0f },
            { ids::drive, (float) v.drive } }, T ("Lancaster") };
    };
    // hpf/lpf: 0 = apagado, 1.. = posicion en la tabla del modelo
    return {
        // Por instrumento: 3-4 puntos de partida. Base: ajustes publicados para el 1073 (Vintage King,
        // MusicRadar, Sound On Sound) y frecuencias de referencia de las guias de mezcla
        // (filtro de voz 80-160 Hz, barro en 360 Hz, presencia en 3,2-4,8 kHz, aire en 12-16 kHz).
        P ("Instrumento/Voz", "Presencia 1073",           [] (LV& p) { p.hpf = 2; p.midF = 3200; p.midG = 3; p.hiG = 2; }),
        P ("Instrumento/Voz", "Cálida y gruesa",          [] (LV& p) { p.hpf = 2; p.loF = 220; p.loG = 2; p.midF = 4800; p.midG = 1.5; p.drive = 30; }),
        P ("Instrumento/Voz", "Aire 1084",                [] (LV& p) { p.model = m1084; p.hpf = 2; p.midF = 3200; p.midG = 2; p.hiF = 16000; p.hiG = 4; }),
        P ("Instrumento/Voz", "Sin barro ni nasalidad",   [] (LV& p) { p.model = m1081; p.hpf = 3; p.lmF = 470; p.lmG = -3; p.midF = 1000; p.midG = -2; p.midHiQ = true; p.hiF = 10000; p.hiG = 2; }),
        P ("Instrumento/Coros", "Fondo ligero",           [] (LV& p) { p.hpf = 3; p.midF = 360; p.midG = -3; p.hiF = 12000; p.hiG = 3; }),
        P ("Instrumento/Coros", "Pared de voces",         [] (LV& p) { p.hpf = 2; p.midF = 700; p.midG = -2; p.hiF = 16000; p.hiG = 4; p.drive = 15; }),
        P ("Instrumento/Coros", "Detrás de la voz",       [] (LV& p) { p.hpf = 3; p.midF = 3200; p.midG = -2; p.hiF = 10000; p.hiG = 1; }),
        P ("Instrumento/Bombo", "Pegada clásica",         [] (LV& p) { p.loF = 60; p.loG = 4; p.midF = 360; p.midG = -4; p.hiG = 2; }),
        P ("Instrumento/Bombo", "Clic 1081",              [] (LV& p) { p.model = m1081; p.loF = 56; p.loG = 4; p.loPeak = true; p.lmF = 390; p.lmG = -5; p.midF = 3300; p.midG = 4; p.midHiQ = true; }),
        P ("Instrumento/Bombo", "Redondo",                [] (LV& p) { p.loF = 60; p.loG = 3; p.midF = 360; p.midG = -3; p.hiF = 8000; p.hiG = -2; p.drive = 20; }),
        P ("Instrumento/Caja", "Cuerpo y chasquido",      [] (LV& p) { p.hpf = 1; p.loF = 220; p.loG = 3; p.midF = 4800; p.midG = 3; }),
        P ("Instrumento/Caja", "Menos caja (cartón)",     [] (LV& p) { p.hpf = 2; p.midF = 700; p.midG = -3; p.hiF = 12000; p.hiG = 2; }),
        P ("Instrumento/Caja", "Gorda con consola",       [] (LV& p) { p.hpf = 1; p.loF = 220; p.loG = 4; p.midF = 1600; p.midG = 2; p.drive = 40; }),
        P ("Instrumento/Toms", "Redondos",                [] (LV& p) { p.model = m1081; p.hpf = 1; p.loF = 100; p.loG = 3; p.lmF = 390; p.lmG = -3; p.midF = 4700; p.midG = 2; }),
        P ("Instrumento/Toms", "Ataque",                  [] (LV& p) { p.hpf = 1; p.midF = 4800; p.midG = 4; p.hiF = 10000; p.hiG = -2; }),
        P ("Instrumento/Toms", "Base profundo",           [] (LV& p) { p.loF = 60; p.loG = 4; p.midF = 360; p.midG = -4; }),
        P ("Instrumento/Overheads", "Platos 1073",        [] (LV& p) { p.hpf = 2; p.midF = 360; p.midG = -2; p.hiG = 4; }),
        P ("Instrumento/Overheads", "Kit completo",       [] (LV& p) { p.hpf = 1; p.loF = 110; p.loG = 1; p.midF = 700; p.midG = -2; p.hiF = 12000; p.hiG = 2; }),
        P ("Instrumento/Overheads", "Platos más oscuros", [] (LV& p) { p.hpf = 3; p.midF = 4800; p.midG = -2; p.hiF = 16000; p.hiG = -2; }),
        P ("Instrumento/Bus de batería", "Consola",       [] (LV& p) { p.loF = 60; p.loG = 2; p.hiG = 2; p.drive = 30; }),
        P ("Instrumento/Bus de batería", "Pegada",        [] (LV& p) { p.model = m1081; p.loF = 56; p.loG = 2; p.lmF = 390; p.lmG = -2; p.midF = 3300; p.midG = 2; p.drive = 20; }),
        P ("Instrumento/Bus de batería", "Sucia",         [] (LV& p) { p.loF = 110; p.loG = 3; p.midF = 1600; p.midG = 3; p.drive = 60; }),
        P ("Instrumento/Bajo", "Nariz que asoma",         [] (LV& p) { p.hpf = 1; p.loF = 110; p.loG = 3; p.midF = 700; p.midG = 3; p.drive = 25; }),
        P ("Instrumento/Bajo", "Peso redondo",            [] (LV& p) { p.loF = 60; p.loG = 4; p.midF = 360; p.midG = -2; p.drive = 15; }),
        P ("Instrumento/Bajo", "Definición de cuerdas",   [] (LV& p) { p.hpf = 1; p.loF = 110; p.loG = 2; p.midF = 1600; p.midG = 3; p.hiF = 8000; p.hiG = -2; }),
        P ("Instrumento/Guitarra eléctrica", "Rock",      [] (LV& p) { p.hpf = 2; p.loF = 110; p.loG = -2; p.midF = 1600; p.midG = 2; p.drive = 35; }),
        P ("Instrumento/Guitarra eléctrica", "Rítmica sin barro", [] (LV& p) { p.model = m1081; p.hpf = 3; p.lmF = 390; p.lmG = -3; p.midF = 3300; p.midG = 2; }),
        P ("Instrumento/Guitarra eléctrica", "Limpia y abierta", [] (LV& p) { p.hpf = 2; p.midF = 700; p.midG = -1.5; p.hiF = 10000; p.hiG = 3; }),
        P ("Instrumento/Guitarra eléctrica", "Solo al frente", [] (LV& p) { p.hpf = 2; p.midF = 1600; p.midG = 4; p.drive = 30; }),
        P ("Instrumento/Guitarra acústica", "Abierta",    [] (LV& p) { p.hpf = 2; p.loF = 220; p.loG = -2; p.hiG = 3; }),
        P ("Instrumento/Guitarra acústica", "Rasgueo en la mezcla", [] (LV& p) { p.model = m1081; p.hpf = 3; p.lmF = 390; p.lmG = -3; p.midF = 3300; p.midG = 2; p.hiF = 10000; p.hiG = 2; }),
        P ("Instrumento/Guitarra acústica", "Cuerpo (punteo)", [] (LV& p) { p.hpf = 1; p.loF = 110; p.loG = 2; p.midF = 700; p.midG = -1.5; p.drive = 15; }),
        P ("Instrumento/Piano", "Claro",                  [] (LV& p) { p.hpf = 1; p.midF = 360; p.midG = -2; p.hiG = 2; }),
        P ("Instrumento/Piano", "Pop brillante",          [] (LV& p) { p.hpf = 2; p.midF = 700; p.midG = -2; p.hiF = 16000; p.hiG = 4; }),
        P ("Instrumento/Piano", "Cálido",                 [] (LV& p) { p.loF = 110; p.loG = 2; p.hiF = 10000; p.hiG = -1.5; p.drive = 25; }),
        P ("Instrumento/Teclados y sintes", "Pad que se aparta", [] (LV& p) { p.hpf = 3; p.midF = 1600; p.midG = -2; p.hiF = 12000; p.hiG = -1; }),
        P ("Instrumento/Teclados y sintes", "Lead que corta", [] (LV& p) { p.hpf = 2; p.midF = 3200; p.midG = 3; p.drive = 20; }),
        P ("Instrumento/Teclados y sintes", "Órgano con consola", [] (LV& p) { p.hpf = 1; p.midF = 700; p.midG = 2; p.drive = 45; }),
        P ("Instrumento/Cuerdas", "Seda",                 [] (LV& p) { p.hpf = 1; p.midF = 3200; p.midG = -1.5; p.hiF = 12000; p.hiG = 2; }),
        P ("Instrumento/Cuerdas", "Cuerpo grave",         [] (LV& p) { p.loF = 110; p.loG = 2; p.midF = 360; p.midG = 1.5; }),
        P ("Instrumento/Cuerdas", "Menos rasposo",        [] (LV& p) { p.model = m1081; p.midF = 2700; p.midG = -3; p.hiF = 10000; p.hiG = -1; }),
        P ("Instrumento/Metales", "Brillo sin dureza",    [] (LV& p) { p.model = m1081; p.hpf = 3; p.lmF = 470; p.lmG = -2; p.midF = 2700; p.midG = -1.5; p.hiF = 10000; p.hiG = 2; }),
        P ("Instrumento/Metales", "Pegada de sección",    [] (LV& p) { p.hpf = 2; p.midF = 1600; p.midG = 3; p.drive = 25; }),
        P ("Instrumento/Metales", "Saxo cálido",          [] (LV& p) { p.hpf = 1; p.loF = 220; p.loG = 2; p.midF = 3200; p.midG = -2; }),
        P ("Tarea/Color", "Solo consola",                 [] (LV& p) { p.drive = 40; }),
        P ("Tarea/Color", "Consola caliente",             [] (LV& p) { p.loF = 110; p.loG = 2; p.hiG = -2; p.drive = 60; }),
        P ("Tarea/Color", "Color discreto",               [] (LV& p) { p.drive = 20; }),
        P ("Tarea/Limpieza", "Quitar barro",              [] (LV& p) { p.midF = 360; p.midG = -4; }),
        P ("Tarea/Limpieza", "Quitar caja (cartón)",      [] (LV& p) { p.midF = 700; p.midG = -4; }),
        P ("Tarea/Limpieza", "Cortar graves (80 Hz)",     [] (LV& p) { p.hpf = 2; }),
        P ("Tarea/Limpieza", "Cortar graves (160 Hz)",    [] (LV& p) { p.hpf = 3; }),
        P ("Tarea/Presencia", "Voz que corta",            [] (LV& p) { p.midF = 3200; p.midG = 4; }),
        P ("Tarea/Presencia", "Instrumento al frente",    [] (LV& p) { p.midF = 1600; p.midG = 3; }),
        P ("Tarea/Presencia", "Atrás en la mezcla",       [] (LV& p) { p.midF = 3200; p.midG = -3; p.hiF = 10000; p.hiG = -2; }),
        P ("Tarea/Aire", "12 kHz",                        [] (LV& p) { p.hiF = 12000; p.hiG = 4; }),
        P ("Tarea/Aire", "16 kHz",                        [] (LV& p) { p.hiF = 16000; p.hiG = 4; }),
        P ("Tarea/Efecto", "Radio antigua",               [] (LV& p) { p.model = m1084; p.hpf = 4; p.lpf = 1; p.midF = 1600; p.midG = 4; p.drive = 50; }),
        P ("Tarea/Efecto", "Teléfono",                    [] (LV& p) { p.model = m1084; p.hpf = 4; p.lpf = 2; p.midF = 1600; p.midG = 6; p.drive = 35; }),
    };
}

// ---------------------------------------------------------------------------
class Panel : public ModePanel, private juce::Timer
{
public:
    explicit Panel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        const auto cLo = theme::bandColour (0), cMid = theme::bandColour (2), cHi = theme::bandColour (5);
        modelBox = std::make_unique<juce::ComboBox>();
        modelBox->addItemList ({ "1073", "1084", "1081" }, 1);
        modelBox->setTooltip (T ("1073: el clásico. 1084: agudos seleccionables, Hi-Q y filtro de agudos. 1081: cuatro bandas, Hi-Q y campanas"));
        addAndMakeVisible (*modelBox);
        modelAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, ids::model, *modelBox);
        ui::setupLabel (modelLabel, T ("MODELO"));
        addAndMakeVisible (modelLabel);

        driveK = knob (ids::drive, T ("SATURACIÓN"), theme::neutral(), T ("Color de consola clase A, de nada a mucho. No añade ruido"));
        outK = knob (ids::output, T ("SALIDA"), theme::neutral(), T ("Nivel de salida"));
        hpf = combo (ids::hpf, T ("CORTE GRAVES"), T ("Filtro de graves de 18 dB/oct"));
        lpf = combo (ids::lpf, T ("CORTE AGUDOS"), T ("Filtro de agudos de 18 dB/oct (1084 y 1081)"));
        loF = combo (ids::loF, T ("FRECUENCIA"), T ("Frecuencia de los graves"));
        loG = knob (ids::loG, T ("GANANCIA"), cLo, T ("Estantería de graves"));
        loPeak = toggle (ids::loPeak, T ("CAMPANA"), cLo, T ("Cambia la estantería por una campana (1081)"));
        lmF = combo (ids::lmF, T ("MEDIOS GRAVES"), T ("Frecuencia de los medios graves (1081)"));
        lmG = knob (ids::lmG, T ("GANANCIA"), cMid, T ("Ganancia de los medios graves"));
        lmHiQ = toggle (ids::lmHiQ, "HI-Q", cMid, T ("Campana estrecha"));
        midF = combo (ids::midF, T ("MEDIOS"), T ("Frecuencia de los medios"));
        midG = knob (ids::midG, T ("GANANCIA"), cMid, T ("Ganancia de los medios"));
        midHiQ = toggle (ids::midHiQ, "HI-Q", cMid, T ("Campana estrecha (1084 y 1081)"));
        hiF = combo (ids::hiF, T ("FRECUENCIA"), T ("Frecuencia de los agudos"));
        hi73 = combo (ids::hi73, T ("FRECUENCIA"), T ("Frecuencia de los agudos del 1073: 12 kHz es la del original; 8, 10 y 16 kHz, como en las versiones con selector"));
        hi73->box->setItems (freqNames (high1073()));
        hiG = knob (ids::hiG, T ("GANANCIA"), cHi, T ("Estantería de agudos"));
        hiPeak = toggle (ids::hiPeak, T ("CAMPANA"), cHi, T ("Cambia la estantería por una campana (1081)"));

        refresh();
        startTimerHz (10);
        styleKnobs ("britanico");   // mandos como los de la maquina original
    }

    ~Panel() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, gModule, T ("MÓDULO"));
        ui::paintGroup (g, gFilt, T ("FILTROS"));
        ui::paintGroup (g, gLow, T ("GRAVES"), theme::bandColour (0));
        ui::paintGroup (g, gMid, T ("MEDIOS"), theme::bandColour (2));
        ui::paintGroup (g, gHigh, T ("AGUDOS"), theme::bandColour (5));
    }

    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);   // sitio para los titulos de los grupos
        const int gap = 12;
        const float total = (float) p.getWidth() - 4 * gap;
        gModule = p.removeFromLeft (juce::roundToInt (total * 0.21f)); p.removeFromLeft (gap);
        gFilt   = p.removeFromLeft (juce::roundToInt (total * 0.14f)); p.removeFromLeft (gap);
        gLow    = p.removeFromLeft (juce::roundToInt (total * 0.15f)); p.removeFromLeft (gap);
        gMid    = p.removeFromLeft (juce::roundToInt (total * 0.33f)); p.removeFromLeft (gap);
        gHigh   = p;

        auto inner = [] (juce::Rectangle<int> g) { return g.reduced (10, 14).withTrimmedTop (4); };
        {
            auto r = inner (gModule);
            auto top = r.removeFromTop (48);
            modelLabel.setBounds (top.removeFromTop (14));
            top.removeFromTop (3);
            modelBox->setBounds (top.removeFromTop (28).reduced (4, 0));
            r.removeFromTop (40);
            const int w = r.getWidth() / 2;
            place (r.removeFromLeft (w), driveK);
            place (r, outK);
        }
        {
            auto r = inner (gFilt);
            place (r.removeFromTop (48), hpf);
            r.removeFromTop (16);
            place (r.removeFromTop (48), lpf);
        }
        auto band = [&] (juce::Rectangle<int> r, Combo* c, Knob* k, Toggle* t)
        {
            place (r.removeFromTop (48), c);
            auto tr = r.removeFromTop (34);
            if (t != nullptr) t->button.setBounds (tr.withSizeKeepingCentre (juce::jmin (tr.getWidth() - 8, 96), 24));
            place (r, k);
        };
        band (inner (gLow), loF, loG, loPeak);
        {
            auto r = inner (gMid);
            if (lmF->box->isVisible())
            {
                const int w = r.getWidth() / 2;
                band (r.removeFromLeft (w).reduced (4, 0), lmF, lmG, lmHiQ);
                band (r.reduced (4, 0), midF, midG, midHiQ);
            }
            else
                band (r.withSizeKeepingCentre (juce::jmin (r.getWidth(), 160), r.getHeight()), midF, midG, midHiQ);
        }
        band (inner (gHigh), hiF, hiG, hiPeak);
        hi73->box->setBounds (hiF->box->getBounds()); hi73->label.setBounds (hiF->label.getBounds());
    }

private:
    void timerCallback() override { refresh(); }

    void refresh()
    {
        const int m = model (apvts);
        if (m == lastModel) return;
        lastModel = m;
        const auto& t = tables (m);
        juce::StringArray h { T ("Apagado") }, l { T ("Apagado") };
        h.addArray (freqNames (t.hpf));
        l.addArray (freqNames (t.lpf));
        hpf->box->setItems (h);
        lpf->box->setItems (l);
        lpf->box->setEnabled (! t.lpf.empty());
        loF->box->setItems (freqNames (t.low));
        lmF->box->setItems (freqNames (t.lowMid));
        midF->box->setItems (freqNames (t.mid));
        hiF->box->setItems (freqNames (t.high));
        hiF->box->setEnabled (t.high.size() > 1);
        setVisible (m != m1073, { hiF->box.get(), &hiF->label });
        setVisible (m == m1073, { hi73->box.get(), &hi73->label });

        const bool is81 = m == m1081;
        setVisible (is81, { lmF->box.get(), &lmF->label, &lmG->slider, &lmG->label, &lmHiQ->button, &loPeak->button, &hiPeak->button });
        midHiQ->button.setVisible (m != m1073);
        midF->label.setText (is81 ? T ("MEDIOS AGUDOS") : T ("MEDIOS"), juce::dontSendNotification);
        resized();
        repaint();
    }

    std::unique_ptr<juce::ComboBox> modelBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modelAtt;
    juce::Label modelLabel;
    Knob* driveK {}, * outK {}, * loG {}, * lmG {}, * midG {}, * hiG {};
    Combo* hpf {}, * lpf {}, * loF {}, * lmF {}, * midF {}, * hiF {}, * hi73 {};
    Toggle* loPeak {}, * lmHiQ {}, * midHiQ {}, * hiPeak {};
    juce::Rectangle<int> gModule, gFilt, gLow, gMid, gHigh;
    int lastModel = -1;
};
} // namespace vintage::lancaster
