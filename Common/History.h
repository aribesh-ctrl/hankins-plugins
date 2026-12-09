#pragma once

// ============================================================================
//  History.h - Deshacer / rehacer y comparacion A/B, comunes a toda la coleccion.
//
//  - Deshacer: cada vez que se suelta un mando (fin de gesto) se guarda como
//    estaba antes. La automatizacion del DAW no envia gestos, asi que no llena
//    el historial. Cargar un preset cuenta como un solo paso.
//  - A/B: dos memorias. Al pasar de A a B se guarda lo que hay en A y se pone
//    lo de B (la primera vez, B empieza igual que A). "Copiar" pone en la otra
//    memoria el ajuste actual.
//  Bypass, auto-ganancia, delta, fase, canal y calidad no entran: son de
//  escucha, no del sonido.
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>

namespace hs
{
class ParamHistory : private juce::AudioProcessorListener
{
public:
    using Snapshot = std::vector<std::pair<juce::String, float>>;   // id -> valor normalizado

    ParamHistory (juce::AudioProcessor& p, std::function<bool (const juce::String&)> excluded)
        : proc (p), isExcluded (std::move (excluded)) { proc.addListener (this); }
    ~ParamHistory() override { proc.removeListener (this); }

    // --- Deshacer / rehacer ----------------------------------------------------
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo() { if (canUndo()) { redoStack.push_back (capture()); restore (undoStack.back()); undoStack.pop_back(); } }
    void redo() { if (canRedo()) { undoStack.push_back (capture()); restore (redoStack.back()); redoStack.pop_back(); } }

    // Antes de un cambio que no viene de un mando (cargar un preset, A/B)
    void checkpoint() { if (applying == 0) push (capture()); }
    // Cambios en bloque (cargar un preset): un solo paso de deshacer
    void beginBatch() { checkpoint(); ++applying; }
    void endBatch()   { applying = juce::jmax (0, applying - 1); if (onChange) onChange(); }

    // --- A/B ---------------------------------------------------------------------
    int abSlot() const { return slot; }
    void switchTo (int s)
    {
        if (s == slot) return;
        checkpoint();
        ab[(size_t) slot] = capture();
        if (ab[(size_t) s].empty()) ab[(size_t) s] = ab[(size_t) slot];
        restore (ab[(size_t) s]);
        slot = s;
    }
    void copyToOther() { ab[(size_t) (1 - slot)] = capture(); }

    std::function<void()> onChange;   // para refrescar los botones

private:
    Snapshot capture() const
    {
        Snapshot s;
        for (auto* p : proc.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (! isExcluded (r->paramID)) s.emplace_back (r->paramID, r->getValue());
        return s;
    }
    void restore (const Snapshot& s)
    {
        ++applying;
        for (auto* p : proc.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                for (auto& [id, v] : s)
                    if (id == r->paramID && std::abs (r->getValue() - v) > 1.0e-7f)
                    { r->beginChangeGesture(); r->setValueNotifyingHost (v); r->endChangeGesture(); break; }
        --applying;
        if (onChange) onChange();
    }
    void push (Snapshot s)
    {
        if (! undoStack.empty() && undoStack.back() == s) return;
        undoStack.push_back (std::move (s));
        if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
        redoStack.clear();
        if (onChange) onChange();
    }

    // Gestos de los mandos (llegan desde la interfaz)
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) override
    {
        if (applying > 0 || ! isUserParam (index)) return;
        if (openGestures++ == 0) before = capture();
    }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int index) override
    {
        if (applying > 0 || ! isUserParam (index) || openGestures == 0) return;
        if (--openGestures == 0 && before != capture()) push (before);
    }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}

    bool isUserParam (int index) const
    {
        auto params = proc.getParameters();
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (params[index])) return ! isExcluded (r->paramID);
        return false;
    }

    juce::AudioProcessor& proc;
    std::function<bool (const juce::String&)> isExcluded;
    std::vector<Snapshot> undoStack, redoStack;
    Snapshot before;
    std::array<Snapshot, 2> ab;
    int slot = 0, applying = 0, openGestures = 0;
};
} // namespace hs
