#pragma once

// ============================================================================
//  BrandUI.h - Piezas de interfaz compartidas por la coleccion Hankins Studio:
//  cabecera con el sello, pie, titulos de grupo y el visor de graves.
// ============================================================================

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Theme.h"
#include "Analyzer.h"

namespace hb::ui
{
namespace theme = heq::theme;
inline juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }

// Cabecera: sello del estudio, nombre del plugin y doble filete
inline void paintHeader (juce::Graphics& g, juce::Rectangle<int> h, const juce::String& productName)
{
    static const auto logo = theme::logoBadge (false);
    const int logoSize = h.getHeight() - 14;
    auto logoRect = juce::Rectangle<int> (16, h.getY() + 7, logoSize, logoSize);
    if (theme::isDark()) { g.setColour (theme::fg()); g.drawImage (logo, logoRect.toFloat(), juce::RectanglePlacement::centred, true); }   // sello en crema
    else g.drawImage (logo, logoRect.toFloat(), juce::RectanglePlacement::centred);

    const int tx = logoRect.getRight() + 14;
    g.setColour (theme::fg());
    g.setFont (theme::font (28.0f, 700, 0.16f));
    g.drawText (productName.toUpperCase(), tx, h.getY() + 10, 560, 32, juce::Justification::bottomLeft);

    g.setFont (theme::font (9.5f, 600, 0.32f));
    g.setColour (theme::fg().withAlpha (0.8f));
    g.drawText ("BY HANKINS STUDIO", tx + 2, h.getY() + 44, 260, 14, juce::Justification::centredLeft);

    g.setColour (theme::fg());
    g.fillRect (0, h.getBottom() - 3, g.getClipBounds().getRight(), 2);
    g.setColour (theme::fg().withAlpha (0.5f));
    g.fillRect (0, h.getBottom() - 6, g.getClipBounds().getRight(), 1);
}

inline void paintFooter (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    const auto text = T ("HANKINS STUDIO  ·  SINCE 2012");
    g.setFont (theme::font (9.0f, 600, 0.3f));
    g.setColour (theme::fg().withAlpha (0.55f));
    auto foot = juce::Rectangle<int> (bounds.getRight() - 300, bounds.getBottom() - 20, 284, 14);
    g.drawText (text, foot, juce::Justification::centredRight);
    const float sw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text);
    g.fillPath (theme::star ({ (float) foot.getRight() - sw - 12.0f, (float) foot.getCentreY() }, 4.5f));
}

inline void paintGroup (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour accent = theme::fg())
{
    g.setColour (theme::fg().withAlpha (0.18f));
    g.drawRoundedRectangle (r.toFloat(), 10.0f, 1.0f);
    g.setFont (theme::font (10.0f, 700, 0.28f));
    const int tw = juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title)) + 30;
    auto tr = juce::Rectangle<int> (r.getX() + 16, r.getY() - 8, tw, 16);
    g.setColour (theme::bg());
    g.fillRect (tr);
    g.setColour (accent.isTransparent() ? theme::fg() : accent);
    g.fillPath (theme::star ({ (float) tr.getX() + 7.0f, (float) tr.getCentreY() }, 4.5f));
    g.setColour (theme::fg());
    g.drawText (title, tr.withTrimmedLeft (16), juce::Justification::centredLeft);
}

inline void setupKnob (juce::Slider& k, juce::Colour accent, int textW = 80)
{
    k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textW, 16);
    k.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    k.setMouseDragSensitivity (220);
    k.setColour (juce::Slider::rotarySliderFillColourId, accent);
}

inline void setupLabel (juce::Label& l, const juce::String& text)
{
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setFont (theme::font (10.0f, 700, 0.14f));
    l.setColour (juce::Label::textColourId, theme::fg().withAlpha (0.75f));
    l.getProperties().set ("hsFg", 0.75f);
    l.setInterceptsMouseClicks (false, false);
}

// ============================================================================
//  BassScope: analizador de 15 Hz a 1,5 kHz con zonas coloreadas y
//  asas verticales arrastrables enlazadas a parametros de frecuencia.
// ============================================================================
class BassScope : public juce::Component, private juce::Timer
{
public:
    struct Zone   { std::function<std::pair<double, double>()> range; juce::Colour colour; juce::String label; juce::Colour terrainColour {}; };
    struct Handle { juce::RangedAudioParameter* param; juce::Colour colour; juce::String label; };

