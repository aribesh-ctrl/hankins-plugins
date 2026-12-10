#pragma once

// ============================================================================
//  Modo Pulso de Vuelo EQ: EQ pasiva de valvulas en la linea del Pultec
//  EQP-1A (graves y agudos) con la seccion de medios del MEQ-5.
//
//   - Realce de graves: estanteria con ligero sobreimpulso en la frecuencia
//     elegida (20/30/60/100 Hz), hasta +13,5 dB.
//   - Atenuacion de graves: estanteria suave cuyo codo esta unas octavas por
//     encima, hasta -17,5 dB. Las dos a la vez = "truco Pultec".
//   - Realce de agudos: campana 3-16 kHz, hasta +18 dB, ancho de estrecho a
//     amplio; se estrecha un poco al subir la ganancia.
//   - Atenuacion de agudos: estanteria suave 5/10/20 kHz, hasta -16 dB.
//   - MEQ-5: pico bajo 200-1000 Hz, recorte 200 Hz-7 kHz, pico alto 1,5-5 kHz.
//   - Valvulas: saturacion suave (armonicos pares), sin ruido.
// ============================================================================

#include "VintageEQ.h"
#include "HSCommon.h"

namespace vintage::pulso
{
static const std::vector<double> kLowF   { 20, 30, 60, 100 };
static const std::vector<double> kHighF  { 3000, 4000, 5000, 8000, 10000, 12000, 16000 };
static const std::vector<double> kAttF   { 5000, 10000, 20000 };
static const std::vector<double> kMLowF  { 200, 300, 500, 700, 1000 };
static const std::vector<double> kDipF   { 200, 300, 500, 700, 1000, 1500, 2000, 3000, 4000, 5000, 7000 };
static const std::vector<double> kMHighF { 1500, 2000, 3000, 4000, 5000 };

namespace ids
{
    static const juce::String loF { "pu_lo_freq" }, loBoost { "pu_lo_boost" }, loAtten { "pu_lo_atten" },
                              hiF { "pu_hi_freq" }, hiBoost { "pu_hi_boost" }, hiBw { "pu_hi_bw" },
                              atF { "pu_at_freq" }, hiAtten { "pu_hi_atten" },
                              mLoF { "pu_mlo_freq" }, mLo { "pu_mlo" }, dipF { "pu_dip_freq" }, dip { "pu_dip" },
                              mHiF { "pu_mhi_freq" }, mHi { "pu_mhi" },
                              tubes { "pu_tubes" }, output { "pu_output" };
}

inline void addParams (juce::AudioProcessorValueTreeState::ParameterLayout& l)
{
    using namespace juce;
    auto group = std::make_unique<AudioProcessorParameterGroup> ("pulso", T ("Pulso"), "|");
    auto knob = [&] (const String& id, const char* name, float def = 0.0f)
    {
        group->addChild (std::make_unique<::hs::SmartFloat> (ParameterID { id, 1 }, T (name), NormalisableRange<float> (0.0f, 10.0f, 0.01f), def,
                 AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1); })));
    };
    auto choice = [&] (const String& id, const char* name, const std::vector<double>& f, double def)
    {
        group->addChild (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, T (name), freqNames (f), nearestIndex (f, def)));
    };

    choice (ids::loF, "Pulso: graves, frecuencia", kLowF, 60);
    knob (ids::loBoost, "Pulso: graves, realce");
    knob (ids::loAtten, "Pulso: graves, atenuación");
    choice (ids::hiF, "Pulso: agudos, frecuencia de realce", kHighF, 12000);
    knob (ids::hiBoost, "Pulso: agudos, realce");
    knob (ids::hiBw, "Pulso: agudos, ancho de banda", 5.0f);
    choice (ids::atF, "Pulso: agudos, frecuencia de atenuación", kAttF, 10000);
    knob (ids::hiAtten, "Pulso: agudos, atenuación");
    choice (ids::mLoF, "Pulso: medios, pico bajo", kMLowF, 300);
    knob (ids::mLo, "Pulso: medios, realce bajo");
    choice (ids::dipF, "Pulso: medios, recorte", kDipF, 1000);
    knob (ids::dip, "Pulso: medios, cantidad de recorte");
    choice (ids::mHiF, "Pulso: medios, pico alto", kMHighF, 3000);
    knob (ids::mHi, "Pulso: medios, realce alto");
    group->addChild (std::make_unique<::hs::SmartFloat> (ParameterID { ids::tubes, 1 }, T ("Pulso: válvulas"), NormalisableRange<float> (0, 100, 0.1f), 0.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));
    group->addChild (std::make_unique<::hs::SmartFloat> (ParameterID { ids::output, 1 }, T ("Pulso: salida"), NormalisableRange<float> (-18, 12, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    l.add (std::move (group));
}

inline Sections design (const juce::AudioProcessorValueTreeState& s, double fs)
{
    using namespace heq;
    auto f = [&] (const juce::String& id) { return (double) s.getRawParameterValue (id)->load(); };
    auto i = [&] (const juce::String& id, size_t n) { return (size_t) juce::jlimit (0, (int) n - 1, juce::roundToInt (s.getRawParameterValue (id)->load())); };
    Sections c {};

    const double fl = kLowF[i (ids::loF, kLowF.size())];
    c[0] = designLowShelf (omega (fl, fs), 0.9, 13.5 * f (ids::loBoost) / 10.0);
    c[1] = designLowShelf (omega (fl * 2.5, fs), 0.5, -17.5 * f (ids::loAtten) / 10.0);

    const double hb = 18.0 * f (ids::hiBoost) / 10.0;
    const double q = 2.5 * std::pow (0.45 / 2.5, f (ids::hiBw) / 10.0) * (1.0 + hb / 36.0);
    c[2] = designBell (omega (kHighF[i (ids::hiF, kHighF.size())], fs), q, hb);
    c[3] = designHighShelf (omega (kAttF[i (ids::atF, kAttF.size())], fs), 0.5, -16.0 * f (ids::hiAtten) / 10.0);

    c[4] = designBell (omega (kMLowF[i (ids::mLoF, kMLowF.size())], fs), 0.9, f (ids::mLo));
    c[5] = designBell (omega (kDipF[i (ids::dipF, kDipF.size())], fs), 1.1, -f (ids::dip));
    c[6] = designBell (omega (kMHighF[i (ids::mHiF, kMHighF.size())], fs), 1.0, f (ids::mHi));
    return c;
}

inline float saturation (const juce::AudioProcessorValueTreeState& s) { return s.getRawParameterValue (ids::tubes)->load() / 100.0f; }
inline double saturationBias() { return 0.18; }   // valvula: pares
inline float outputDb (const juce::AudioProcessorValueTreeState& s) { return s.getRawParameterValue (ids::output)->load(); }

inline std::vector<CurvePart> parts()
{
    return { { { 0, 1 }, theme::bandColour (0), T ("GRAVES") },
             { { 4, 5, 6 }, theme::bandColour (2), T ("MEDIOS") },
             { { 2, 3 }, theme::bandColour (5), T ("AGUDOS") } };
}

// ---------------------------------------------------------------------------
//  Presets. Base: ajustes publicados por Vintage King (voz, bajo, bombo,
//  overheads), el "truco Pultec" (realce y atenuacion a la vez en graves,
//  descrito por MusicRadar, UA y A-Designs) y usos habituales en bus.
// ---------------------------------------------------------------------------
struct PV
{
    double loF = 60, loB = 0, loA = 0, hiF = 12000, hiB = 0, bw = 5, atF = 10000, hiA = 0;
    double mLoF = 300, mLo = 0, dipF = 1000, dip = 0, mHiF = 3000, mHi = 0, tubes = 0;
};

inline std::vector<hs::Preset> presets (const juce::String& modeId, float modeValue)
{
    auto P = [&] (const char* cat, const char* name, auto fill)
    {
        PV v; fill (v);
        return hs::Preset { T (cat), T (name), {
            { modeId, modeValue },
            { ids::loF, (float) nearestIndex (kLowF, v.loF) }, { ids::loBoost, (float) v.loB }, { ids::loAtten, (float) v.loA },
            { ids::hiF, (float) nearestIndex (kHighF, v.hiF) }, { ids::hiBoost, (float) v.hiB }, { ids::hiBw, (float) v.bw },
            { ids::atF, (float) nearestIndex (kAttF, v.atF) }, { ids::hiAtten, (float) v.hiA },
            { ids::mLoF, (float) nearestIndex (kMLowF, v.mLoF) }, { ids::mLo, (float) v.mLo },
            { ids::dipF, (float) nearestIndex (kDipF, v.dipF) }, { ids::dip, (float) v.dip },
            { ids::mHiF, (float) nearestIndex (kMHighF, v.mHiF) }, { ids::mHi, (float) v.mHi },
            { ids::tubes, (float) v.tubes } }, T ("Pulso") };
    };
    return {
        // Por instrumento: 3-4 puntos de partida. Base: el truco Pultec en graves (realce y atenuacion
        // a la vez, Mix with the Masters / UA), frecuencias de referencia de las guias de mezcla
        // (bombo 50-80 Hz y 3-5 kHz, caja 150-200 Hz y 5 kHz, voz 3-5 kHz y aire en 10-16 kHz,
        // barro en 300-500 Hz) y el MEQ-5 para los medios.
        P ("Instrumento/Voz", "Aire y presencia",          [] (PV& p) { p.loF = 100; p.loA = 2; p.hiF = 12000; p.hiB = 3; p.bw = 8; p.atF = 20000; p.hiA = 1; }),
        P ("Instrumento/Voz", "Cálida y cercana",          [] (PV& p) { p.loF = 100; p.loB = 2; p.loA = 2; p.dipF = 500; p.dip = 2; p.hiF = 10000; p.hiB = 2; p.bw = 8; p.tubes = 25; }),
        P ("Instrumento/Voz", "Corta en la mezcla",        [] (PV& p) { p.loF = 100; p.loA = 3; p.dipF = 300; p.dip = 2; p.mHiF = 4000; p.mHi = 3; p.hiF = 12000; p.hiB = 2; p.bw = 8; }),
        P ("Instrumento/Voz", "Brillo sin sibilancia",     [] (PV& p) { p.hiF = 16000; p.hiB = 4; p.bw = 9; p.atF = 5000; p.hiA = 2; }),
        P ("Instrumento/Coros", "Fondo suave",             [] (PV& p) { p.loF = 100; p.loA = 4; p.dipF = 3000; p.dip = 1.5; p.hiF = 12000; p.hiB = 2; p.bw = 9; }),
        P ("Instrumento/Coros", "Pared brillante",         [] (PV& p) { p.loF = 100; p.loA = 4; p.dipF = 500; p.dip = 2; p.hiF = 16000; p.hiB = 4; p.bw = 9; }),
        P ("Instrumento/Coros", "Detrás de la voz",        [] (PV& p) { p.loF = 100; p.loA = 5; p.dipF = 3000; p.dip = 2; p.atF = 10000; p.hiA = 2; }),
        P ("Instrumento/Bombo", "Truco Pultec 60 Hz",      [] (PV& p) { p.loF = 60; p.loB = 5; p.loA = 6; }),
        P ("Instrumento/Bombo", "Pegada",                  [] (PV& p) { p.loF = 60; p.loB = 4; p.loA = 3; p.dipF = 300; p.dip = 3; p.hiF = 4000; p.hiB = 3; p.bw = 3; }),
        P ("Instrumento/Bombo", "Clic de maza",            [] (PV& p) { p.loF = 60; p.loB = 2; p.dipF = 500; p.dip = 4; p.hiF = 4000; p.hiB = 5; p.bw = 2; }),
        P ("Instrumento/Bombo", "Sub largo (estilo 808)",  [] (PV& p) { p.loF = 30; p.loB = 6; p.loA = 3; p.dipF = 300; p.dip = 2; }),
        P ("Instrumento/Caja", "Cuerpo y bordonero",       [] (PV& p) { p.mLoF = 200; p.mLo = 3; p.dipF = 500; p.dip = 2; p.mHiF = 5000; p.mHi = 3; }),
        P ("Instrumento/Caja", "Chasquido",                [] (PV& p) { p.loF = 100; p.loA = 3; p.dipF = 700; p.dip = 2; p.hiF = 5000; p.hiB = 4; p.bw = 4; }),
        P ("Instrumento/Caja", "Gorda",                    [] (PV& p) { p.mLoF = 200; p.mLo = 4; p.dipF = 1000; p.dip = 2; p.tubes = 30; }),
        P ("Instrumento/Toms", "Redondos",                 [] (PV& p) { p.loF = 100; p.loB = 3; p.dipF = 500; p.dip = 3; p.hiF = 5000; p.hiB = 2; p.bw = 4; }),
        P ("Instrumento/Toms", "Ataque de baqueta",        [] (PV& p) { p.dipF = 500; p.dip = 3; p.hiF = 5000; p.hiB = 4; p.bw = 3; }),
        P ("Instrumento/Toms", "Goliat (tom base)",        [] (PV& p) { p.loF = 60; p.loB = 4; p.loA = 2; p.dipF = 300; p.dip = 3; }),
        P ("Instrumento/Overheads", "Brillo de platos",    [] (PV& p) { p.loF = 100; p.loA = 3; p.hiF = 12000; p.hiB = 3; p.bw = 8; }),
        P ("Instrumento/Overheads", "Platos más suaves",   [] (PV& p) { p.loF = 100; p.loA = 4; p.dipF = 4000; p.dip = 2; p.atF = 10000; p.hiA = 2; }),
        P ("Instrumento/Overheads", "Kit completo",        [] (PV& p) { p.loF = 60; p.loB = 2; p.dipF = 500; p.dip = 2; p.hiF = 10000; p.hiB = 2; p.bw = 8; }),
        P ("Instrumento/Bus de batería", "Peso y aire",    [] (PV& p) { p.loF = 60; p.loB = 3; p.loA = 3; p.hiF = 10000; p.hiB = 2; p.bw = 7; p.tubes = 30; }),
        P ("Instrumento/Bus de batería", "Pegada",         [] (PV& p) { p.loF = 60; p.loB = 3; p.dipF = 500; p.dip = 2; p.hiF = 5000; p.hiB = 2; p.bw = 5; p.tubes = 20; }),
        P ("Instrumento/Bus de batería", "Más sala",       [] (PV& p) { p.loF = 100; p.loB = 2; p.mLoF = 300; p.mLo = 1; p.hiF = 12000; p.hiB = 3; p.bw = 9; p.tubes = 40; }),
        P ("Instrumento/Bajo", "Peso y definición",        [] (PV& p) { p.loF = 30; p.loB = 5; p.hiF = 3000; p.hiB = 3; p.bw = 2; p.atF = 10000; p.hiA = 2; }),
        P ("Instrumento/Bajo", "Truco Pultec 100 Hz",      [] (PV& p) { p.loF = 100; p.loB = 4; p.loA = 5; p.tubes = 20; }),
        P ("Instrumento/Bajo", "Gruñido en medios",        [] (PV& p) { p.loF = 60; p.loB = 2; p.mLoF = 700; p.mLo = 3; p.dipF = 300; p.dip = 2; p.tubes = 30; }),
        P ("Instrumento/Bajo", "Cuerdas (slap y púa)",     [] (PV& p) { p.loF = 60; p.loB = 2; p.dipF = 300; p.dip = 3; p.mHiF = 2000; p.mHi = 2; p.hiF = 5000; p.hiB = 3; p.bw = 4; }),
        P ("Instrumento/Guitarra eléctrica", "Cuerpo sin barro", [] (PV& p) { p.loF = 100; p.loB = 3; p.loA = 4; p.dipF = 500; p.dip = 2; p.mHiF = 3000; p.mHi = 2; }),
        P ("Instrumento/Guitarra eléctrica", "Rítmica distorsionada", [] (PV& p) { p.loF = 100; p.loA = 5; p.dipF = 500; p.dip = 3; p.mHiF = 2000; p.mHi = 2; p.atF = 5000; p.hiA = 3; }),
        P ("Instrumento/Guitarra eléctrica", "Limpia y brillante", [] (PV& p) { p.loF = 100; p.loA = 3; p.hiF = 10000; p.hiB = 3; p.bw = 7; }),
        P ("Instrumento/Guitarra eléctrica", "Solo al frente", [] (PV& p) { p.loF = 100; p.loA = 4; p.mLoF = 1000; p.mLo = 2; p.mHiF = 3000; p.mHi = 3; p.tubes = 25; }),
        P ("Instrumento/Guitarra acústica", "Abierta",     [] (PV& p) { p.loF = 100; p.loA = 3; p.dipF = 300; p.dip = 2; p.hiF = 10000; p.hiB = 3; p.bw = 7; }),
        P ("Instrumento/Guitarra acústica", "Rasgueo en la mezcla", [] (PV& p) { p.loF = 100; p.loA = 6; p.dipF = 300; p.dip = 3; p.mHiF = 3000; p.mHi = 2; p.hiF = 12000; p.hiB = 2; p.bw = 8; }),
        P ("Instrumento/Guitarra acústica", "Cálida (punteo)", [] (PV& p) { p.loF = 100; p.loB = 2; p.loA = 2; p.dipF = 1000; p.dip = 1.5; p.tubes = 25; }),
        P ("Instrumento/Piano", "Claridad",                [] (PV& p) { p.loF = 60; p.loB = 2; p.dipF = 300; p.dip = 1.5; p.hiF = 8000; p.hiB = 2; p.bw = 6; }),
        P ("Instrumento/Piano", "Piano pop brillante",     [] (PV& p) { p.loF = 100; p.loA = 3; p.dipF = 500; p.dip = 2; p.hiF = 12000; p.hiB = 4; p.bw = 8; }),
        P ("Instrumento/Piano", "Piano íntimo",            [] (PV& p) { p.loF = 100; p.loB = 2; p.atF = 10000; p.hiA = 2; p.tubes = 30; }),
        P ("Instrumento/Teclados y sintes", "Pad que se aparta", [] (PV& p) { p.loF = 100; p.loA = 6; p.dipF = 2000; p.dip = 2; p.atF = 10000; p.hiA = 2; }),
        P ("Instrumento/Teclados y sintes", "Bajo sinte con peso", [] (PV& p) { p.loF = 30; p.loB = 5; p.loA = 2; p.dipF = 300; p.dip = 2; }),
        P ("Instrumento/Teclados y sintes", "Lead brillante", [] (PV& p) { p.loF = 100; p.loA = 4; p.mHiF = 3000; p.mHi = 2; p.hiF = 12000; p.hiB = 3; p.bw = 8; }),
        P ("Instrumento/Cuerdas", "Seda",                  [] (PV& p) { p.loF = 60; p.loA = 2; p.dipF = 2000; p.dip = 1.5; p.hiF = 12000; p.hiB = 2; p.bw = 9; }),
        P ("Instrumento/Cuerdas", "Cuerpo de cello",       [] (PV& p) { p.loF = 100; p.loB = 3; p.mLoF = 200; p.mLo = 2; p.atF = 10000; p.hiA = 1; p.tubes = 20; }),
        P ("Instrumento/Cuerdas", "Menos rasposo",         [] (PV& p) { p.dipF = 3000; p.dip = 3; p.atF = 10000; p.hiA = 2; }),
        P ("Instrumento/Metales", "Brillo de metales",     [] (PV& p) { p.loF = 100; p.loA = 3; p.mHiF = 3000; p.mHi = 2; p.hiF = 10000; p.hiB = 2; p.bw = 7; }),
        P ("Instrumento/Metales", "Menos estridente",      [] (PV& p) { p.dipF = 2000; p.dip = 3; p.atF = 10000; p.hiA = 2; p.tubes = 20; }),
        P ("Instrumento/Metales", "Cálidos (saxo y trombón)", [] (PV& p) { p.loF = 100; p.loB = 2; p.mLoF = 300; p.mLo = 2; p.dipF = 3000; p.dip = 1.5; p.tubes = 25; }),
        P ("Tarea/Truco Pultec", "30 Hz",                  [] (PV& p) { p.loF = 30; p.loB = 5; p.loA = 5; }),
        P ("Tarea/Truco Pultec", "60 Hz",                  [] (PV& p) { p.loF = 60; p.loB = 5; p.loA = 5; }),
        P ("Tarea/Truco Pultec", "100 Hz",                 [] (PV& p) { p.loF = 100; p.loB = 5; p.loA = 5; }),
        P ("Tarea/Máster", "Pultec en el bus",             [] (PV& p) { p.loF = 30; p.loB = 2; p.loA = 1; p.hiF = 16000; p.hiB = 2; p.bw = 9; p.tubes = 20; }),
        P ("Tarea/Máster", "Abrir arriba",                 [] (PV& p) { p.hiF = 16000; p.hiB = 3; p.bw = 10; }),
        P ("Tarea/Máster", "Asentar graves",               [] (PV& p) { p.loF = 60; p.loB = 2; p.loA = 2; p.dipF = 300; p.dip = 1; }),
        P ("Tarea/Color", "Solo válvulas",                 [] (PV& p) { p.tubes = 50; }),
        P ("Tarea/Color", "Válvulas y cinta",              [] (PV& p) { p.loF = 60; p.loB = 3; p.atF = 10000; p.hiA = 3; p.tubes = 60; }),
        P ("Tarea/Color", "Calor discreto",                [] (PV& p) { p.tubes = 25; p.loF = 100; p.loB = 1; }),
        P ("Tarea/Limpieza", "Quitar barro",               [] (PV& p) { p.dipF = 300; p.dip = 4; }),
        P ("Tarea/Limpieza", "Quitar caja (cartón)",       [] (PV& p) { p.dipF = 500; p.dip = 4; }),
        P ("Tarea/Limpieza", "Suavizar sibilancia",        [] (PV& p) { p.atF = 5000; p.hiA = 3; }),
        P ("Tarea/Limpieza", "Quitar soplido",             [] (PV& p) { p.atF = 10000; p.hiA = 4; }),
        P ("Tarea/Presencia", "Voz que corta",             [] (PV& p) { p.mHiF = 3000; p.mHi = 3; p.hiF = 12000; p.hiB = 2; p.bw = 8; }),
        P ("Tarea/Presencia", "Instrumento al frente",     [] (PV& p) { p.mHiF = 2000; p.mHi = 2; p.hiF = 8000; p.hiB = 2; p.bw = 6; }),
        P ("Tarea/Presencia", "Atrás en la mezcla",        [] (PV& p) { p.mHiF = 3000; p.mHi = 0; p.dipF = 3000; p.dip = 2; p.atF = 10000; p.hiA = 3; }),
    };
}

// ---------------------------------------------------------------------------
class Panel : public ModePanel
{
public:
    explicit Panel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        const auto cLo = theme::bandColour (0), cMid = theme::bandColour (2), cHi = theme::bandColour (5);
        loF = combo (ids::loF, T ("FRECUENCIA"), T ("Frecuencia de los graves. Realce y atenuación comparten este selector, como en el original"));
        loBoost = knob (ids::loBoost, T ("REALCE"), cLo, T ("Estantería de graves con un pequeño abombamiento en la frecuencia elegida"));
        loAtten = knob (ids::loAtten, T ("ATENUACIÓN"), cLo, T ("Atenuación suave que empieza unas octavas más arriba. Úsala junto al realce para el truco Pultec"));
        mLoF = combo (ids::mLoF, T ("PICO BAJO"), T ("Frecuencia del realce bajo de la sección de medios (MEQ-5)"));
        mLo = knob (ids::mLo, T ("REALCE"), cMid, T ("Realce de medios graves"));
        dipF = combo (ids::dipF, T ("RECORTE"), T ("Frecuencia del recorte de medios"));
        dip = knob (ids::dip, T ("RECORTE"), cMid, T ("Recorte de medios: barro, caja, nasalidad..."));
        mHiF = combo (ids::mHiF, T ("PICO ALTO"), T ("Frecuencia del realce alto de medios"));
        mHi = knob (ids::mHi, T ("REALCE"), cMid, T ("Presencia"));
        hiF = combo (ids::hiF, T ("REALCE"), T ("Frecuencia del realce de agudos"));
        hiBoost = knob (ids::hiBoost, T ("REALCE"), cHi, T ("Realce de agudos amplio y suave"));
        hiBw = knob (ids::hiBw, T ("ANCHO"), cHi, T ("Ancho de banda del realce: a la izquierda estrecho, a la derecha amplio"));
        atF = combo (ids::atF, T ("ATENUACIÓN"), T ("Frecuencia de la atenuación de agudos"));
        hiAtten = knob (ids::hiAtten, T ("ATENUACIÓN"), cHi, T ("Estantería de atenuación de agudos"));
        tubesK = knob (ids::tubes, T ("VÁLVULAS"), theme::neutral(), T ("Saturación de válvulas, de nada a mucha. No añade ruido"));
        outK = knob (ids::output, T ("SALIDA"), theme::neutral(), T ("Nivel de salida"));

        loF->box->setItems (freqNames (kLowF));
        mLoF->box->setItems (freqNames (kMLowF));
        dipF->box->setItems (freqNames (kDipF));
        mHiF->box->setItems (freqNames (kMHighF));
        hiF->box->setItems (freqNames (kHighF));
        atF->box->setItems (freqNames (kAttF));
        styleKnobs ("valvulas");   // mandos como los de la maquina original
    }

    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, gLow, T ("GRAVES"), theme::bandColour (0));
        ui::paintGroup (g, gMid, T ("MEDIOS"), theme::bandColour (2));
        ui::paintGroup (g, gHigh, T ("AGUDOS"), theme::bandColour (5));
        ui::paintGroup (g, gOut, T ("SALIDA"));
    }

    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);   // sitio para los titulos de los grupos
        const int gap = 12;
        const float total = (float) p.getWidth() - 3 * gap;
        gLow  = p.removeFromLeft (juce::roundToInt (total * 0.19f)); p.removeFromLeft (gap);
        gMid  = p.removeFromLeft (juce::roundToInt (total * 0.31f)); p.removeFromLeft (gap);
        gHigh = p.removeFromLeft (juce::roundToInt (total * 0.31f)); p.removeFromLeft (gap);
        gOut  = p;

        {
            auto r = gLow.reduced (10, 14).withTrimmedTop (4);
            place (r.removeFromTop (48), loF);
            r.removeFromTop (8);
            const int w = r.getWidth() / 2;
            place (r.removeFromLeft (w), loBoost);
            place (r, loAtten);
        }
        {
            auto r = gMid.reduced (10, 14).withTrimmedTop (4);
            const int w = r.getWidth() / 3;
            std::array<std::pair<Combo*, Knob*>, 3> cols { { { mLoF, mLo }, { dipF, dip }, { mHiF, mHi } } };
            for (int i = 0; i < 3; ++i)
            {
                auto col = i < 2 ? r.removeFromLeft (w) : r;
                place (col.removeFromTop (48), cols[(size_t) i].first);
                col.removeFromTop (8);
                place (col, cols[(size_t) i].second);
            }
        }
        {
            auto r = gHigh.reduced (10, 14).withTrimmedTop (4);
            auto boost = r.removeFromLeft (juce::roundToInt (r.getWidth() * 0.64f));
            place (boost.removeFromTop (48), hiF);
            boost.removeFromTop (8);
            const int w = boost.getWidth() / 2;
            place (boost.removeFromLeft (w), hiBoost);
            place (boost, hiBw);
            place (r.removeFromTop (48), atF);
            r.removeFromTop (8);
            place (r, hiAtten);
        }
        {
            auto r = gOut.reduced (10, 14).withTrimmedTop (60);
            const int w = r.getWidth() / 2;
            place (r.removeFromLeft (w), tubesK);
            place (r, outK);
        }
    }

private:
    Combo* loF {}, * mLoF {}, * dipF {}, * mHiF {}, * hiF {}, * atF {};
    Knob* loBoost {}, * loAtten {}, * mLo {}, * dip {}, * mHi {}, * hiBoost {}, * hiBw {}, * hiAtten {}, * tubesK {}, * outK {};
    juce::Rectangle<int> gLow, gMid, gHigh, gOut;
};
} // namespace vintage::pulso
