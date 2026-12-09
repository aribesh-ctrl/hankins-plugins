#pragma once

// ============================================================================
//  LinkHub.h - Instancias que se hablan entre si (dentro del mismo DAW).
//
//  Cada instancia de un plugin ocupa un hueco y publica sucesos con la hora de
//  la linea de tiempo del DAW (en muestras). Las demas instancias del mismo
//  grupo los leen. No se envia audio, solo instantes y niveles, sin bloqueos.
//
//  Como el DAW procesa las pistas en un orden que no conocemos, nadie toma
//  decisiones instantaneas con los datos de otra pista: se usan para aprender
//  (con unos milisegundos de margen), y lo aprendido se aplica despues.
// ============================================================================

#include <atomic>
#include <array>
#include <cstdint>

namespace hs
{
class LinkHub
{
public:
    static constexpr int kSlots = 64, kRing = 256;

    static LinkHub& get() { static LinkHub hub; return hub; }

    int acquire()
    {
        for (int i = 0; i < kSlots; ++i)
        {
            bool expected = false;
            if (slots[(size_t) i].used.compare_exchange_strong (expected, true))
            {
                auto& s = slots[(size_t) i];
                s.group = 0; s.write = 0;
                for (auto& o : s.onsets) o.store (INT64_MIN);
                return i;
            }
        }
        return -1;
    }
    void release (int slot) { if (valid (slot)) { slots[(size_t) slot].group = 0; slots[(size_t) slot].used = false; } }
    void setGroup (int slot, int group) { if (valid (slot)) slots[(size_t) slot].group = group; }

    // Un golpe de verdad del tambor de esta instancia, en muestras de la linea de tiempo
    void publish (int slot, int64_t t)
    {
        if (! valid (slot)) return;
        auto& s = slots[(size_t) slot];
        const int w = s.write.load (std::memory_order_relaxed);
        s.onsets[(size_t) w].store (t, std::memory_order_relaxed);
        s.write.store ((w + 1) % kRing, std::memory_order_release);
    }

    // Otra instancia del mismo grupo tuvo un golpe a +-tol muestras de t?
    bool otherHitNear (int slot, int group, int64_t t, int64_t tol) const
    {
        if (group <= 0) return false;
        for (int i = 0; i < kSlots; ++i)
        {
            if (i == slot) continue;
            const auto& s = slots[(size_t) i];
            if (! s.used.load() || s.group.load() != group) continue;
            for (const auto& o : s.onsets)
            {
                const int64_t v = o.load (std::memory_order_relaxed);
                if (v != INT64_MIN && v >= t - tol && v <= t + tol) return true;
            }
        }
        return false;
    }

    int countInGroup (int group) const
    {
        int n = 0;
        if (group > 0) for (const auto& s : slots) if (s.used.load() && s.group.load() == group) ++n;
        return n;
    }

private:
    bool valid (int slot) const { return slot >= 0 && slot < kSlots; }
    struct Slot
    {
        std::atomic<bool> used { false };
        std::atomic<int> group { 0 }, write { 0 };
        std::array<std::atomic<int64_t>, kRing> onsets;
    };
    std::array<Slot, kSlots> slots;
};
// ============================================================================
//  KeyHub: senal de clave compartida (para comprimir una pista con lo que suena
//  en otra sin rutear sidechain). Una instancia "envia" su entrada en mono a un
//  grupo; las que "escuchan" ese grupo la leen por la hora de la linea de tiempo.
//  Si el DAW procesa antes a la que escucha, lee el bloque anterior (como mucho
//  un bufer tarde): para ataques precisos, usa el lookahead.
// ============================================================================
class KeyHub
{
public:
    static constexpr int kGroups = 4, kSize = 1 << 16, kMask = kSize - 1;
    static KeyHub& get() { static KeyHub hub; return hub; }

    void write (int group, int64_t t0, const float* x, int n)
    {
        if (group < 1 || group > kGroups) return;
        auto& gr = groups[(size_t) group - 1];
        for (int i = 0; i < n; ++i) gr.ring[(size_t) ((t0 + i) & kMask)] = x[i];
        gr.written.store (t0 + n, std::memory_order_release);
    }
    // Retraso (en muestras) que hay que aplicar para leer [t0, t0+n) ya escrito
    int64_t lagFor (int group, int64_t t0, int n) const
    {
        if (group < 1 || group > kGroups) return -1;
        const int64_t w = groups[(size_t) group - 1].written.load (std::memory_order_acquire);
        if (w == INT64_MIN) return -1;
        const int64_t lag = (t0 + n) - w;
        return lag < 0 ? 0 : (lag > kSize / 2 ? -1 : lag);
    }
    float read (int group, int64_t t) const { return groups[(size_t) group - 1].ring[(size_t) (t & kMask)]; }

private:
    struct Group { std::array<float, kSize> ring {}; std::atomic<int64_t> written { INT64_MIN }; };
    std::array<Group, kGroups> groups;
};
} // namespace hs