    BassScope (AnalyzerFifo& pre, AnalyzerFifo& post, std::function<double()> sampleRate)
        : fifoPre (pre), fifoPost (post), getFs (std::move (sampleRate))
    {
        histPre.assign ((size_t) fftSize, 0.0f);
        histPost.assign ((size_t) fftSize, 0.0f);
        fftData.assign ((size_t) fftSize * 2, 0.0f);
        specPre.assign ((size_t) fftSize / 2 + 1, -120.0f);
        specPost.assign ((size_t) fftSize / 2 + 1, -120.0f);
        scratch.assign ((size_t) AnalyzerFifo::size, 0.0f);
        planeImage = theme::plane();
        setOpaque (true);
        startTimerHz (30);
    }

    ~BassScope() override { stopTimer(); }

    std::vector<Zone> zones;
    std::vector<Handle> handles;
    std::function<juce::String()> overlayText;   // texto grande arriba a la izquierda
    bool terrain = false;   // piel "perfil del terreno" (pantalla TAWS de cabina): el espectro es el relieve

    void paint (juce::Graphics& g) override
    {
        if (terrain) { paintTerrain (g); return; }
        const auto b = getLocalBounds().toFloat();
        const auto r = plot();

        g.setGradientFill (juce::ColourGradient (theme::displayTop(), b.getCentreX(), b.getY(),
                                                 theme::displayBottom().darker (0.3f), b.getCentreX(), b.getBottom(), false));
        g.fillAll();

        // Marca de agua
        {
            const float d = r.getHeight() * 0.9f;
            auto ring = juce::Rectangle<float> (d, d).withCentre (r.getCentre());
            juce::ignoreUnused (ring);   // el sello de doble aro se quita: ahora el fondo es el paisaje
            const float pw = d * 0.78f, ph = pw * (float) planeImage.getHeight() / (float) planeImage.getWidth();
            g.setOpacity (heq::theme::kSceneOpacity);
            g.drawImage (planeImage, juce::Rectangle<float> (pw, ph).withCentre (r.getCentre()), juce::RectanglePlacement::stretchToFit);
            g.setOpacity (1.0f);
        }

        // Zonas
        for (auto& z : zones)
        {
            auto [lo, hi] = z.range();
            if (hi <= lo) continue;
            const float x0 = fx (lo), x1 = fx (hi);
            auto zr = juce::Rectangle<float> (x0, r.getY(), x1 - x0, r.getHeight()).getIntersection (r);
            g.setGradientFill (juce::ColourGradient (z.colour.withAlpha (0.22f), 0, r.getY(), z.colour.withAlpha (0.05f), 0, r.getBottom(), false));
            g.fillRect (zr);
            g.setColour (z.colour.withAlpha (0.9f));
            g.setFont (theme::font (9.5f, 700, 0.18f));
            g.drawText (z.label, zr.withHeight (18).translated (0, 4), juce::Justification::centred);
        }

        // Rejilla
        g.setFont (theme::font (10.0f, 600, 0.05f));
        for (double f : { 20.0, 30.0, 40.0, 50.0, 60.0, 80.0, 100.0, 150.0, 200.0, 300.0, 400.0, 500.0, 700.0, 1000.0 })
        {
            const float x = fx (f);
            g.setColour (theme::white.withAlpha (0.06f));
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (f >= 1000 ? "1k" : juce::String ((int) f), juce::Rectangle<float> (x - 18, r.getBottom() + 4, 36, 14), juce::Justification::centred);
        }
        for (int db = -72; db <= 0; db += 12)
        {
            const float y = dy (db);
            g.setColour (theme::white.withAlpha (0.055f));
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            g.setColour (theme::paper.withAlpha (0.4f));
            g.drawText (juce::String (db), juce::Rectangle<float> (r.getRight() + 3, y - 7, 30, 14), juce::Justification::centredLeft);
        }

        // Espectros
        auto post = path (specPost, true);
        g.setGradientFill (juce::ColourGradient (theme::navyLight.withAlpha (0.8f), 0, r.getY(), theme::navy.withAlpha (0.35f), 0, r.getBottom(), false));
        g.fillPath (post);
        g.setColour (theme::paper.withAlpha (0.55f));
        g.strokePath (path (specPost, false), juce::PathStrokeType (1.4f));
        g.setColour (theme::white.withAlpha (0.22f));
        g.strokePath (path (specPre, false), juce::PathStrokeType (1.0f, juce::PathStrokeType::curved));

        // Asas
        for (size_t i = 0; i < handles.size(); ++i)
        {
            auto& h = handles[i];
            const float x = fx (h.param->convertFrom0to1 (h.param->getValue()));
            const bool hot = (int) i == hoverHandle || (int) i == dragHandle;
            g.setColour (h.colour.withAlpha (hot ? 1.0f : 0.8f));
            g.drawLine (x, r.getY(), x, r.getBottom(), hot ? 2.2f : 1.4f);
            auto pill = juce::Rectangle<float> (54, 18).withCentre ({ x, r.getBottom() - 16 });
            g.fillRoundedRectangle (pill, 9.0f);
            g.setColour (h.colour.getPerceivedBrightness() > 0.6f ? theme::ink : theme::white);
            g.setFont (theme::font (9.5f, 700, 0.05f));
            g.drawText (h.label, pill, juce::Justification::centred);
        }

        // Texto superpuesto
        if (overlayText)
        {
            g.setColour (theme::paper);
            g.setFont (theme::font (13.0f, 700, 0.12f));
            g.drawText (overlayText(), r.reduced (12, 10).removeFromTop (20), juce::Justification::topRight);
        }

        g.setColour (theme::ink);
        g.drawRect (getLocalBounds(), 1);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = hit (e.position.x);
        if (h != hoverHandle) { hoverHandle = h; repaint(); }
        setMouseCursor (h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragHandle = hit (e.position.x);
        if (dragHandle >= 0) handles[(size_t) dragHandle].param->beginChangeGesture();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragHandle < 0) return;
        auto* p = handles[(size_t) dragHandle].param;
        p->setValueNotifyingHost (p->convertTo0to1 ((float) xf (e.position.x)));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragHandle >= 0) handles[(size_t) dragHandle].param->endChangeGesture();
        dragHandle = -1;
    }

