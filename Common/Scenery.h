#pragma once

// ============================================================================
//  Paisajes de fondo: un esbozo a línea blanca, distinto para cada plugin,
//  que sustituye a la avioneta como marca de agua de las pantallas.
//  Se dibujan con trazos (no son imágenes), se generan una sola vez y se
//  difuminan hacia los bordes. Primera propuesta: la iremos afinando.
//
//   Vuelo EQ ............ colinas en capas, como curvas de ecualización
//   Vuelo Raso BX .......... pasada baja: el campo a ras de suelo
//   Axial Compressor ............. el horizonte artificial de la cabina
//   Altitud Máxima L ..... por encima de las nubes, con la línea de techo
//   Roger Vocal ....... cascos del piloto con micro de varilla
//   Caja Negra .. desde dentro de la torre: ventanales y pista
//   Niebla NR ............ colinas que se pierden entre bancos de niebla
//   Brissa ............. campo de hierba con manga de viento
//   Kármán CP ............ la línea de Kármán sobre la curva de la Tierra
//   Loud&Clear ...... lago en calma con el reflejo nítido
//   Hangar RB ............ hangar abovedado en un aeródromo
//   Eco Charlie DL ....... cañón con crestas que se repiten
// ============================================================================

#include <juce_gui_basics/juce_gui_basics.h>

