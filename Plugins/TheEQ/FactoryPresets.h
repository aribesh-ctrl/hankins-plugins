#pragma once

// ============================================================================
//  Presets de fabrica de The EQ.
//  Punto de partida basado en las guias de ecualizacion habituales por
//  instrumento (frecuencias de cuerpo, barro, presencia y aire) y en las
//  categorias tipicas de los presets de Pro-Q y Kirchhoff. Se afinan en las
//  pruebas del estudio.
// ============================================================================

#include "HSCommon.h"
#include "Parameters.h"

namespace heq::presets
{
using hs::Preset;
using hs::T;
using Values = std::vector<std::pair<juce::String, float>>;

// Indices de pendiente: 0 = 12, 1 = 24, 2 = 36, 3 = 48, 4 = 72, 5 = 96 dB/oct
struct B
{
    int band; BandType type; float freq, gain = 0.0f, q = 1.0f;
    int slope = 1; Placement place = Placement::Stereo;
    bool dyn = false; float thr = -24.0f, range = -6.0f, ratio = 3.0f;
};

inline Values bands (std::initializer_list<B> list, std::initializer_list<std::pair<juce::String, float>> globals = {})
{
    Values v;
    for (const auto& b : list)
    {
        v.emplace_back (ids::band (b.band, ids::on), 1.0f);
        v.emplace_back (ids::band (b.band, ids::type), (float) (int) b.type);
        v.emplace_back (ids::band (b.band, ids::freq), b.freq);
        v.emplace_back (ids::band (b.band, ids::gain), b.gain);
        v.emplace_back (ids::band (b.band, ids::q), b.q);
        v.emplace_back (ids::band (b.band, ids::slope), (float) b.slope);
        v.emplace_back (ids::band (b.band, ids::placement), (float) (int) b.place);
        if (b.dyn)
        {
            v.emplace_back (ids::band (b.band, ids::dynOn), 1.0f);
            v.emplace_back (ids::band (b.band, ids::threshold), b.thr);
            v.emplace_back (ids::band (b.band, ids::range), b.range);
            v.emplace_back (ids::band (b.band, ids::ratio), b.ratio);
        }
    }
    for (auto& g : globals) v.push_back (g);
    return v;
}

using BT = BandType;
using PL = Placement;

inline std::vector<Preset> factory()
{
    const auto lin = std::pair<juce::String, float> { ids::phaseMode, 1.0f };   // fase lineal
    // Atajos: corte de graves/agudos, campana, estantes y meseta
    auto HP = [] (int b, float f, int slope = 1) { return B { b, BT::LowCut, f, 0, 0.707f, slope }; };
    auto LP = [] (int b, float f, int slope = 1) { return B { b, BT::HighCut, f, 0, 0.707f, slope }; };
    auto PK = [] (int b, float f, float g, float q = 1.0f) { return B { b, BT::Bell, f, g, q }; };
    auto LS = [] (int b, float f, float g) { return B { b, BT::LowShelf, f, g, 0.707f }; };
    auto HS = [] (int b, float f, float g) { return B { b, BT::HighShelf, f, g, 0.707f }; };
    auto MS = [] (int b, float f, float g, float q, int slope) { return B { b, BT::BandShelf, f, g, q, slope }; };
    auto DY = [] (int b, float f, float q, float thr, float range, float ratio = 3.0f)
              { return B { b, BT::Bell, f, 0.0f, q, 1, PL::Stereo, true, thr, range, ratio }; };

    // Valores de partida de las guias de mezcla (Music Guy Mixing, Produce Like A Pro, Sweetwater,
    // Sound On Sound): voz con filtro en 80-130 Hz, barro en 200-500 Hz, nasalidad en 800 Hz-1 kHz,
    // presencia en 3-5 kHz y aire en 10 kHz; bombo con peso en 50-80 Hz, caja en 400 Hz y clic en
    // 3,5 kHz; caja con cuerpo en 150-200 Hz y chasquido en 5 kHz; bajo con fondo en 60-100 Hz,
    // barro en 300 Hz y ataque en 700 Hz-2,5 kHz; sibilancia en 5-8 kHz (mujer) y 3-6 kHz (hombre).
    return {
        // ---------------------------------------------------------- Voz
        { "Instrumento/Voz", T ("Limpieza básica"),        bands ({ HP (0, 100, 3), PK (2, 300, -2.5f, 1.2f), HS (6, 10000, 2.0f) }) },
        { "Instrumento/Voz", T ("Presencia"),              bands ({ HP (0, 110, 3), PK (2, 250, -2.0f), PK (4, 4000, 2.5f, 1.0f), HS (6, 12000, 2.5f) }) },
        { "Instrumento/Voz", T ("Sin nasalidad ni barro"), bands ({ HP (0, 120, 3), PK (2, 500, -2.5f, 1.5f), PK (3, 900, -2.0f, 2.0f), HS (6, 10000, 1.5f) }) },
        { "Instrumento/Voz", T ("Aire y sibilancia controlada"),
          bands ({ HP (0, 90, 3), DY (5, 6500, 4.0f, -30, -6, 4), HS (6, 12000, 3.0f) }) },
        // ---------------------------------------------------------- Coros
        { "Instrumento/Coros", T ("Detrás de la voz"),     bands ({ HP (0, 180, 3), PK (2, 400, -3.0f), PK (4, 3500, -2.0f, 1.0f), HS (6, 12000, 2.0f) }) },
        { "Instrumento/Coros", T ("Pared brillante"),      bands ({ HP (0, 150, 3), PK (2, 300, -3.0f), HS (6, 10000, 3.5f) }) },
        { "Instrumento/Coros", T ("Finos y abiertos"),     bands ({ HP (0, 250, 3), MS (3, 1500, -2.0f, 0.5f, 2), HS (6, 9000, 2.5f) }) },
        // ---------------------------------------------------------- Bombo
        { "Instrumento/Bombo", T ("Pegada"),               bands ({ HP (0, 30), PK (1, 60, 3.0f, 1.2f), PK (2, 400, -4.0f, 1.5f), PK (4, 3500, 3.0f, 1.5f), LP (7, 15000, 0) }) },
        { "Instrumento/Bombo", T ("Sitio para el bajo"),   bands ({ HP (0, 30), PK (1, 55, 2.0f, 1.5f), PK (2, 120, -2.5f, 1.5f), PK (3, 400, -3.0f, 1.5f), PK (4, 4000, 2.0f, 1.5f) }) },
        { "Instrumento/Bombo", T ("Clic metálico"),        bands ({ HP (0, 35), PK (2, 350, -5.0f, 1.2f), PK (5, 5000, 5.0f, 1.2f) }) },
        { "Instrumento/Bombo", T ("Redondo (jazz)"),       bands ({ HP (0, 30), PK (1, 80, 2.0f, 0.9f), PK (2, 300, -1.5f), LP (7, 8000, 1) }) },
        // ---------------------------------------------------------- Caja
        { "Instrumento/Caja", T ("Cuerpo y chasquido"),    bands ({ HP (0, 70, 4), PK (1, 200, 2.5f, 1.2f), PK (3, 900, -2.0f, 1.5f), PK (5, 5000, 2.5f, 1.2f), HS (6, 10000, 1.5f) }) },
        { "Instrumento/Caja", T ("Menos cartón"),          bands ({ HP (0, 80, 4), PK (2, 500, -4.0f, 1.8f), PK (5, 5000, 2.0f), LP (7, 15000, 0) }) },
        { "Instrumento/Caja", T ("Bordonero controlado"),  bands ({ HP (0, 70, 4), PK (1, 180, 2.0f), DY (4, 4000, 2.0f, -30, -5, 4) }) },
        { "Instrumento/Caja", T ("Gorda"),                 bands ({ HP (0, 60, 4), PK (1, 160, 4.0f, 1.0f), PK (3, 800, 1.0f, 1.0f), HS (6, 8000, -1.5f) }) },
        // ---------------------------------------------------------- Toms
        { "Instrumento/Toms", T ("Aéreos"),                bands ({ HP (0, 80, 3), PK (1, 350, -2.0f, 1.2f), PK (2, 600, -3.0f, 1.5f), PK (5, 7000, 3.0f, 1.2f), LP (7, 18000, 0) }) },
        { "Instrumento/Toms", T ("Base"),                  bands ({ HP (0, 50, 3), PK (1, 70, 3.0f, 1.2f), PK (2, 400, -4.0f, 1.5f), PK (5, 5000, 3.0f, 1.2f), LP (7, 18000, 0) }) },
        { "Instrumento/Toms", T ("Sin resonancias"),       bands ({ HP (0, 60, 3), DY (2, 400, 3.0f, -28, -6, 4), PK (5, 5000, 2.0f) }) },
        // ---------------------------------------------------------- Overheads y charles
        { "Instrumento/Overheads", T ("Platos abiertos"),  bands ({ HP (0, 200, 2), PK (2, 500, -2.5f, 1.0f), PK (4, 4000, -1.5f, 1.5f), HS (6, 10000, 2.5f) }) },
        { "Instrumento/Overheads", T ("Kit completo"),     bands ({ HP (0, 60, 1), PK (2, 400, -2.0f, 1.0f), HS (6, 12000, 1.5f) }) },
        { "Instrumento/Overheads", T ("Platos menos duros"), bands ({ HP (0, 200, 2), DY (4, 4000, 1.5f, -30, -5, 3), HS (6, 14000, -1.5f) }) },
        { "Instrumento/Overheads", T ("Charles con brillo"), bands ({ HP (0, 150, 3), PK (2, 400, -2.0f), PK (4, 4000, -1.0f, 2.0f), PK (5, 8000, 2.5f, 1.0f) }) },
        // ---------------------------------------------------------- Bus de bateria
        { "Instrumento/Bus de batería", T ("Cuerpo y brillo"), bands ({ LS (1, 60, 1.5f), PK (2, 400, -2.0f, 1.0f), HS (6, 10000, 1.5f) }) },
        { "Instrumento/Bus de batería", T ("Pegada"),      bands ({ HP (0, 30), PK (1, 70, 2.0f, 1.0f), PK (2, 450, -2.0f), PK (4, 4000, 1.5f, 0.8f) }) },
        { "Instrumento/Bus de batería", T ("Menos platos"), bands ({ HP (0, 25), MS (5, 7000, -2.0f, 0.5f, 2) }) },
        // ---------------------------------------------------------- Bajo
        { "Instrumento/Bajo", T ("Definición"),            bands ({ HP (0, 35, 3), PK (1, 100, 1.5f, 1.0f), PK (2, 300, -3.0f, 0.8f), PK (3, 700, 2.0f, 1.5f), PK (4, 2500, 2.0f, 1.5f) }) },
        { "Instrumento/Bajo", T ("Sitio para el bombo"),   bands ({ HP (0, 30, 3), PK (1, 60, -2.0f, 1.5f), PK (2, 100, 2.0f, 1.2f), PK (3, 300, -2.5f, 0.8f) }) },
        { "Instrumento/Bajo", T ("Presencia (se oye en el móvil)"), bands ({ HP (0, 35, 3), PK (2, 250, -2.0f), PK (4, 1200, 3.0f, 1.0f), PK (5, 5000, 2.0f), LP (7, 7000, 1) }) },
        { "Instrumento/Bajo", T ("Sub controlado"),        bands ({ HP (0, 28, 4), DY (1, 50, 1.0f, -20, -4, 3), PK (2, 250, -2.0f) }) },
        // ---------------------------------------------------------- Guitarra electrica
        { "Instrumento/Guitarra eléctrica", T ("Sitio en la mezcla"), bands ({ HP (0, 100, 2), PK (2, 400, -2.5f, 1.2f), PK (4, 2000, 2.0f, 1.0f), LP (7, 12000, 0) }) },
        { "Instrumento/Guitarra eléctrica", T ("Distorsionada"), bands ({ HP (0, 120, 3), PK (2, 300, -2.0f), PK (4, 4000, -2.0f, 2.0f), LP (7, 6000, 1) }) },
        { "Instrumento/Guitarra eléctrica", T ("Limpia y brillante"), bands ({ HP (0, 100, 2), PK (2, 350, -1.5f), HS (6, 8000, 2.5f) }) },
        { "Instrumento/Guitarra eléctrica", T ("Solo al frente"), bands ({ HP (0, 150, 2), PK (3, 1000, 2.0f, 0.8f), PK (4, 2500, 2.0f, 1.0f), LP (7, 9000, 1) }) },
        // ---------------------------------------------------------- Guitarra acustica
        { "Instrumento/Guitarra acústica", T ("Brillante sin retumbe"),
          bands ({ HP (0, 80, 4), PK (1, 180, -3.0f, 1.2f), DY (4, 2000, 2.0f, -28, -4, 3), HS (6, 10000, 2.5f) }) },
        { "Instrumento/Guitarra acústica", T ("Rasgueo con bajo"), bands ({ HP (0, 200, 4), PK (2, 300, -2.5f), PK (4, 3500, 2.0f, 0.7f), HS (6, 10000, 2.0f) }) },
        { "Instrumento/Guitarra acústica", T ("Sola (con cuerpo)"), bands ({ HP (0, 70, 3), PK (1, 120, 1.5f), PK (2, 400, -2.0f), PK (5, 10000, 2.0f, 0.8f) }) },
        // ---------------------------------------------------------- Piano
        { "Instrumento/Piano", T ("Claro"),                bands ({ HP (0, 40), PK (2, 380, -2.0f, 1.0f), PK (5, 5000, 1.5f, 0.8f), HS (6, 12000, 1.5f) }) },
        { "Instrumento/Piano", T ("Pop (en la mezcla)"),   bands ({ HP (0, 100, 3), PK (2, 300, -3.0f), PK (4, 2500, -1.5f, 1.5f), PK (5, 10000, 2.5f, 0.8f) }) },
        { "Instrumento/Piano", T ("Lleno (solo)"),         bands ({ HP (0, 30), PK (1, 120, 2.0f, 1.0f), PK (2, 400, -1.5f), HS (6, 12000, 1.0f) }, { lin }) },
        // ---------------------------------------------------------- Teclados y sintes
        { "Instrumento/Teclados y sintes", T ("Pad que se aparta"), bands ({ HP (0, 200, 3), MS (3, 2500, -2.5f, 0.5f, 3), HS (6, 10000, -1.5f) }) },
        { "Instrumento/Teclados y sintes", T ("Lead que corta"), bands ({ HP (0, 150, 3), PK (2, 400, -2.0f), PK (4, 3000, 2.5f, 1.0f) }) },
        { "Instrumento/Teclados y sintes", T ("Bajo sinte"),     bands ({ HP (0, 25, 4), PK (1, 55, 2.0f), PK (2, 250, -2.5f), LP (7, 5000, 2) }) },
        // ---------------------------------------------------------- Cuerdas
        { "Instrumento/Cuerdas", T ("Seda"),               bands ({ HP (0, 60, 2), PK (4, 3000, -1.5f, 1.0f), HS (6, 12000, 2.0f) }) },
        { "Instrumento/Cuerdas", T ("Menos rasposo"),      bands ({ HP (0, 60, 2), DY (4, 3000, 1.5f, -30, -5, 3), LP (7, 14000, 0) }) },
        { "Instrumento/Cuerdas", T ("Cuerpo (cellos)"),    bands ({ HP (0, 50, 2), PK (1, 150, 2.0f), PK (2, 400, -1.5f) }) },
        // ---------------------------------------------------------- Metales
        { "Instrumento/Metales", T ("Brillo sin dureza"),  bands ({ HP (0, 100, 2), PK (2, 300, -2.0f), DY (4, 2500, 1.5f, -28, -5, 3), HS (6, 10000, 1.5f) }) },
        { "Instrumento/Metales", T ("Sección al frente"),  bands ({ HP (0, 120, 2), PK (3, 1200, 2.0f, 0.8f), PK (4, 3000, 1.0f) }) },
        { "Instrumento/Metales", T ("Saxo cálido"),        bands ({ HP (0, 80, 2), PK (1, 200, 1.5f), PK (4, 3000, -2.0f, 1.5f), HS (6, 10000, 1.0f) }) },

        // -------------------------------------------------------------- Tarea
        { "Tarea/Máster", T ("Toque de aire"),             bands ({ HP (0, 25, 0), HS (6, 12000, 1.0f) }, { lin }) },
        { "Tarea/Máster", T ("Laterales abiertos (M/S)"),
          bands ({ { 0, BT::LowCut, 120, 0, 0.707f, 0, PL::Side }, { 6, BT::HighShelf, 8000, 2.0f, 0.707f, 1, PL::Side } }, { lin }) },
        { "Tarea/Máster", T ("Graves en mono (M/S)"),     bands ({ { 0, BT::LowCut, 150, 0, 0.707f, 3, PL::Side } }, { lin }) },
        { "Tarea/Máster", T ("Medios más limpios"),        bands ({ MS (2, 400, -1.0f, 0.6f, 2) }, { lin }) },
        { "Tarea/Limpiar", T ("Corte de graves a 80 Hz"),  bands ({ HP (0, 80) }) },
        { "Tarea/Limpiar", T ("Quitar barro"),             bands ({ PK (2, 300, -3.0f) }) },
        { "Tarea/Limpiar", T ("Quitar cartón"),            bands ({ PK (2, 500, -3.0f, 1.5f) }) },
        { "Tarea/Limpiar", T ("Zumbido de 50 Hz"),         bands ({ { 1, BT::Notch, 50, 0, 8.0f }, { 2, BT::Notch, 100, 0, 8.0f }, { 3, BT::Notch, 150, 0, 8.0f } }) },
        { "Tarea/Limpiar", T ("Zumbido de 60 Hz"),         bands ({ { 1, BT::Notch, 60, 0, 8.0f }, { 2, BT::Notch, 120, 0, 8.0f }, { 3, BT::Notch, 180, 0, 8.0f } }) },
        { "Tarea/Brillo", T ("Aire"),                      bands ({ HS (6, 12000, 3.0f) }) },
        { "Tarea/Brillo", T ("Presencia ancha (meseta)"),  bands ({ MS (4, 4000, 2.0f, 0.5f, 2) }) },
        { "Tarea/Cuerpo", T ("Calidez"),                   bands ({ LS (1, 200, 2.0f) }) },
        { "Tarea/Cuerpo", T ("Medios graves (meseta)"),    bands ({ MS (2, 250, 2.0f, 0.6f, 2) }) },
        { "Tarea/Control", T ("Dureza 2-5 kHz (dinámica)"), bands ({ DY (4, 3200, 2.0f, -28, -5, 4) }) },
        { "Tarea/Control", T ("Sibilancia de hombre (dinámica)"), bands ({ DY (5, 4500, 3.0f, -30, -6, 4) }) },
        { "Tarea/Control", T ("Sibilancia de mujer (dinámica)"), bands ({ DY (5, 6500, 3.0f, -30, -6, 4) }) },
        { "Tarea/Efecto", T ("Teléfono"),                  bands ({ HP (0, 400), PK (3, 1500, 6.0f), LP (7, 3000) }) },
        { "Tarea/Efecto", T ("Radio AM"),                  bands ({ HP (0, 250, 3), PK (3, 1200, 4.0f, 0.8f), LP (7, 4500, 3) }) },
        { "Tarea/Efecto", T ("Al otro lado de la pared"),  bands ({ LS (1, 150, 3.0f), LP (7, 900, 3) }) },
    };
}

} // namespace heq::presets