private:
    // --- Pantalla de terreno (TAWS) -----------------------------------------
    // Fondo negro de pantalla de cabina; el espectro de salida es el relieve, coloreado por zonas
    // (rojo: grave original o sub, ambar: armonicos, verde: el resto); el asa es la avioneta.
    void paintTerrain (juce::Graphics& g)
    {
        const auto r = plot();
        const juce::Colour screen (0xff0a0f14), grid (0xff1d2a36), label (0xff8fa3b8), amber (0xfff2b544), white (0xffe6edf3);
        const juce::Colour safe (0xff2e8b57);
        g.fillAll (screen);

        // Rejilla de pantalla
        g.setFont (theme::font (10.0f, 600, 0.05f));
        for (double f : { 20.0, 30.0, 40.0, 50.0, 60.0, 80.0, 100.0, 150.0, 200.0, 300.0, 400.0, 500.0, 700.0, 1000.0 })
        {
            const float x = fx (f);
            g.setColour (grid); g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (label); g.drawText (f >= 1000 ? "1k" : juce::String ((int) f), juce::Rectangle<float> (x - 18, r.getBottom() + 4, 36, 14), juce::Justification::centred);
        }
        for (int db = -72; db <= 0; db += 12)
        {
            const float y = dy (db);
            g.setColour (grid); g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            g.setColour (label); g.drawText (juce::String (db), juce::Rectangle<float> (r.getRight() + 3, y - 7, 30, 14), juce::Justification::centredLeft);
        }

        // Relieve: el espectro de salida, por zonas de color
        auto terrainPath = path (specPost, true);
        auto fillBand = [&] (float x0, float x1, juce::Colour c)
        {
            if (x1 <= x0) return;
            g.saveState();
            g.reduceClipRegion (juce::Rectangle<float> (x0, r.getY(), x1 - x0, r.getHeight()).getSmallestIntegerContainer());
            g.setColour (c.withAlpha (0.85f)); g.fillPath (terrainPath);
            // trama de puntos, como el relieve de las pantallas de terreno
            g.setColour (c.darker (0.6f).withAlpha (0.55f));
            juce::RectangleList<float> dots;
            for (float xx = x0 + 2.0f; xx < x1; xx += 5.0f)
            {
                const float top = groundY (xx) + 3.0f;   // una consulta por columna, no por punto
                for (float yy = r.getBottom() - 3.0f - std::fmod (xx, 10.0f) * 0.5f; yy > top; yy -= 5.0f)
                    dots.addWithoutMerging ({ xx, yy, 1.2f, 1.2f });
            }
            g.fillRectList (dots);
            g.restoreState();
        };
        fillBand (r.getX(), r.getRight(), safe);
        for (auto& z : zones)
        {
            auto [lo, hi] = z.range();
            if (hi <= lo) continue;
            fillBand (juce::jmax (r.getX(), fx (lo)), juce::jmin (r.getRight(), fx (hi)), z.terrainColour.isTransparent() ? z.colour : z.terrainColour);
        }
        g.setColour (white.withAlpha (0.85f));
        g.strokePath (path (specPost, false), juce::PathStrokeType (1.3f));
        // la entrada: el terreno de delante, a trazos
        {
            const float dash[] { 4.0f, 4.0f }; juce::Path d;
            juce::PathStrokeType (1.0f).createDashedStroke (d, path (specPre, false), dash, 2);
            g.setColour (white.withAlpha (0.45f)); g.fillPath (d);
        }

        // Etiquetas de zona, en su color
        g.setFont (theme::font (9.5f, 700, 0.18f));
        for (auto& z : zones)
        {
            auto [lo, hi] = z.range();
            if (hi <= lo) continue;
            const float x0 = juce::jmax (r.getX(), fx (lo)), x1 = juce::jmin (r.getRight(), fx (hi));
            if (x1 - x0 < 30.0f) continue;
            // dentro del relieve, abajo: texto oscuro sobre su color (no se cruza con las lecturas de arriba)
            g.setColour (screen.withAlpha (0.85f));
            g.drawText (z.label, juce::Rectangle<float> (x0, r.getBottom() - 22, x1 - x0, 16), juce::Justification::centred);
        }

        // Asas: la avioneta sobre el relieve, en la frecuencia del mando
        for (size_t i = 0; i < handles.size(); ++i)
        {
            auto& h = handles[i];
            const double f = h.param->convertFrom0to1 (h.param->getValue());
            const float x = fx (f);
            const bool hot = (int) i == hoverHandle || (int) i == dragHandle;
            const float ground = groundY (x);
            const float y = juce::jlimit (r.getY() + 30.0f, r.getBottom() - 20.0f, ground - 34.0f);
            const float dash[] { 2.0f, 3.0f }; juce::Path l; l.startNewSubPath (x, y + 8); l.lineTo (x, r.getBottom());
            juce::Path d; juce::PathStrokeType (hot ? 1.6f : 1.0f).createDashedStroke (d, l, dash, 2);
            g.setColour (white.withAlpha (hot ? 1.0f : 0.75f)); g.fillPath (d);
            // simbolo de avion (alas, fuselaje y cola), como el de la pantalla
            g.setColour (hot ? amber : white);
            g.drawLine (x - 14, y, x + 14, y, 2.2f);
            g.drawLine (x, y - 6, x, y + 7, 2.2f);
            g.drawLine (x - 6, y + 7, x + 6, y + 7, 2.0f);
            // lectura en ambar sobre negro
            const auto txt = h.label + "  " + (f >= 1000.0 ? heq::theme::num (f / 1000.0, 2) + " kHz" : heq::theme::num (f, 0) + " Hz");
            g.setFont (theme::font (10.0f, 700, 0.06f));
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 14.0f;
            auto box = juce::Rectangle<float> (w, 18.0f).withPosition (x + 16.0f, y - 22.0f);
            if (box.getRight() > r.getRight()) box.setX (x - 16.0f - w);
            g.setColour (screen); g.fillRect (box);
            g.setColour (amber); g.drawRect (box, 1.0f); g.drawText (txt, box, juce::Justification::centred);
        }

        // Indicativo de la pantalla
        g.setColour (amber); g.setFont (theme::font (9.5f, 700, 0.2f));
        g.drawText (T ("TERRENO"), r.reduced (10, 8).removeFromTop (14), juce::Justification::topLeft);
        if (overlayText)
        {
            g.setColour (white);
            g.setFont (theme::font (13.0f, 700, 0.12f));
            g.drawText (overlayText(), r.reduced (12, 10).removeFromTop (20), juce::Justification::topRight);
        }
        g.setColour (juce::Colour (0xff2b3440)); g.drawRect (getLocalBounds(), 2);
    }

    // Altura del relieve en x: el mismo calculo que path(), interpolado entre sus puntos
    double dbAtGrid (const std::vector<float>& spec, float x) const
    {
        const double binHz = getFs() / fftSize;
        const double b0 = xf (x) / binHz, b1 = xf (x + 2.0f) / binHz;
        if ((int) b1 > (int) b0 + 1)
        {
            double db = -200.0;
            for (int k = (int) b0; k <= (int) b1 && k < (int) spec.size(); ++k) db = std::max (db, (double) spec[(size_t) k]);
            return db;
        }
        const int k = juce::jlimit (0, (int) spec.size() - 2, (int) b0);
        const double t = b0 - k;
        return spec[(size_t) k] * (1 - t) + spec[(size_t) k + 1] * t;
    }
    float groundY (float x) const
    {
        const auto r = plot();
        const float g0 = r.getX() + 2.0f * std::floor ((x - r.getX()) / 2.0f), t = (x - g0) / 2.0f;
        return dy (dbAtGrid (specPost, g0)) * (1.0f - t) + dy (dbAtGrid (specPost, g0 + 2.0f)) * t;
    }

    static constexpr double fMin = 15.0, fMax = 1500.0, dbTop = 0.0, dbBottom = -84.0;
    static constexpr int fftOrder = 13, fftSize = 1 << fftOrder;

    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().withTrimmedLeft (8).withTrimmedRight (34).withTrimmedTop (8).withTrimmedBottom (22); }
    float fx (double f) const { auto r = plot(); return r.getX() + (float) (std::log (f / fMin) / std::log (fMax / fMin)) * r.getWidth(); }
    double xf (float x) const { auto r = plot(); return fMin * std::pow (fMax / fMin, (double) ((x - r.getX()) / r.getWidth())); }
    float dy (double db) const { auto r = plot(); return r.getBottom() - (float) juce::jlimit (0.0, 1.0, (db - dbBottom) / (dbTop - dbBottom)) * r.getHeight(); }

    int hit (float x) const
    {
        for (size_t i = 0; i < handles.size(); ++i)
            if (std::abs (fx (handles[i].param->convertFrom0to1 (handles[i].param->getValue())) - x) < 7.0f)
                return (int) i;
        return -1;
    }

    juce::Path path (const std::vector<float>& spec, bool closed) const
    {
        const auto r = plot();
        const double binHz = getFs() / fftSize;
        juce::Path p;
        bool first = true;
        for (float x = r.getX(); x <= r.getRight(); x += 2.0f)
        {
            const double b0 = xf (x) / binHz, b1 = xf (x + 2.0f) / binHz;
            double db;
            if ((int) b1 > (int) b0 + 1)
            {
                db = -200.0;
                for (int k = (int) b0; k <= (int) b1 && k < (int) spec.size(); ++k) db = std::max (db, (double) spec[(size_t) k]);
            }
            else
            {
                const int k = juce::jlimit (0, (int) spec.size() - 2, (int) b0);
                const double t = b0 - k;
                db = spec[(size_t) k] * (1 - t) + spec[(size_t) k + 1] * t;
            }
            const float y = dy (db);
            if (first) { p.startNewSubPath (x, closed ? r.getBottom() : y); if (closed) p.lineTo (x, y); first = false; }
            else p.lineTo (x, y);
        }
        if (closed) { p.lineTo (r.getRight(), r.getBottom()); p.closeSubPath(); }
        return p;
    }

    void pull (AnalyzerFifo& fifo, std::vector<float>& hist, int& pos, std::vector<float>& spec)
    {
        const int got = fifo.pull (scratch.data(), (int) scratch.size());
        for (int i = 0; i < got; ++i) { hist[(size_t) pos] = scratch[(size_t) i]; pos = (pos + 1) % fftSize; }
        if (got == 0) { for (auto& v : spec) v = std::max (-120.0f, v - 1.5f); return; }

        std::fill (fftData.begin(), fftData.end(), 0.0f);
        for (int i = 0; i < fftSize; ++i) fftData[(size_t) i] = hist[(size_t) ((pos + i) % fftSize)];
        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        const float norm = 4.0f / (float) fftSize;
        for (size_t k = 0; k < spec.size(); ++k)
        {
            const float db = juce::Decibels::gainToDecibels (fftData[k] * norm, -120.0f);
            spec[k] = db > spec[k] ? 0.5f * spec[k] + 0.5f * db : std::max (db, spec[k] - 1.2f);
        }
    }

    void timerCallback() override
    {
        pull (fifoPre, histPre, posPre, specPre);
        pull (fifoPost, histPost, posPost, specPost);
        repaint();
    }

    AnalyzerFifo& fifoPre;
    AnalyzerFifo& fifoPost;
    std::function<double()> getFs;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> histPre, histPost, fftData, specPre, specPost, scratch;
    int posPre = 0, posPost = 0, hoverHandle = -1, dragHandle = -1;
    juce::Image planeImage;
};

} // namespace hb::ui