namespace heq::scenery
{
constexpr float W = 1400.0f, H = 1000.0f, horizon = 640.0f;

inline juce::Path ridge (float y0, float amp, int seed, float x0 = 0, float x1 = W, int pts = 40, float rough = 0.5f)
{
    juce::Random rng (seed);
    juce::Path p; p.startNewSubPath (x0, y0);
    float y = y0;
    for (int i = 1; i <= pts; ++i)
    {
        const float x = x0 + (x1 - x0) * i / pts;
        const float target = y0 - amp * (0.5f + 0.5f * std::sin (i * 0.35f + seed)) - amp * rough * (rng.nextFloat() - 0.5f);
        y = 0.6f * y + 0.4f * target;
        p.lineTo (x, y);
    }
    return p;
}

inline juce::Path smoothHills (float y0, float amp, float waves, float phase, float x0 = 0, float x1 = W)
{
    juce::Path p; p.startNewSubPath (x0, y0);
    for (float x = x0; x <= x1; x += 8.0f)
        p.lineTo (x, y0 - amp * (0.5f + 0.5f * std::sin (phase + waves * juce::MathConstants<float>::twoPi * (x - x0) / (x1 - x0))));
    return p;
}

constexpr float kLine = 0.65f;   // grosor global: trazo fino, a lapiz
inline float lineBoost = 1.0f;   // algunos paisajes llevan el trazo algo mas marcado
inline void stroke (juce::Graphics& g, const juce::Path& p, float w, float a = 1.0f)
{
    g.setColour (juce::Colours::white.withAlpha (a));
    g.strokePath (p, juce::PathStrokeType (std::max (1.8f, w * kLine * lineBoost), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

inline void fillBelow (juce::Graphics&, juce::Path, float) {}   // sin rellenos: solo linea

inline void sun (juce::Graphics& g, float x, float y, float r)
{
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.drawEllipse (x - r, y - r, 2 * r, 2 * r, 1.8f);
    for (int i = 0; i < 12; ++i)
    {
        const float a = i * juce::MathConstants<float>::twoPi / 12;
        g.drawLine (x + std::cos (a) * r * 1.3f, y + std::sin (a) * r * 1.3f, x + std::cos (a) * r * 1.6f, y + std::sin (a) * r * 1.6f, 1.4f);
    }
}

inline void cloud (juce::Graphics& g, float x, float y, float s)
{
    juce::Path p;
    p.startNewSubPath (x - 1.6f * s, y);
    p.cubicTo (x - 1.6f * s, y - 0.6f * s, x - 0.9f * s, y - 0.8f * s, x - 0.6f * s, y - 0.5f * s);
    p.cubicTo (x - 0.4f * s, y - 1.2f * s, x + 0.6f * s, y - 1.2f * s, x + 0.7f * s, y - 0.5f * s);
    p.cubicTo (x + 1.2f * s, y - 0.8f * s, x + 1.7f * s, y - 0.4f * s, x + 1.6f * s, y);
    p.closeSubPath();
    stroke (g, p, 3.5f, 0.9f);
}

inline void birds (juce::Graphics& g, float x, float y, int n)
{
    for (int i = 0; i < n; ++i)
    {
        const float bx = x + i * 38.0f, by = y + (i % 2) * 16.0f, s = 12.0f;
        juce::Path p; p.startNewSubPath (bx - s, by); p.quadraticTo (bx - s * 0.5f, by - s * 0.6f, bx, by); p.quadraticTo (bx + s * 0.5f, by - s * 0.6f, bx + s, by);
        stroke (g, p, 2.5f, 0.8f);
    }
}

inline void hatch (juce::Graphics& g, const juce::Path& clip, float spacing, float a)
{
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (clip);
    g.setColour (juce::Colours::white.withAlpha (a));
    for (float x = -H; x < W; x += spacing) g.drawLine (x, H, x + H, 0, 0.9f);
}

// --------------------------------------------------------------------------
//  Variantes en estudio (opciones 1 y 2 de los que aun no estan decididos)
// --------------------------------------------------------------------------
inline void planeSilhouette (juce::Graphics& g, float x, float y, float s, float a)
{
    juce::Path p;
    p.startNewSubPath (x - 60 * s, y); p.lineTo (x + 60 * s, y);                       // fuselaje
    p.startNewSubPath (x - 10 * s, y); p.lineTo (x - 25 * s, y - 45 * s); p.lineTo (x - 15 * s, y - 45 * s); p.lineTo (x + 15 * s, y);   // ala
    p.startNewSubPath (x - 10 * s, y); p.lineTo (x - 25 * s, y + 45 * s); p.lineTo (x - 15 * s, y + 45 * s); p.lineTo (x + 15 * s, y);
    p.startNewSubPath (x - 55 * s, y); p.lineTo (x - 62 * s, y - 16 * s); p.startNewSubPath (x - 55 * s, y); p.lineTo (x - 62 * s, y + 16 * s);   // cola
    stroke (g, p, 3.5f, a);
}

inline bool drawVariant (juce::Graphics& g, const juce::String& name, int v)
{
    using namespace juce;
    auto has = [&] (const char* k) { return name.containsIgnoreCase (k); };
    const float hz = horizon;
    if (v == 0) return false;

    if (has ("Flight") || has ("EQ"))
    {
        if (v == 1)   // mapa topografico visto desde arriba: curvas de nivel
        {
            for (int i = 0; i < 9; ++i)
            {
                Path c; const float rx = 120.0f + i * 70.0f, ry = 70.0f + i * 42.0f;
                for (int k = 0; k <= 72; ++k)
                {
                    const float a = k * MathConstants<float>::twoPi / 72;
                    const float wob = 1.0f + 0.08f * std::sin (a * 3 + i) + 0.05f * std::sin (a * 5 - i * 0.7f);
                    const float x = 640 + std::cos (a) * rx * wob, y = 470 + std::sin (a) * ry * wob;
                    if (k == 0) c.startNewSubPath (x, y); else c.lineTo (x, y);
                }
                c.closeSubPath(); stroke (g, c, 2.6f, 1.0f - i * 0.07f);
            }
            Path route; route.startNewSubPath (80, 820); route.cubicTo (400, 700, 900, 300, 1320, 180);
            const float dashes[] { 14.0f, 12.0f }; Path d; PathStrokeType (2.0f).createDashedStroke (d, route, dashes, 2);
            g.setColour (Colours::white.withAlpha (0.9f)); g.fillPath (d);
            planeSilhouette (g, 1180, 240, 1.0f, 1.0f);
        }
        else          // el ala por la ventanilla sobre capas de nubes
        {
            Path wing; wing.startNewSubPath (W, 520); wing.lineTo (420, 760); wing.lineTo (380, 800); wing.lineTo (W, 700);
            stroke (g, wing, 4.5f);
            Path flap; flap.startNewSubPath (560, 740); flap.lineTo (W, 610); stroke (g, flap, 2.0f, 0.7f);
            for (int i = 0; i < 5; ++i) { auto c = smoothHills (300.0f + i * 70.0f, 30.0f - i * 3, 1.5f + i * 0.5f, i * 1.4f); stroke (g, c, 3.0f, 0.9f - i * 0.12f); }
            Path frame; frame.addRoundedRectangle (60, 60, W - 120, H - 120, 260); stroke (g, frame, 4.0f, 0.8f);
        }
        return true;
    }
    if (has ("Altitud"))
    {
        if (v == 1)   // altimetro con la aguja junto al maximo
        {
            const float cx = 700, cy = 480, r = 330;
            g.setColour (Colours::white.withAlpha (0.95f)); g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 2.2f);
            for (int k = 0; k < 50; ++k)
            {
                const float a = -MathConstants<float>::halfPi + k * MathConstants<float>::twoPi / 50, r1 = (k % 5 == 0) ? r - 50 : r - 25;
                g.drawLine (cx + std::cos (a) * (r - 8), cy + std::sin (a) * (r - 8), cx + std::cos (a) * r1, cy + std::sin (a) * r1, k % 5 == 0 ? 2.2f : 1.2f);
            }
            Path red; red.addCentredArc (cx, cy, r - 18, r - 18, 0, 2.6f, 3.0f, true); stroke (g, red, 9.0f, 0.9f);
            const float a = -MathConstants<float>::halfPi + 2.75f;
            Path needle; needle.startNewSubPath (cx - std::cos (a) * 40, cy - std::sin (a) * 40); needle.lineTo (cx + std::cos (a) * (r - 60), cy + std::sin (a) * (r - 60));
            stroke (g, needle, 6.0f); g.fillEllipse (cx - 10, cy - 10, 20, 20);
        }
        else          // estela de un reactor que sube hasta la linea de techo
        {
            Path ceil; ceil.startNewSubPath (60, 200); ceil.lineTo (W - 60, 200);
            const float dashes[] { 26.0f, 16.0f }; Path d; PathStrokeType (2.0f).createDashedStroke (d, ceil, dashes, 2);
            g.setColour (Colours::white.withAlpha (0.9f)); g.fillPath (d);
            Path trail; trail.startNewSubPath (120, 820); trail.cubicTo (500, 760, 800, 420, 1080, 250);
            Path trail2 (trail); trail2.applyTransform (AffineTransform::translation (0, 14));
            stroke (g, trail, 3.5f); stroke (g, trail2, 2.0f, 0.6f);
            Path plane; plane.startNewSubPath (1080, 250); plane.lineTo (1130, 218); stroke (g, plane, 5.0f);
            auto sea = smoothHills (hz + 160, 20, 6.0f, 0.4f); stroke (g, sea, 2.5f, 0.7f);
        }
        return true;
    }
    if (has ("Controlador") || has ("Locutor"))
    {
        if (v == 1)   // panel de radio: frecuencia en pantalla y dos mandos
        {
            Path box; box.addRoundedRectangle (300, 330, 800, 300, 26); stroke (g, box, 4.0f);
            Path scr; scr.addRoundedRectangle (360, 390, 420, 120, 12); stroke (g, scr, 3.0f);
            g.setColour (Colours::white.withAlpha (0.95f));
            g.setFont (FontOptions (96.0f, Font::plain));
            g.drawText ("118.70", Rectangle<float> (360, 390, 420, 120), Justification::centred);
            for (int i = 0; i < 2; ++i) { const float cx = 880.0f + i * 130.0f; g.drawEllipse (cx - 50, 430 - 50, 100, 100, 2.0f); g.drawEllipse (cx - 28, 430 - 28, 56, 56, 1.4f); }
            for (int i = 0; i < 4; ++i) { Path b; b.addRoundedRectangle (370.0f + i * 100.0f, 550, 80, 40, 8); stroke (g, b, 2.5f, 0.8f); }
        }
        else          // micro de mesa de la torre con ondas
        {
            Path base; base.addRoundedRectangle (560, 760, 280, 50, 20); stroke (g, base, 4.0f);
            Path neck; neck.startNewSubPath (700, 760); neck.cubicTo (700, 640, 620, 600, 640, 470); stroke (g, neck, 4.0f);
            Path head; head.addRoundedRectangle (590, 330, 110, 150, 50); stroke (g, head, 4.0f);
            for (int k = 0; k < 6; ++k) g.drawLine (605, 360.0f + k * 20, 685, 360.0f + k * 20, 1.2f);
            for (int i = 1; i <= 4; ++i) { Path w; w.addCentredArc (650, 400, 110.0f + i * 60, 110.0f + i * 60, 0, 0.5f, 1.6f, true); stroke (g, w, 3.0f, 1.0f - i * 0.2f); }
        }
        return true;
    }
    if (has ("Torre"))
    {
        if (v == 1)   // la torre por fuera con la antena del radar girando
        {
            const float tx = 700;
            Path body; body.startNewSubPath (tx - 40, hz + 60); body.lineTo (tx - 28, hz - 260); body.lineTo (tx + 28, hz - 260); body.lineTo (tx + 40, hz + 60); stroke (g, body, 4.0f);
            Path cab; cab.startNewSubPath (tx - 110, hz - 260); cab.lineTo (tx - 90, hz - 350); cab.lineTo (tx + 90, hz - 350); cab.lineTo (tx + 110, hz - 260); cab.closeSubPath(); stroke (g, cab, 4.0f);
            for (int k = -2; k <= 2; ++k) g.drawLine (tx + k * 40.0f, hz - 350, tx + k * 44.0f, hz - 260, 1.4f);
            Path roof; roof.startNewSubPath (tx - 95, hz - 350); roof.lineTo (tx + 95, hz - 350); roof.lineTo (tx + 60, hz - 375); roof.lineTo (tx - 60, hz - 375); roof.closeSubPath(); stroke (g, roof, 3.5f);
            Path radar; radar.addCentredArc (tx, hz - 430, 90, 26, 0, -1.4f, 1.4f, true); stroke (g, radar, 4.0f);
            g.drawLine (tx, hz - 375, tx, hz - 430, 2.0f);
            for (int i = 1; i <= 3; ++i) { Path w; w.addCentredArc (tx, hz - 430, 120.0f + i * 50, 60.0f + i * 25, 0, -0.9f, 0.9f, true); stroke (g, w, 2.0f, 0.8f - i * 0.2f); }
            Path ground; ground.startNewSubPath (0, hz + 60); ground.lineTo (W, hz + 60); stroke (g, ground, 3.0f);
            for (int i = 0; i < 14; ++i) g.fillEllipse (60.0f + i * 95.0f, hz + 90, 6, 6);
        }
        else          // pista de noche: luces de aproximacion en perspectiva
        {
            const float vx = 700, vy = hz - 120;
            for (int side : { -1, 1 })
                for (int i = 0; i < 12; ++i)
                {
                    const float t = std::pow (i / 12.0f, 1.8f), x = vx + side * (20 + 560 * t), y = vy + (H - vy) * t, r = 2 + 9 * t;
                    g.setColour (Colours::white.withAlpha (0.95f)); g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
                }
            for (int i = 0; i < 10; ++i) { const float t = std::pow (i / 10.0f, 1.8f); const float y = vy + (H - vy) * t; g.drawLine (vx, y, vx, y + 4 + 30 * t, 2.0f); }
            for (int k = 0; k < 4; ++k) g.drawEllipse (vx + 300.0f + k * 30, vy + 40, 14, 14, 1.6f);   // PAPI
            Path hor; hor.startNewSubPath (0, vy); hor.lineTo (W, vy); stroke (g, hor, 2.0f, 0.6f);
            Random rng (3); for (int i = 0; i < 30; ++i) g.fillEllipse (rng.nextFloat() * W, 60 + rng.nextFloat() * 300, 3, 3);
        }
        return true;
    }
    if (has ("Niebla"))
    {
        if (v == 1)   // la pista se pierde en la niebla: luces cada vez mas tenues
        {
            const float vx = 700, vy = hz - 80;
            for (int side : { -1, 1 })
                for (int i = 0; i < 12; ++i)
                {
                    const float t = 1.0f - i / 12.0f, x = vx + side * (20 + 560 * t * t), y = vy + (H - vy) * t * t, r = 2 + 8 * t * t;
                    g.setColour (Colours::white.withAlpha (0.15f + 0.85f * t * t)); g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
                }
            for (int k = 0; k < 7; ++k)
            {
                Path f; const float y = vy - 120 + k * 40.0f; f.startNewSubPath (80 + k * 30.0f, y); f.lineTo (W - 80 - k * 50.0f, y);
                const float dashes[] { 90.0f, 50.0f }; Path d; PathStrokeType (2.0f).createDashedStroke (d, f, dashes, 2);
                g.setColour (Colours::white.withAlpha (0.55f)); g.fillPath (d);
            }
        }
        else          // cimas que asoman sobre un valle de niebla
        {
            Path p1; p1.startNewSubPath (200, hz); p1.lineTo (420, 300); p1.lineTo (520, 380); p1.lineTo (600, 330); p1.lineTo (760, hz); stroke (g, p1, 4.0f);
            Path p2; p2.startNewSubPath (720, hz); p2.lineTo (920, 380); p2.lineTo (1000, 420); p2.lineTo (1200, hz); stroke (g, p2, 3.5f, 0.8f);
            for (int k = 0; k < 5; ++k) { auto f = smoothHills (hz - 20 + k * 40.0f, 20, 3.0f + k, k * 1.7f); stroke (g, f, 3.0f, 0.9f - k * 0.15f); }
        }
        return true;
    }
    if (has ("Cleaner"))
    {
        if (v == 1)   // parabrisas: el barrido del limpiaparabrisas deja el cristal limpio
        {
            const float cx = 700, cy = 900;
            Path arc; arc.addCentredArc (cx, cy, 620, 620, 0, -1.25f, 1.25f, true); stroke (g, arc, 3.0f, 0.8f);
            Path blade; blade.startNewSubPath (cx, cy); blade.lineTo (cx + std::sin (0.9f) * 640, cy - std::cos (0.9f) * 640); stroke (g, blade, 5.0f);
            Random rng (8);
            for (int i = 0; i < 160; ++i)
            {
                const float x = rng.nextFloat() * W, y = 60 + rng.nextFloat() * 760;
                if (std::hypot (x - cx, y - cy) < 640) continue;   // dentro del barrido, limpio
                const float r = 2 + rng.nextFloat() * 5; g.setColour (Colours::white.withAlpha (0.9f)); g.drawEllipse (x - r, y - r, 2 * r, 2 * r, 1.2f);
            }
            Path hor; hor.startNewSubPath (0, hz - 40); hor.lineTo (W, hz - 40); stroke (g, hor, 2.0f, 0.6f);
        }
        else          // cielo despejado (CAVOK): horizonte limpio y una sola estela
        {
            Path hor; hor.startNewSubPath (0, hz); hor.lineTo (W, hz); stroke (g, hor, 3.0f);
            Path trail; trail.startNewSubPath (180, 420); trail.cubicTo (500, 330, 800, 260, 1150, 230); stroke (g, trail, 2.5f, 0.8f);
            planeSilhouette (g, 1170, 228, 0.5f, 1.0f);
            sun (g, 300, 220, 45);
            auto far = smoothHills (hz, 26, 2.0f, 0.3f, 0, W); stroke (g, far, 2.0f, 0.6f);
        }
        return true;
    }
    if (has ("Eco"))
    {
        if (v == 1)   // ondas de radio que rebotan entre dos montañas
        {
            Path l; l.startNewSubPath (0, hz + 100); l.lineTo (180, 320); l.lineTo (330, hz + 100); stroke (g, l, 4.0f);
            Path r; r.startNewSubPath (W - 330, hz + 100); r.lineTo (W - 180, 300); r.lineTo (W, hz + 100); stroke (g, r, 4.0f);
            for (int i = 0; i < 6; ++i)
            {
                const float x = 360.0f + i * 125.0f, a = 1.0f - i * 0.14f;
                Path w; w.addCentredArc (x, 460, 60, 120 - i * 10.0f, 0, 0.3f, 2.84f, true); stroke (g, w, 3.0f, a);
            }
            Path ground; ground.startNewSubPath (0, hz + 100); ground.lineTo (W, hz + 100); stroke (g, ground, 2.5f, 0.7f);
        }
        else          // formacion: la misma avioneta repetida y cada vez mas tenue
        {
            for (int i = 0; i < 6; ++i) planeSilhouette (g, 360.0f + i * 160.0f, 380.0f + i * 70.0f, 1.3f - i * 0.12f, 1.0f - i * 0.15f);
            auto clouds = smoothHills (hz + 120, 30, 2.5f, 0.6f); stroke (g, clouds, 2.5f, 0.6f);
        }
        return true;
    }
    return false;
}

inline void drawScene (juce::Graphics& g, const juce::String& name, int variant = 0)
{
    using namespace juce;
    auto has = [&] (const char* k) { return name.containsIgnoreCase (k); };
    const float hz = horizon;
    lineBoost = has ("Brisa") ? 1.3f : 1.0f;   // Brisa: trazo algo mas marcado
    if (drawVariant (g, name, variant)) { lineBoost = 1.0f; return; }

    if (has ("Flight") || has ("EQ"))
    {
        sun (g, 1040, 300, 60);
        for (int i = 0; i < 5; ++i)
        {
            auto p = smoothHills (hz + i * 70.0f, 120.0f - i * 15.0f, 1.2f + i * 0.35f, i * 1.7f);
            stroke (g, p, 5.0f - i * 0.6f, 1.0f - i * 0.12f);
        }
        birds (g, 360, 250, 3);
    }
    else if (has ("Low Pass") || has ("Bass"))
    {
        // pasada baja: el campo a ras de suelo, los surcos corren hacia el horizonte
        const float vx = 700, vy = hz - 60;
        Path ground; ground.startNewSubPath (0, vy); ground.lineTo (W, vy); stroke (g, ground, 3.0f);
        for (int i = -9; i <= 9; ++i)
        {
            Path f; f.startNewSubPath (vx + i * 14.0f, vy); f.lineTo (vx + i * 260.0f, H + 40);
            stroke (g, f, 2.2f, 0.75f - std::abs (i) * 0.04f);
        }
        // hilera de chopos en el horizonte
        Random rng (4);
        for (int i = 0; i < 14; ++i)
        {
            const float x = 120 + i * 85.0f + rng.nextFloat() * 20, h = 40 + rng.nextFloat() * 50;
            Path t; t.addEllipse (x - 9, vy - h, 18, h); stroke (g, t, 2.0f, 0.8f);
            g.drawLine (x, vy - 6, x, vy, 1.2f);
        }
        cloud (g, 360, 230, 40); cloud (g, 1040, 200, 50);
    }
    else if (has ("Cabina"))
    {
        // en la cabina: el horizonte artificial, el instrumento que nunca miente
        const float cx = 700, cy = 470, r = 330;
        g.setColour (Colours::white.withAlpha (0.95f));
        g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 1.8f);
        g.drawEllipse (cx - r - 26, cy - r - 26, 2 * r + 52, 2 * r + 52, 1.0f);
        {
            Graphics::ScopedSaveState st (g);
            Path clip; clip.addEllipse (cx - r, cy - r, 2 * r, 2 * r);
            g.reduceClipRegion (clip);
            g.addTransform (AffineTransform::rotation (-0.18f, cx, cy));
            g.drawLine (cx - r, cy + 30, cx + r, cy + 30, 1.8f);   // horizonte
            for (int k = -4; k <= 4; ++k)                               // escala de cabeceo
            {
                if (k == 0) continue;
                const float y = cy + 30 - k * 46.0f, w = (k % 2 == 0) ? 90.0f : 45.0f;
                g.drawLine (cx - w, y, cx + w, y, 1.1f);
            }
            for (int k = 0; k < 7; ++k) { const float x = cx + (k - 3) * 120.0f; g.drawLine (cx + (x - cx) * 0.15f, cy + 30, x, cy + r, 0.9f); }   // suelo en perspectiva
        }
        // escala de alabeo y avioncito fijo
        for (int k = -6; k <= 6; ++k)
        {
            const float a = -juce::MathConstants<float>::halfPi + k * 0.17f, r0 = r + 4, r1 = r + ((k % 3 == 0) ? 24.0f : 14.0f);
            g.drawLine (cx + std::cos (a) * r0, cy + std::sin (a) * r0, cx + std::cos (a) * r1, cy + std::sin (a) * r1, 1.4f);
        }
        Path wings; wings.startNewSubPath (cx - 150, cy); wings.lineTo (cx - 50, cy); wings.lineTo (cx - 25, cy + 22); wings.lineTo (cx, cy); wings.lineTo (cx + 25, cy + 22); wings.lineTo (cx + 50, cy); wings.lineTo (cx + 150, cy);
        stroke (g, wings, 5.0f);
        g.fillEllipse (cx - 5, cy - 5, 10, 10);
    }
    else if (has ("Altitud"))
    {
        // por encima de las nubes: mar de nubes, dos cimas y la línea de techo
        auto p1 = ridge (hz - 40, 380, 3, 380, 720, 22, 0.9f);
        Path peak1; peak1.startNewSubPath (300, hz); peak1.lineTo (470, 270); peak1.lineTo (520, 300); peak1.lineTo (560, 240); peak1.lineTo (640, 330); peak1.lineTo (780, hz);
        Path peak2; peak2.startNewSubPath (760, hz); peak2.lineTo (930, 330); peak2.lineTo (980, 360); peak2.lineTo (1060, 300); peak2.lineTo (1180, hz);
        stroke (g, peak1, 4.5f); stroke (g, peak2, 4.0f, 0.8f); juce::ignoreUnused (p1);
        Path snow; snow.startNewSubPath (500, 300); snow.lineTo (520, 330); snow.lineTo (545, 300); snow.lineTo (565, 320); stroke (g, snow, 3.0f, 0.8f);
        for (int i = 0; i < 4; ++i) { auto sea = smoothHills (hz + i * 45.0f, 18, 7.0f + i, i * 1.1f); stroke (g, sea, 3.0f, 0.85f - i * 0.15f); }
        Path ceil; ceil.startNewSubPath (60, 170); ceil.lineTo (W - 60, 170);
        const float dashes[] { 26.0f, 16.0f };
        Path d; PathStrokeType (1.4f).createDashedStroke (d, ceil, dashes, 2);
        g.setColour (Colours::white.withAlpha (0.9f)); g.fillPath (d);
    }
    else if (has ("Controlador") || has ("Locutor"))
    {
        // los cascos del piloto con el micro de varilla: hablar con la torre
        const float cx = 700, cy = 520;
        Path band; band.addCentredArc (cx, cy, 230, 250, 0, -1.35f, 1.35f, true); stroke (g, band, 5.0f);
        Path band2; band2.addCentredArc (cx, cy, 210, 230, 0, -1.3f, 1.3f, true); stroke (g, band2, 2.5f, 0.6f);
        for (float side : { -1.0f, 1.0f })
        {
            const float ex = cx + side * 235;
            Path cup; cup.addRoundedRectangle (ex - 60, cy - 20, 120, 190, 55); stroke (g, cup, 4.5f);
            Path pad; pad.addRoundedRectangle (ex - 42, cy, 84, 150, 40); stroke (g, pad, 2.5f, 0.7f);
        }
        Path boom; boom.startNewSubPath (cx - 235, cy + 130); boom.cubicTo (cx - 230, cy + 260, cx - 120, cy + 300, cx - 20, cy + 290);
        stroke (g, boom, 4.0f);
        Path mic; mic.addRoundedRectangle (cx - 30, cy + 268, 58, 42, 20); stroke (g, mic, 4.0f);
        for (int i = 1; i <= 3; ++i) { Path w; w.addCentredArc (cx + 30, cy + 289, 40.0f * i, 40.0f * i, 0, 0.6f, 2.5f, true); stroke (g, w, 2.5f, 1.0f - i * 0.25f); }
    }
    else if (has ("Torre"))
    {
        // desde dentro de la torre: ventanales inclinados y la pista abajo
        const float top = 130, bot = 640;
        Path win;
        win.startNewSubPath (0, top); win.lineTo (W, top);
        win.startNewSubPath (0, bot); win.lineTo (W, bot);
        const float xs[] { -40, 330, 700, 1070, 1440 };
        for (float x : xs) { win.startNewSubPath (x + (x - 700) * 0.06f, top); win.lineTo (x - (x - 700) * 0.08f, bot); }
        stroke (g, win, 4.5f);
        // la pista vista desde arriba y en perspectiva
        Path run; run.startNewSubPath (300, bot - 10); run.lineTo (860, 430); run.lineTo (920, 440); run.lineTo (470, bot - 10);
        stroke (g, run, 3.0f, 0.9f);
        for (int i = 0; i < 7; ++i) { const float t = i / 7.0f; const float x0 = 385 + (890 - 385) * t, y0 = (bot - 10) + (435 - (bot - 10)) * t; g.drawLine (x0, y0, x0 + 22 * (1 - t), y0 - 8 * (1 - t), 1.4f); }
        Path taxi; taxi.startNewSubPath (600, bot - 10); taxi.cubicTo (700, 560, 900, 540, W, 520); stroke (g, taxi, 2.0f, 0.6f);
        Path hor = smoothHills (410, 30, 1.4f, 0.8f); stroke (g, hor, 2.5f, 0.7f);
        // consola: borde y tres pantallas
        Path desk; desk.startNewSubPath (0, 760); desk.cubicTo (400, 735, W - 400, 735, W, 760); stroke (g, desk, 4.0f);
        for (int i = 0; i < 3; ++i) { Path sc; sc.addRoundedRectangle (360.0f + i * 240.0f, 790, 200, 120, 10); stroke (g, sc, 3.0f, 0.8f); }
        g.setColour (Colours::white.withAlpha (0.9f)); g.drawEllipse (840 - 40, 810, 80, 80, 1.2f);
    }
    else if (has ("Niebla"))
    {
        for (int i = 0; i < 4; ++i)
        {
            auto h = smoothHills (hz - 40 + i * 90.0f, 140.0f - i * 20.0f, 0.8f + i * 0.4f, i * 1.3f);
            stroke (g, h, 5.0f - i, 0.35f + i * 0.2f);
            // bancos de niebla: rayas discontinuas horizontales
            for (int k = 0; k < 3; ++k)
            {
                Path f; const float y = hz - 60 + i * 90.0f + k * 14.0f;
                f.startNewSubPath (40 + k * 60.0f, y); f.lineTo (W - 40 - k * 90.0f, y);
                const float dashes[] { 80.0f + 20 * k, 40.0f };
                Path d; PathStrokeType (1.2f).createDashedStroke (d, f, dashes, 2);
                g.setColour (Colours::white.withAlpha (0.5f)); g.fillPath (d);
            }
        }
    }
    else if (has ("Brisa"))
    {
        Path ground = smoothHills (hz + 120, 40, 0.7f, 0.3f); stroke (g, ground, 4);
        Random rng (5);
        for (int i = 0; i < 60; ++i)
        {
            const float x = 30 + i * 23.0f + rng.nextFloat() * 10, y = hz + 110 + rng.nextFloat() * 30, hgt = 40 + rng.nextFloat() * 60;
            Path b; b.startNewSubPath (x, y); b.quadraticTo (x + 10, y - hgt * 0.6f, x + 28, y - hgt); stroke (g, b, 2.5f, 0.85f);
        }
        const float px = 1050;
        g.setColour (Colours::white); g.drawLine (px, hz + 110, px, hz - 200, 1.6f);
        Path sock; sock.startNewSubPath (px, hz - 200); sock.lineTo (px + 170, hz - 175); sock.lineTo (px + 165, hz - 150); sock.lineTo (px, hz - 140); sock.closeSubPath();
        stroke (g, sock, 4);
        for (int k : { 1, 2 }) g.drawLine (px + 57 * k, hz - 200 + 8.5f * k, px + 57 * k, hz - 140 - 3.0f * k, 1.6f);
        for (int i = 0; i < 4; ++i) { Path w; const float y = 230 + i * 55.0f; w.startNewSubPath (120 + i * 50.0f, y); w.cubicTo (300, y - 30, 450, y + 30, 640 - i * 40.0f, y); stroke (g, w, 3.0f, 0.7f); }
    }
    else if (has ("Karman") || has (u8"Kármán") || has ("Techo"))
    {
        // la línea de Kármán: el borde del espacio sobre la curva de la Tierra
        Path earth; earth.addCentredArc (W * 0.5f, hz + 2600, 2700, 2700, 0, -0.62f, 0.62f, true);
        stroke (g, earth, 4.5f);
        for (int i = 1; i <= 3; ++i) { Path atm; atm.addCentredArc (W * 0.5f, hz + 2600, 2700.0f + i * 22.0f, 2700.0f + i * 22.0f, 0, -0.6f, 0.6f, true); stroke (g, atm, 2.0f, 0.55f - i * 0.12f); }
        Path line; line.addCentredArc (W * 0.5f, hz + 2600, 2700 + 210, 2700 + 210, 0, -0.58f, 0.58f, true);
        const float dashes[] { 18.0f, 14.0f };
        Path d; PathStrokeType (1.3f).createDashedStroke (d, line, dashes, 2);
        g.setColour (Colours::white.withAlpha (0.9f)); g.fillPath (d);
        Random rng (21);
        for (int i = 0; i < 40; ++i) { const float x = rng.nextFloat() * W, y = 40 + rng.nextFloat() * 300; g.fillEllipse (x, y, 3.0f, 3.0f); }
        // nubes y costa a ras de horizonte
        auto coast = ridge (hz + 40, 30, 9, 200, 1200, 30, 1.2f); stroke (g, coast, 2.5f, 0.6f);
    }
    else if (has ("Cleaner"))
    {
        auto hills = smoothHills (hz, 180, 1.1f, 0.4f);
        stroke (g, hills, 5);
        // reflejo en el agua
        auto refl = hills; refl.applyTransform (AffineTransform::verticalFlip (2 * hz));
        Path waterLine; waterLine.startNewSubPath (0, hz); waterLine.lineTo (W, hz); stroke (g, waterLine, 4);
        {
            Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (Rectangle<int> (0, (int) hz, (int) W, (int) (H - hz)));
            g.setColour (Colours::white.withAlpha (0.45f));
            g.strokePath (refl, PathStrokeType (3.0f));
        }
        sun (g, 1080, 260, 55);
        for (int i = 0; i < 5; ++i) g.drawLine (200.0f + i * 190.0f, hz + 60 + i * 30.0f, 300.0f + i * 190.0f, hz + 60 + i * 30.0f, 1.6f);
    }
    else if (has ("Hangar"))
    {
        Path ground; ground.startNewSubPath (0, hz + 60); ground.lineTo (W, hz + 60); stroke (g, ground, 4);
        const float cx = 700, base = hz + 60, rw = 380, rh = 300;
        Path arch; arch.startNewSubPath (cx - rw, base); arch.cubicTo (cx - rw, base - rh * 1.33f, cx + rw, base - rh * 1.33f, cx + rw, base);
        stroke (g, arch, 6);
        for (int i = 1; i < 6; ++i) { const float t = i / 6.0f; Path rib; const float x = cx - rw + 2 * rw * t; const float yTop = base - rh * 4.0f * t * (1 - t) * 1.0f; rib.startNewSubPath (x, base); rib.lineTo (x, yTop); stroke (g, rib, 2.5f, 0.6f); }
        Path door; door.addRectangle (cx - 200, base - 200, 400, 200); stroke (g, door, 4);
        for (int i = 1; i < 5; ++i) g.drawLine (cx - 200 + i * 80.0f, base - 200, cx - 200 + i * 80.0f, base, 1.6f);
        auto hills = smoothHills (hz + 60, 70, 1.3f, 1.0f, 0, 300); stroke (g, hills, 3.5f, 0.8f);
        auto hills2 = smoothHills (hz + 60, 60, 1.1f, 2.0f, 1100, W); stroke (g, hills2, 3.5f, 0.8f);
        cloud (g, 1100, 260, 60);
    }
    else if (has ("Eco"))
    {
        for (int i = 0; i < 6; ++i)
        {
            const float s = 1.0f - i * 0.14f, a = 1.0f - i * 0.15f;
            Path left; left.startNewSubPath (0, 200 + i * 40.0f);
            left.lineTo (120 * s + i * 60, 240 + i * 50.0f); left.lineTo (260 * s + i * 70, 330 + i * 40.0f); left.lineTo (520 - i * 10.0f, hz + 120 - i * 10.0f);
            Path right; right.startNewSubPath (W, 180 + i * 40.0f);
            right.lineTo (W - 140 * s - i * 60, 250 + i * 50.0f); right.lineTo (W - 300 * s - i * 70, 320 + i * 45.0f); right.lineTo (880 + i * 10.0f, hz + 120 - i * 10.0f);
            stroke (g, left, 5.0f - i * 0.6f, a); stroke (g, right, 5.0f - i * 0.6f, a);
        }
        Path river; river.startNewSubPath (600, H); river.cubicTo (660, hz + 200, 720, hz + 160, 700, hz + 100); stroke (g, river, 3.5f);
        birds (g, 640, 260, 3);
    }
    else if (has ("Carga"))
    {
        // avion de carga con el morro abierto, cargando en la plataforma
        Path ground; ground.startNewSubPath (0, hz + 90); ground.lineTo (W, hz + 90); stroke (g, ground, 3.0f);
        Path body; body.startNewSubPath (360, hz + 40); body.lineTo (1120, hz + 40); body.cubicTo (1200, hz + 40, 1240, hz - 20, 1240, hz - 60);
        body.lineTo (1240, hz - 120); body.cubicTo (1240, hz - 150, 1200, hz - 170, 1120, hz - 170); body.lineTo (420, hz - 170);
        stroke (g, body, 4.5f);
        Path nose; nose.startNewSubPath (420, hz - 170); nose.cubicTo (330, hz - 230, 300, hz - 160, 310, hz - 110); stroke (g, nose, 4.0f);   // morro levantado
        Path hold; hold.startNewSubPath (420, hz - 170); hold.lineTo (360, hz + 40); stroke (g, hold, 2.5f, 0.7f);
        Path tail; tail.startNewSubPath (1120, hz - 170); tail.lineTo (1190, hz - 330); tail.lineTo (1240, hz - 330); tail.lineTo (1230, hz - 140); stroke (g, tail, 4.0f);
        Path wing; wing.startNewSubPath (700, hz - 160); wing.lineTo (880, hz - 260); wing.lineTo (930, hz - 260); wing.lineTo (840, hz - 160); stroke (g, wing, 3.5f);
        for (int i = 0; i < 3; ++i) { Path box; box.addRectangle (140.0f + i * 70.0f, hz + 30 - (i % 2) * 60.0f, 64, 58); stroke (g, box, 3.0f, 0.85f); }
        Path ramp; ramp.startNewSubPath (360, hz + 40); ramp.lineTo (260, hz + 90); stroke (g, ramp, 3.0f);
        for (int k = 0; k < 4; ++k) g.drawEllipse (520.0f + k * 150, hz + 44, 40, 40, 1.8f);
    }
    else if (has ("Chispa"))
    {
        // la helice y el motor radial: la chispa del arranque
        const float cx = 700, cy = 480;
        g.setColour (Colours::white.withAlpha (0.95f));
        g.drawEllipse (cx - 150, cy - 150, 300, 300, 1.8f);
        for (int k = 0; k < 9; ++k) { const float a = k * MathConstants<float>::twoPi / 9; Path cyl; cyl.addRoundedRectangle (-22, -150, 44, 70, 10); cyl.applyTransform (AffineTransform::rotation (a).translated (cx, cy)); stroke (g, cyl, 2.6f, 0.85f); }
        for (int k = 0; k < 3; ++k)
        {
            const float a = -0.4f + k * MathConstants<float>::twoPi / 3;
            Path blade; blade.startNewSubPath (0, -40); blade.cubicTo (40, -180, 30, -330, 0, -380); blade.cubicTo (-30, -330, -40, -180, 0, -40);
            blade.applyTransform (AffineTransform::rotation (a).translated (cx, cy)); stroke (g, blade, 3.5f);
        }
        g.drawEllipse (cx - 40, cy - 40, 80, 80, 2.0f);
        Path spark; spark.addStar ({ 1060, 250 }, 8, 14, 46, 0.2f); stroke (g, spark, 3.0f);
        for (int i = 0; i < 5; ++i) { const float a = 0.3f + i * 0.5f; g.drawLine (1060 + std::cos (a) * 60, 250 + std::sin (a) * 60, 1060 + std::cos (a) * 95, 250 + std::sin (a) * 95, 1.6f); }
    }
    else if (has ("Diapas"))
    {
        // rosa de los vientos de la brujula: orientarse = afinar
        const float cx = 700, cy = 490, r = 330;
        g.setColour (Colours::white.withAlpha (0.95f));
        g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 1.8f);
        g.drawEllipse (cx - r * 0.82f, cy - r * 0.82f, 2 * r * 0.82f, 2 * r * 0.82f, 1.0f);
        for (int k = 0; k < 72; ++k) { const float a = k * MathConstants<float>::twoPi / 72, r1 = (k % 9 == 0) ? r * 0.86f : r * 0.93f; g.drawLine (cx + std::cos (a) * r, cy + std::sin (a) * r, cx + std::cos (a) * r1, cy + std::sin (a) * r1, k % 9 == 0 ? 1.8f : 1.0f); }
        for (int k = 0; k < 8; ++k)
        {
            const float a = k * MathConstants<float>::twoPi / 8 - MathConstants<float>::halfPi, len = (k % 2 == 0) ? r * 0.78f : r * 0.48f;
            Path pt; pt.startNewSubPath (cx, cy); pt.lineTo (cx + std::cos (a - 0.12f) * len * 0.22f, cy + std::sin (a - 0.12f) * len * 0.22f);
            pt.lineTo (cx + std::cos (a) * len, cy + std::sin (a) * len); pt.lineTo (cx + std::cos (a + 0.12f) * len * 0.22f, cy + std::sin (a + 0.12f) * len * 0.22f); pt.closeSubPath();
            stroke (g, pt, 2.6f, k % 2 == 0 ? 1.0f : 0.7f);
        }
        g.setFont (FontOptions (44.0f, Font::bold));
        g.drawText ("N", Rectangle<float> (cx - 30, cy - r - 70, 60, 50), Justification::centred);
    }
    else if (has ("Sonrisa"))
    {
        // el despegue: fin de pista, el avion rota y sube hacia el sol
        Path run; run.startNewSubPath (0, hz + 120); run.lineTo (760, hz + 60); stroke (g, run, 3.0f);
        Path run2; run2.startNewSubPath (0, hz + 190); run2.lineTo (780, hz + 90); stroke (g, run2, 3.0f);
        for (int i = 0; i < 6; ++i) { const float t = i / 6.0f; g.drawLine (60 + 680 * t, hz + 152 - 72 * t, 100 + 680 * t, hz + 148 - 72 * t, 1.8f); }
        Path climb; climb.startNewSubPath (760, hz + 70); climb.cubicTo (900, hz + 20, 1020, hz - 120, 1120, hz - 260);
        const float dashes[] { 16.0f, 12.0f }; Path d; PathStrokeType (2.0f).createDashedStroke (d, climb, dashes, 2);
        g.setColour (Colours::white.withAlpha (0.9f)); g.fillPath (d);
        planeSilhouette (g, 1140, hz - 290, 0.9f, 1.0f);
        sun (g, 1190, 190, 50);
        auto hills = smoothHills (hz + 60, 40, 1.6f, 0.9f, 780, W); stroke (g, hills, 2.5f, 0.7f);
    }
    else if (has ("Canal"))
    {
        // la carta de navegacion: una aerovia recta entre dos radiofaros (VOR)
        auto vor = [&] (float cx, float cy, float r)
        {
            g.setColour (Colours::white.withAlpha (0.9f));
            g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 1.6f);
            for (int k = 0; k < 36; ++k) { const float a = k * MathConstants<float>::twoPi / 36, r1 = k % 9 == 0 ? r * 0.8f : r * 0.9f;
                g.drawLine (cx + std::cos (a) * r, cy + std::sin (a) * r, cx + std::cos (a) * r1, cy + std::sin (a) * r1, 1.0f); }
            Path hex; for (int k = 0; k < 6; ++k) { const float a = k * MathConstants<float>::twoPi / 6; const Point<float> p (cx + std::cos (a) * 14, cy + std::sin (a) * 14); if (k == 0) hex.startNewSubPath (p); else hex.lineTo (p); }
            hex.closeSubPath(); stroke (g, hex, 2.0f);
        };
        vor (330, 560, 120); vor (1080, 330, 120);
        Path airway; airway.startNewSubPath (330, 560); airway.lineTo (1080, 330); stroke (g, airway, 3.5f);
        Path side; side.startNewSubPath (330, 590); side.lineTo (1080, 360); stroke (g, side, 1.2f, 0.5f);
        Path side2; side2.startNewSubPath (330, 530); side2.lineTo (1080, 300); stroke (g, side2, 1.2f, 0.5f);
        for (int k = 1; k < 4; ++k) { const float t = k / 4.0f; Path tri; const float x = 330 + 750 * t, y = 560 - 230 * t; tri.addTriangle (x, y - 10, x - 9, y + 7, x + 9, y + 7); stroke (g, tri, 1.8f); }
        auto coast = smoothHills (hz + 200, 40, 1.4f, 2.2f, 0, W); stroke (g, coast, 2.0f, 0.5f);
    }
    else if (has ("Pista"))
    {
        // "pista libre": la pista despejada en perspectiva, sin nadie; solo el eje y las marcas de umbral
        const float vx = 700, vy = hz - 10;
        Path l; l.startNewSubPath (260, H); l.lineTo (vx - 18, vy); stroke (g, l, 3.5f);
        Path r; r.startNewSubPath (1140, H); r.lineTo (vx + 18, vy); stroke (g, r, 3.5f);
        for (int i = 0; i < 9; ++i)   // eje discontinuo que se pierde en el horizonte
        {
            const float t0 = std::pow (i / 9.0f, 1.6f), t1 = std::pow ((i + 0.45f) / 9.0f, 1.6f);
            g.setColour (Colours::white.withAlpha (0.95f));
            g.drawLine (vx, H - (H - vy) * t0, vx, H - (H - vy) * t1, 3.0f * (1.0f - t0) + 0.8f);
        }
        for (int k = 0; k < 6; ++k)   // marcas de umbral al principio de la pista
        {
            const float x0 = 330 + k * 120.0f - (k >= 3 ? -20.0f : 0.0f);
            if (k == 3) continue;
            Path bar; bar.startNewSubPath (x0, H - 30); bar.lineTo (x0 + (vx - x0) * 0.12f, H - 30 - (H - vy) * 0.12f); stroke (g, bar, 5.0f, 0.8f);
        }
        auto hills = smoothHills (hz + 10, 35, 1.4f, 0.7f, 0, 560); stroke (g, hills, 2.5f, 0.7f);
        auto hills2 = smoothHills (hz + 10, 30, 1.2f, 1.9f, 840, W); stroke (g, hills2, 2.5f, 0.7f);
        Path sock; sock.startNewSubPath (1240, hz + 160); sock.lineTo (1240, hz + 60); stroke (g, sock, 2.0f, 0.7f);   // manga en calma, caida
        Path cone; cone.startNewSubPath (1240, hz + 62); cone.lineTo (1262, hz + 110); cone.lineTo (1250, hz + 112); cone.lineTo (1240, hz + 80); stroke (g, cone, 2.0f, 0.7f);
    }
    else if (has ("Turbulencia"))
    {
        // aire en calma: capas de estratos perfectamente lisas y un vuelo nivelado
        for (int i = 0; i < 6; ++i)
        {
            Path layer; const float y = 300.0f + i * 70.0f;
            layer.startNewSubPath (60, y); layer.cubicTo (400, y - 6, 1000, y + 6, W - 60, y);
            stroke (g, layer, 3.0f, 0.95f - i * 0.12f);
        }
        planeSilhouette (g, 700, 220, 1.1f, 1.0f);
        Path trail; trail.startNewSubPath (120, 220); trail.lineTo (620, 220); stroke (g, trail, 2.0f, 0.6f);
    }
    else
    {
        auto h = smoothHills (hz, 120, 1.0f, 0.0f); stroke (g, h, 5);
    }
}

// Genera el paisaje (una vez) con los bordes difuminados
inline juce::Image sceneImage (const juce::String& name, int variant = 0)
{
    juce::Image img (juce::Image::ARGB, (int) W, (int) H, true);
    {
        juce::Graphics g (img);
        drawScene (g, name, variant);
        lineBoost = 1.0f;
    }
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < bd.height; ++y)
        for (int x = 0; x < bd.width; ++x)
        {
            const float dx = (x - W * 0.5f) / (W * 0.5f), dy = (y - H * 0.55f) / (H * 0.5f);
            const float r = std::sqrt (dx * dx + dy * dy);
            const float k = juce::jlimit (0.0f, 1.0f, (1.05f - r) / 0.35f);
            if (k < 1.0f)
            {
                auto c = bd.getPixelColour (x, y);
                bd.setPixelColour (x, y, c.withMultipliedAlpha (k));
            }
        }
    return img;
}
} // namespace heq::scenery
