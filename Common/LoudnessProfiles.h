#pragma once

// ============================================================================
//  Perfiles de medicion de Caja Negra (medidor de sonoridad).
//  Valores revisados el 8 de diciembre de 2026. Las plataformas cambian sus
//  normas: conviene revisarlos antes de cada entrega importante.
//
//  Hay dos tipos de perfil:
//   * Normalizacion (streaming de musica): la plataforma sube o baja el tema
//     al reproducirlo. No "suspende", pero si pasas del objetivo te bajan.
//   * Entrega (TV, Netflix, cine): especificacion que hay que cumplir para
//     que acepten el archivo.
// ============================================================================

#include <juce_core/juce_core.h>
#include <vector>
#include <optional>
#include <cmath>

namespace hs::loudness
{
inline juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

enum class Kind { Normalization, Delivery };
enum class Gate { Program, Dialogue, LeqM };
enum class Status { Ok, Warning, Fail };

struct Profile
{
    juce::String group, name;
    Kind kind = Kind::Normalization;
    double target = -14.0;            // LUFS / LKFS (o Leq(m) dB en cine)
    double tolLow = 1.0, tolHigh = 1.0;
    double maxTruePeak = -1.0;        // dBTP
    std::optional<double> maxTruePeakIfLoud;     // Spotify: -2 dBTP si pasas de -14 LUFS
    std::optional<double> maxShortTerm;          // LUFS (EBU R128 contenidos cortos)
    std::optional<double> maxLRA;                // LU
    Gate gate = Gate::Program;
    bool turnsUpQuiet = true;         // false: la plataforma no sube los temas flojos
    juce::String measurement, note;
};

inline std::vector<Profile> profiles()
{
    using K = Kind;
    using G = Gate;
    std::vector<Profile> p;

    // --- Streaming de musica (normalizacion) ------------------------------
    p.push_back ({ "Streaming", "Spotify",      K::Normalization, -14, 1, 1, -1.0, -2.0, {}, {}, G::Program, true,
                   "ITU-R BS.1770 integrada", U ("Si el máster pasa de -14 LUFS, deja el true peak por debajo de -2 dBTP") });
    p.push_back ({ "Streaming", "Apple Music",  K::Normalization, -16, 1, 1, -1.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 integrada", "Sound Check (el oyente puede desactivarlo)" });
    p.push_back ({ "Streaming", "YouTube",      K::Normalization, -14, 1, 1, -1.0, {}, {}, {}, G::Program, false,
                   "ITU-R BS.1770 integrada", "Baja los temas fuertes, pero no sube los flojos" });
    p.push_back ({ "Streaming", "Amazon Music", K::Normalization, -14, 1, 1, -2.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 integrada", "Amazon no publica cifra: -14 es el valor observado; true peak prudente a -2 dBTP" });
    p.push_back ({ "Streaming", "TIDAL",        K::Normalization, -14, 1, 1, -1.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 integrada", U ("Normalización por álbum") });
    p.push_back ({ "Streaming", "Deezer",       K::Normalization, -15, 1, 1, -1.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 integrada", "" });

    // --- Plataformas de video (entrega) ----------------------------------
    p.push_back ({ U ("Plataformas de vídeo"), "Netflix", K::Delivery, -27, 2, 2, -2.0, {}, {}, {}, G::Dialogue, true,
                   U ("ITU-R BS.1770-1 con puerta de diálogo"), "Mezcla de campo cercano a 79 u 82 dB SPL de referencia" });
    p.push_back ({ U ("Plataformas de vídeo"), "Disney+", K::Delivery, -27, 2, 2, -2.0, {}, {}, {}, G::Dialogue, true,
                   U ("Puerta de diálogo"), U ("-24 LUFS de programa si apenas hay diálogo") });

    // --- Television (entrega) --------------------------------------------
    p.push_back ({ "TV", "Europa (EBU R128)", K::Delivery, -23, 0.5, 0.5, -1.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 / EBU Tech 3341", "Tolerancia de +-1 LU en directo" });
    p.push_back ({ "TV", "Europa (EBU R128) - anuncios y promos", K::Delivery, -23, 0.5, 0.5, -1.0, {}, -18.0, {}, G::Program, true,
                   "ITU-R BS.1770 / EBU R128 s1", U ("Contenidos cortos: sonoridad a corto plazo máxima -18 LUFS") });
    p.push_back ({ "TV", "EE. UU. (ATSC A/85)", K::Delivery, -24, 2, 2, -2.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 (LKFS)", "Obligatorio en anuncios por la ley CALM" });
    p.push_back ({ "TV", U ("Japón (ARIB TR-B32)"), K::Delivery, -24, 1, 1, -1.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 (LKFS)", "" });
    p.push_back ({ "TV", "Australia (OP-59)", K::Delivery, -24, 1, 1, -2.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 (LKFS)", "" });

    // --- Cine -------------------------------------------------------------
    p.push_back ({ "Cine", U ("Tráiler (TASA)"), K::Delivery, 85, 99, 0, -1.0, {}, {}, {}, G::LeqM, true,
                   U ("Leq(m) del tráiler completo, sala calibrada a 85 dBC"), U ("Máximo 85 dB Leq(m); no es un objetivo, es un techo") });
    p.push_back ({ "Cine", "Anuncio de cine", K::Delivery, 82, 99, 0, -1.0, {}, {}, {}, G::LeqM, true,
                   "Leq(m)", U ("Máximo 82 dB Leq(m)") });
    p.push_back ({ "Cine", "Largometraje (referencia)", K::Delivery, -27, 99, 0, -1.0, {}, {}, {}, G::Dialogue, true,
                   "Sala calibrada a 85 dBC (Dolby 7)", U ("No hay norma de sonoridad oficial: -27 LUFS de diálogo como referencia propuesta") });

    // --- Otros ------------------------------------------------------------
    p.push_back ({ "Otros", "Podcast (Apple / Spotify)", K::Normalization, -16, 1, 1, -1.0, {}, {}, {}, G::Program, true,
                   "ITU-R BS.1770 integrada", "Spotify recomienda -14 LUFS para podcasts" });

    return p;
}

// ----------------------------------------------------------------------------
//  Comprobacion: ¿encaja lo que estoy produciendo?
// ----------------------------------------------------------------------------
struct Measurement
{
    double integrated = -100.0;    // LUFS (de dialogo si el perfil lo pide) o Leq(m)
    double truePeak = -100.0;      // dBTP
    double maxShortTerm = -100.0;  // LUFS
    double lra = 0.0;              // LU
};

struct Verdict
{
    Status overall = Status::Ok;
    juce::StringArray lines;       // mensajes en espanol para la interfaz
    double platformGain = 0.0;     // lo que la plataforma subira (+) o bajara (-)
};

inline Verdict evaluate (const Profile& p, const Measurement& m)
{
    Verdict v;
    auto raise = [&] (Status s) { if ((int) s > (int) v.overall) v.overall = s; };
    auto fmt = [] (double x) { return [&] { double q = std::round (x * 10.0) / 10.0; if (q == 0.0) q = 0.0; return juce::String (q, 1).replaceCharacter ('.', ','); }(); };

    // Sonoridad
    const double diff = m.integrated - p.target;
    if (p.gate == Gate::LeqM || p.tolLow > 50.0)
    {
        if (m.integrated > p.target) { raise (Status::Fail); v.lines.add (U ("Supera el máximo de ") + fmt (p.target) + " en " + fmt (diff) + " dB"); }
        else v.lines.add (U ("Sonoridad dentro del máximo (") + fmt (m.integrated) + ")");
    }
    else if (p.kind == Kind::Normalization)
    {
        v.platformGain = diff > 0 ? -diff : (p.turnsUpQuiet ? -diff : 0.0);
        if (diff > p.tolHigh)
        {
            raise (Status::Warning);
            v.lines.add (p.name + U (" bajará el tema ") + fmt (diff) + " dB: ese volumen extra no se aprovecha");
        }
        else if (diff < -p.tolLow)
        {
            raise (Status::Warning);
            v.lines.add (p.turnsUpQuiet ? p.name + U (" subirá el tema ") + fmt (-diff) + " dB (si el true peak lo permite)"
                                        : p.name + U (" no sube los temas flojos: sonará ") + fmt (-diff) + " dB por debajo");
        }
        else v.lines.add ("Sonoridad en objetivo (" + fmt (m.integrated) + " LUFS)");
    }
    else
    {
        if (diff > p.tolHigh || diff < -p.tolLow)
        {
            raise (Status::Fail);
            v.lines.add ("Fuera de norma: " + fmt (m.integrated) + " frente a " + fmt (p.target) + U (" ±") + fmt (p.tolHigh) + " LU");
        }
        else v.lines.add ("Sonoridad dentro de norma (" + fmt (m.integrated) + ")");
    }

    // True peak
    double tpLimit = p.maxTruePeak;
    if (p.maxTruePeakIfLoud && m.integrated > p.target) tpLimit = *p.maxTruePeakIfLoud;
    if (m.truePeak > tpLimit)
    {
        raise (p.kind == Kind::Delivery ? Status::Fail : Status::Warning);
        v.lines.add ("True peak " + fmt (m.truePeak) + U (" dBTP: supera el máximo de ") + fmt (tpLimit) + " dBTP");
    }
    else v.lines.add ("True peak correcto (" + fmt (m.truePeak) + " dBTP)");

    // Sonoridad a corto plazo y rango
    if (p.maxShortTerm && m.maxShortTerm > *p.maxShortTerm)
    {
        raise (Status::Fail);
        v.lines.add ("Sonoridad a corto plazo " + fmt (m.maxShortTerm) + " LUFS: supera " + fmt (*p.maxShortTerm));
    }
    if (p.maxLRA && m.lra > *p.maxLRA)
    {
        raise (Status::Warning);
        v.lines.add ("Rango de sonoridad " + fmt (m.lra) + " LU: mayor de lo recomendado (" + fmt (*p.maxLRA) + ")");
    }
    return v;
}

} // namespace hs::loudness
