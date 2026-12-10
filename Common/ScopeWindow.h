#pragma once

// ============================================================================
//  ScopeWindow.h
//  Ventana de tiempo de las formas de onda (Altitud, Axial...): 3, 6, 12 o
//  30 s, 6 s por defecto. El historial del procesador guarda tramas (maximos
//  de entrada, salida y reduccion cada pocas muestras); la pantalla junta las
//  tramas que caen en cada columna de pixeles tomando el maximo, asi un pico
//  corto nunca desaparece al alejar la vista.
//  La eleccion se guarda en el estado del plugin (no es un parametro: no se
//  automatiza ni cambia el sonido).
// ============================================================================

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include <array>
#include "Theme.h"

namespace hs
{
class ScopeWindowSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr std::array<int, 4> options { 3, 6, 12, 30 };
    static constexpr int defaultSeconds = 6;

    explicit ScopeWindowSelector (juce::ValueTree s) : state (std::move (s))
    {
        setTooltip (juce::String::fromUTF8 ("Segundos de audio que se ven en la forma de onda"));
        setRepaintsOnMouseActivity (true);
    }

    int seconds() const
    {
        const int v = (int) state.getProperty ("scopeSeconds", defaultSeconds);
        for (int o : options) if (o == v) return v;
        return defaultSeconds;
    }

    void paint (juce::Graphics& g) override
    {
        namespace theme = heq::theme;
        const int cur = seconds();
        auto r = getLocalBounds().toFloat();
        const float w = r.getWidth() / (float) options.size();
        g.setFont (theme::font (9.5f, 700, 0.06f));
        for (size_t i = 0; i < options.size(); ++i)
        {
            auto c = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (1.5f, 0.5f);
            const bool on = options[i] == cur;
            g.setColour (theme::paper.withAlpha (on ? 0.85f : 0.12f));
            g.fillRoundedRectangle (c, c.getHeight() * 0.5f);
            g.setColour (on ? theme::displayBottom() : theme::paper.withAlpha (0.75f));
            g.drawText (juce::String (options[i]) + " s", c, juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = juce::jlimit (0, (int) options.size() - 1, (int) (e.position.x / ((float) getWidth() / (float) options.size())));
        state.setProperty ("scopeSeconds", options[(size_t) i], nullptr);
        repaint();
        if (auto* p = getParentComponent()) p->repaint();
    }

private:
    juce::ValueTree state;
};

// Recorre las columnas de la vista de la mas nueva (0, a la derecha) a la mas antigua.
// Ring: array de tramas con campos in/out/gr; w: proxima posicion de escritura.
// fn (columna, inMax, outMax, grMax)
template <typename Ring, typename Fn>
inline void forEachScopeColumn (const Ring& ring, int w, double seconds, double sampleRate, int frameLen, int columns, Fn&& fn)
{
    const int N = (int) ring.size();
    const int wanted = juce::jlimit (1, N - 1, (int) std::lround (seconds * sampleRate / frameLen));
    columns = juce::jmax (1, columns);
    for (int c = 0; c < columns; ++c)
    {
        int a = (int) ((long long) c * wanted / columns), b = (int) ((long long) (c + 1) * wanted / columns);
        if (b <= a) b = a + 1;
        float in = 0, out = 0, gr = 0;
        for (int k = a; k < b; ++k)
        {
            const auto& f = ring[(size_t) ((w - 1 - k + 2 * N) % N)];
            in = std::max (in, f.in); out = std::max (out, f.out); gr = std::max (gr, f.gr);
        }
        fn (c, in, out, gr);
    }
}
} // namespace hs
