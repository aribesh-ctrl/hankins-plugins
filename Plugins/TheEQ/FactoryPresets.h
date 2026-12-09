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

    return {
        // ---------------------------------------------------------- Instrumento
        { "Instrumento/Voz", T ("Limpieza básica"),
          bands ({ { 0, BT::LowCut, 80, 0, 0.707f, 1 }, { 2, BT::Bell, 300, -2.5f, 1.2f }, { 6, BT::HighShelf, 10000, 2.0f, 0.707f } }) },
        { "Instrumento/Voz", T ("Presencia"),
          bands ({ { 0, BT::LowCut, 90, 0, 0.707f, 1 }, { 2, BT::Bell, 250, -2.0f, 1.0f }, { 4, BT::Bell, 3500, 2.5f, 1.2f }, { 6, BT::HighShelf, 12000, 2.5f, 0.707f } }) },
        { "Instrumento/Voz", T ("Aire y sibilantes controladas"),
          bands ({ { 0, BT::LowCut, 80, 0, 0.707f, 1 }, { 5, BT::Bell, 6500, 0.0f, 4.0f, 1, PL::Stereo, true, -30, -6, 4 }, { 6, BT::HighShelf, 12000, 3.0f, 0.707f } }) },
        { "Instrumento/Voz", T ("Cálida y cercana"),
          bands ({ { 0, BT::LowCut, 70, 0, 0.707f, 1 }, { 1, BT::LowShelf, 180, 1.5f, 0.707f }, { 4, BT::Bell, 2800, -1.5f, 1.5f }, { 6, BT::HighShelf, 11000, 1.0f, 0.707f } }) },
        { "Instrumento/Bombo", T ("Pegada"),
          bands ({ { 0, BT::LowCut, 30, 0, 0.707f, 1 }, { 1, BT::Bell, 60, 3.0f, 1.2f }, { 2, BT::Bell, 400, -4.0f, 1.5f }, { 4, BT::Bell, 4000, 3.0f, 1.5f } }) },
        { "Instrumento/Caja", T ("Cuerpo y chasquido"),
          bands ({ { 0, BT::LowCut, 80, 0, 0.707f, 1 }, { 1, BT::Bell, 200, 2.5f, 1.2f }, { 3, BT::Bell, 900, -2.0f, 1.5f }, { 5, BT::Bell, 5000, 2.5f, 1.2f }, { 6, BT::HighShelf, 10000, 1.5f, 0.707f } }) },
        { "Instrumento/Overheads", T ("Platos abiertos"),
          bands ({ { 0, BT::LowCut, 150, 0, 0.707f, 1 }, { 2, BT::Bell, 400, -2.5f, 1.0f }, { 6, BT::HighShelf, 10000, 2.5f, 0.707f } }) },
        { "Instrumento/Bajo", T ("Definición"),
          bands ({ { 0, BT::LowCut, 35, 0, 0.707f, 1 }, { 1, BT::Bell, 70, 2.0f, 1.0f }, { 2, BT::Bell, 250, -3.0f, 1.2f }, { 3, BT::Bell, 700, 2.0f, 1.5f }, { 4, BT::Bell, 2500, 2.0f, 1.5f } }) },
        { "Instrumento/Guitarra eléctrica", T ("Sitio en la mezcla"),
          bands ({ { 0, BT::LowCut, 90, 0, 0.707f, 1 }, { 2, BT::Bell, 400, -2.5f, 1.2f }, { 4, BT::Bell, 3000, 2.0f, 1.0f }, { 7, BT::HighCut, 12000, 0, 0.707f, 0 } }) },
        { "Instrumento/Guitarra acústica", T ("Brillante sin retumbe"),
          bands ({ { 0, BT::LowCut, 80, 0, 0.707f, 1 }, { 1, BT::Bell, 180, -3.0f, 1.2f }, { 4, BT::Bell, 2000, 0.0f, 2.0f, 1, PL::Stereo, true, -28, -4, 3 }, { 6, BT::HighShelf, 10000, 2.5f, 0.707f } }) },
        { "Instrumento/Piano", T ("Claro"),
          bands ({ { 0, BT::LowCut, 40, 0, 0.707f, 1 }, { 2, BT::Bell, 300, -2.0f, 1.0f }, { 5, BT::Bell, 5000, 1.5f, 0.8f }, { 6, BT::HighShelf, 12000, 1.5f, 0.707f } }) },
        { "Instrumento/Bus de batería", T ("Cuerpo y brillo"),
          bands ({ { 1, BT::LowShelf, 60, 1.5f, 0.707f }, { 2, BT::Bell, 400, -2.0f, 1.0f }, { 6, BT::HighShelf, 10000, 1.5f, 0.707f } }) },
        { "Instrumento/Máster", T ("Toque de aire"),
          bands ({ { 0, BT::LowCut, 25, 0, 0.707f, 0 }, { 6, BT::HighShelf, 12000, 1.0f, 0.707f } }, { lin }) },
        { "Instrumento/Máster", T ("Laterales abiertos (M/S)"),
          bands ({ { 0, BT::LowCut, 120, 0, 0.707f, 0, PL::Side }, { 6, BT::HighShelf, 8000, 2.0f, 0.707f, 1, PL::Side } }, { lin }) },

        // ------------------------------------------------------------- Estilo
        { "Estilo/Pop", T ("Brillo moderno"),
          bands ({ { 0, BT::LowCut, 30, 0, 0.707f, 1 }, { 1, BT::LowShelf, 80, 1.0f, 0.707f }, { 2, BT::Bell, 300, -1.5f, 1.0f }, { 6, BT::HighShelf, 10000, 2.5f, 0.707f } }) },
        { "Estilo/Rock", T ("Medios al frente"),
          bands ({ { 2, BT::Bell, 250, -1.5f, 1.0f }, { 3, BT::Bell, 1200, 1.5f, 0.8f }, { 6, BT::HighShelf, 9000, 1.0f, 0.707f } }) },
        { "Estilo/Urbano", T ("Grave profundo"),
          bands ({ { 1, BT::LowShelf, 60, 2.5f, 0.707f }, { 2, BT::Bell, 250, -2.0f, 1.0f }, { 6, BT::HighShelf, 12000, 1.5f, 0.707f } }) },
        { "Estilo/Electrónica", T ("Sub controlado"),
          bands ({ { 0, BT::LowCut, 25, 0, 0.707f, 1 }, { 1, BT::Bell, 50, 0.0f, 1.0f, 1, PL::Stereo, true, -20, -4, 3 }, { 6, BT::HighShelf, 10000, 2.0f, 0.707f } }) },
        { "Estilo/Acústico", T ("Natural"),
          bands ({ { 0, BT::LowCut, 40, 0, 0.707f, 0 }, { 2, BT::Bell, 200, -1.0f, 0.8f }, { 6, BT::HighShelf, 12000, 1.0f, 0.707f } }, { lin }) },

        // -------------------------------------------------------------- Tarea
        { "Tarea/Limpiar", T ("Corte de graves a 80 Hz"),   bands ({ { 0, BT::LowCut, 80, 0, 0.707f, 1 } }) },
        { "Tarea/Limpiar", T ("Quitar barro"),               bands ({ { 2, BT::Bell, 300, -3.0f, 1.0f } }) },
        { "Tarea/Limpiar", T ("Zumbido de 50 Hz"),
          bands ({ { 1, BT::Notch, 50, 0, 8.0f }, { 2, BT::Notch, 100, 0, 8.0f }, { 3, BT::Notch, 150, 0, 8.0f } }) },
        { "Tarea/Brillo", T ("Aire"),                        bands ({ { 6, BT::HighShelf, 12000, 3.0f, 0.707f } }) },
        { "Tarea/Cuerpo", T ("Calidez"),                     bands ({ { 1, BT::LowShelf, 200, 2.0f, 0.707f } }) },
        { "Tarea/Control", T ("Dureza 2-5 kHz (dinámica)"),
          bands ({ { 4, BT::Bell, 3200, 0.0f, 2.0f, 1, PL::Stereo, true, -28, -5, 4 } }) },
        { "Tarea/Efecto", T ("Teléfono"),
          bands ({ { 0, BT::LowCut, 400, 0, 0.707f, 1 }, { 3, BT::Bell, 1500, 6.0f, 1.0f }, { 7, BT::HighCut, 3000, 0, 0.707f, 1 } }) },
    };
}

} // namespace heq::presets
