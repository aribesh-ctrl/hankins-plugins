#pragma once

// ============================================================================
//  Theme: identidad visual de The EQ, basada en el logotipo de Hankins Studio
//  (azul marino #203F57, sello circular con doble aro, avioneta, estrella y
//  tipografia geometrica en mayusculas espaciadas).
//  Las bandas conservan colores vivos, como en Pro-Q o Kirchhoff, para
//  distinguirlas de un vistazo.
// ============================================================================

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include "Scenery.h"

#include <atomic>

namespace heq::theme
{
// --- Colores de marca -------------------------------------------------------
const juce::Colour navy      { 0xff203f57 };   // azul del logotipo
const juce::Colour navyLight { 0xff2f5677 };
const juce::Colour navyDeep  { 0xff142c40 };   // fondo del visor
const juce::Colour ink       { 0xff0b1a27 };
const juce::Colour paper     { 0xfff3efe6 };   // crema (papel)
const juce::Colour paperDark { 0xffe4ddcf };
const juce::Colour white     { 0xffffffff };

// --- Numeros en pantalla: coma decimal (como en espanol) y nunca "-0,0" -------
inline juce::String num (double v, int decimals)
{
    const double r = std::pow (10.0, decimals);
    double q = std::round (v * r) / r;
    if (q == 0.0) q = 0.0;   // quita el signo de -0
    return juce::String (q, decimals).replaceCharacter ('.', ',');
}

// --- Tema (skin): 0 claro (crema y marino), 1 oscuro --------------------------
// Se cambia en vivo con el boton de la cabecera y se guarda para todos los
// plugins. HS_THEME=oscuro lo fuerza (capturas y pruebas).
inline std::atomic<int>& themeMode()
{
    static std::atomic<int> m { [] { if (auto* e = std::getenv ("HS_THEME")) return juce::String (e).startsWithIgnoreCase ("osc") || juce::String (e) == "1" ? 1 : 0; return -1; }() };
    return m;
}
inline bool isDark() { return themeMode().load() == 1; }
// Tema guardado: por defecto, el mismo para toda la coleccion ("tema", claro).
// Un plugin puede tener su propio tema y otro por defecto (Caja Negra: oscuro de serie).
struct ThemePref { const char* key = "tema"; int fallback = 0; };
inline ThemePref& themePref() { static ThemePref p; return p; }
// Fondo de los paneles y la cabecera
inline juce::Colour bg()       { return isDark() ? juce::Colour (0xff161c24) : paper; }
// Fondo de la barra de presets
inline juce::Colour bg2()      { return isDark() ? juce::Colour (0xff1e2630) : paperDark; }
// Texto, filetes y contornos sobre el fondo
inline juce::Colour fg()       { return isDark() ? juce::Colour (0xffe4ddcd) : navy; }
// Relleno solido (pastilla del preset, cuerpo de los mandos) y su texto
inline juce::Colour fill()     { return isDark() ? juce::Colour (0xff2c4a63) : navy; }
inline juce::Colour onFill()   { return isDark() ? juce::Colour (0xfff0ebe0) : paper; }
// Acento neutro de los mandos de salida, mezcla...
inline juce::Colour neutral()  { return isDark() ? juce::Colour (0xff8fb0cc) : navyLight; }

// Fondo de panel "de maquina": el color de la placa original mezclado con el papel,
// para que se vea de un vistazo en que equipo se inspira cada modo.
//  Pultec EQP-1A: placa gris azulado acero con rotulos dorados.
//  Neve 1073: gris azulado claro "Neve" con acentos rojos.
//  LA-2A (opto): gris plata con acento crema.  1176 (FET): negro con acento plata/azul.
//  SSL bus: gris marengo con acento rojo/azul.  Fairchild 670: gris claro con acento negro.
enum class Machine { None = 0, Pultec, Neve, Opto, Fet, SslBus, Vari };
inline juce::Colour machinePlate (Machine m)
{
    switch (m)
    {
        case Machine::Pultec: return juce::Colour (0xff4f6274);
        case Machine::Neve:   return juce::Colour (0xff7d93a8);
        case Machine::Opto:   return juce::Colour (0xffa3a6a8);
        case Machine::Fet:    return juce::Colour (0xff1d1f22);
        case Machine::SslBus: return juce::Colour (0xff3b4046);
        case Machine::Vari:   return juce::Colour (0xffb9b4a6);
        default:              return bg();
    }
}
inline juce::Colour machineAccent (Machine m)
{
    switch (m)
    {
        case Machine::Pultec: return juce::Colour (0xffc9a456);
        case Machine::Neve:   return juce::Colour (0xffc23b32);
        case Machine::Opto:   return juce::Colour (0xffe2d4b0);
        case Machine::Fet:    return juce::Colour (0xff6fa2d6);
        case Machine::SslBus: return juce::Colour (0xffd04a3c);
        case Machine::Vari:   return juce::Colour (0xff2a2a2a);
        default:              return fg();
    }
}
inline void paintMachinePanel (juce::Graphics& g, juce::Rectangle<int> r, Machine m, float amount = 0.2f)
{
    if (m == Machine::None) return;
    g.setColour (bg().interpolatedWith (machinePlate (m), isDark() ? amount * 1.2f : amount));
    g.fillRect (r);
    g.setColour (machineAccent (m).withAlpha (0.85f));
    g.fillRect (r.getX(), r.getY(), r.getWidth(), 3);
}

// Colores fijados a mano en un componente (setColour) siguen al tema: si el
// color coincide con un papel del tema (en claro o en oscuro), se sustituye.
inline bool sameRgb (juce::Colour a, juce::uint32 b) { return (a.getARGB() & 0xffffff) == (b & 0xffffff); }
inline bool isFgLike (juce::Colour c)      { return sameRgb (c, navy.getARGB()) || sameRgb (c, 0xffe4ddcd); }
inline bool isBgLike (juce::Colour c)      { return sameRgb (c, paper.getARGB()) || sameRgb (c, 0xff161c24); }
inline bool isNeutralLike (juce::Colour c) { return sameRgb (c, navyLight.getARGB()) || sameRgb (c, 0xff8fb0cc); }
inline juce::Colour themedText (juce::Colour c) { return isFgLike (c) ? fg().withAlpha (c.getFloatAlpha()) : c; }

// --- Fondo de las pantallas: paletas en estudio --------------------------------
// 0 Noche (azul marino, la actual) · 1 Grafito · 2 Verde cabina · 3 Crepusculo
// Para previsualizar: variable de entorno HS_PALETTE=0..3 y HS_ACTIVITY=0..1
// (tinte que crece con lo que el plugin esta haciendo: idea en estudio).
inline int paletteIndex()
{
    static const int p = [] { if (auto* e = std::getenv ("HS_PALETTE")) return juce::jlimit (0, 3, juce::String (e).getIntValue()); return 0; }();
    return p;
}
inline float previewActivity()
{
    static const float a = [] { if (auto* e = std::getenv ("HS_ACTIVITY")) return juce::jlimit (0.0f, 1.0f, juce::String (e).getFloatValue()); return 0.0f; }();
    return a;
}
inline juce::Colour displayTop (float activity = -1.0f)
{
    static const juce::uint32 c[] { 0xff203f57, 0xff2a2f36, 0xff2c3b34, 0xff2e3452 };
    const float a = activity < 0 ? previewActivity() : activity;
    return juce::Colour (c[paletteIndex()]).interpolatedWith (juce::Colour (0xff6a4a2a), 0.35f * a);
}
inline juce::Colour displayBottom (float activity = -1.0f)
{
    static const juce::uint32 c[] { 0xff142c40, 0xff16191e, 0xff18221d, 0xff1a1e33 };
    const float a = activity < 0 ? previewActivity() : activity;
    return juce::Colour (c[paletteIndex()]).interpolatedWith (juce::Colour (0xff3a2614), 0.25f * a);
}

// --- Colores de las bandas (herramientas) -------------------------------------
inline juce::Colour bandColour (int band)
{
    static const juce::uint32 c[8] { 0xffe5484d, 0xfff5a524, 0xfff2d64b, 0xff46c46e,
                                     0xff2ec5ce, 0xff4d8df7, 0xff9b6cf2, 0xffe46bbe };
    return juce::Colour (c[band & 7]);
}

// --- Tipografia: Montserrat (licencia OFL), cercana a la del logotipo --------
inline juce::Typeface::Ptr typeface (int weight)
{
    static auto medium   = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratMedium_ttf,   BinaryData::MontserratMedium_ttfSize);
    static auto semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, BinaryData::MontserratSemiBold_ttfSize);
    static auto bold     = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratBold_ttf,     BinaryData::MontserratBold_ttfSize);
    return weight >= 700 ? bold : weight >= 600 ? semibold : medium;
}

// Vista al 75 %: los textos pequenos (rotulos, escalas) crecen un poco para seguir
// leyendose; se compensa con menos espaciado entre letras para que quepan igual.
inline std::atomic<float>& smallTextBoost() { static std::atomic<float> b { 1.0f }; return b; }

inline juce::Font font (float height, int weight = 500, float kerning = 0.0f)
{
    if (height < 11.5f)
    {
        const float b = smallTextBoost().load();
        if (b > 1.0f) { const float nh = std::min (11.5f, height * b); kerning = kerning * height / nh - (nh / height - 1.0f) * 0.25f; height = nh; }
    }
    return juce::Font (juce::FontOptions (typeface (weight)).withHeight (height)).withExtraKerningFactor (kerning);
}

inline juce::Image logoBadge (bool whiteVersion)
{
    return whiteVersion ? juce::ImageCache::getFromMemory (BinaryData::logo_badge_white_png, BinaryData::logo_badge_white_pngSize)
                        : juce::ImageCache::getFromMemory (BinaryData::logo_badge_navy_png,  BinaryData::logo_badge_navy_pngSize);
}

// Marca de agua de las pantallas: paisaje a linea propio de cada plugin
// (antes, la avioneta del logotipo). Ver Scenery.h.
constexpr float kSceneOpacity = 0.30f;
inline juce::Image plane()
{
   #ifdef JucePlugin_Name
    static const juce::Image img = scenery::sceneImage (JucePlugin_Name);
   #else
    static const juce::Image img = scenery::sceneImage ("");
   #endif
    return img;
}

// Estrella de cinco puntas (la del logotipo)
inline juce::Path star (juce::Point<float> c, float r)
{
    juce::Path p;
    p.addStar (c, 5, r * 0.42f, r, 0.0f);
    return p;
}

// ============================================================================
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel() { applyTheme(); }

    // Vuelve a poner los colores del tema en uso (al cambiar de skin)
    void applyTheme()
    {
        setColour (juce::ComboBox::backgroundColourId, bg());
        setColour (juce::ComboBox::textColourId, fg());
        setColour (juce::ComboBox::outlineColourId, fg().withAlpha (0.55f));
        setColour (juce::ComboBox::arrowColourId, fg());
        setColour (juce::PopupMenu::backgroundColourId, navyDeep);
        setColour (juce::PopupMenu::textColourId, paper);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, navyLight);
        setColour (juce::PopupMenu::highlightedTextColourId, white);
        setColour (juce::Label::textColourId, fg());
        setColour (juce::Slider::textBoxTextColourId, fg());
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, fg().withAlpha (0.25f));
        setColour (juce::TextEditor::textColourId, fg());
        setColour (juce::TextEditor::highlightColourId, fg().withAlpha (0.25f));
        setColour (juce::CaretComponent::caretColourId, fg());
        setColour (juce::TooltipWindow::backgroundColourId, navyDeep);
        setColour (juce::TooltipWindow::textColourId, paper);
        setColour (juce::TooltipWindow::outlineColourId, navy);
    }

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override { return typeface (500); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (12.5f, 600); }
    juce::Font getPopupMenuFont() override { return font (13.0f, 500); }
    juce::Font getLabelFont (juce::Label&) override { return font (11.5f, 600, 0.06f); }

    // Mando giratorio. Por defecto: circulo marino con doble aro (como el sello
    // del logo) y arco de valor en el color de la banda. Los modos que emulan
    // una maquina piden su propio estilo con la propiedad "hsKnob" del Slider:
    //   britanico (consola: faldon metalico y tapa de color), valvulas (pasiva:
    //   puntero negro sobre esfera numerada), optico (nivelador: mando negro sobre
    //   placa plateada), fet (mando negro estriado), mustang (baquelita con
    //   faldon), formacion (bus: mando gris con tapa de color).
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
        if (isNeutralLike (accent)) accent = neutral(); else accent = themedText (accent);
        const bool enabled = s.isEnabled();
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
        auto r = bounds.withSizeKeepingCentre (size, size);
        const auto c = r.getCentre();
        const float radius = size * 0.5f;
        const float a1 = startAngle + pos * (endAngle - startAngle);
        const juce::String style = s.getProperties().getWithDefault ("hsKnob", juce::String()).toString();
        if (style.isNotEmpty())
        {
            if (! enabled) g.beginTransparencyLayer (0.45f);
            drawVintageKnob (g, style, c, radius, a1, startAngle, endAngle, accent);
            if (! enabled) g.endTransparencyLayer();
            return;
        }
        const float track = juce::jmax (2.5f, radius * 0.11f);

        // Pista
        juce::Path bgArc;
        bgArc.addCentredArc (c.x, c.y, radius - track, radius - track, 0.0f, startAngle, endAngle, true);
        g.setColour (fg().withAlpha (isDark() ? 0.18f : 0.14f));
        g.strokePath (bgArc, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Valor (bipolar si el rango cruza el cero)
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroPos = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
        const float a0 = startAngle + zeroPos * (endAngle - startAngle);
        juce::Path val;
        val.addCentredArc (c.x, c.y, radius - track, radius - track, 0.0f, juce::jmin (a0, a1), juce::jmax (a0, a1), true);
        g.setColour (enabled ? accent : fg().withAlpha (0.3f));
        g.strokePath (val, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Cuerpo con doble aro
        const float body = radius - track * 2.4f;
        g.setColour (enabled ? fill() : fill().withAlpha (0.45f));
        g.fillEllipse (juce::Rectangle<float> (body * 2, body * 2).withCentre (c));
        g.setColour (onFill().withAlpha (0.85f));
        g.drawEllipse (juce::Rectangle<float> (body * 2, body * 2).withCentre (c).reduced (body * 0.16f), 0.8f);

        // Indicador
        const float ang = a1 - juce::MathConstants<float>::halfPi;
        const auto p1 = c + juce::Point<float> (std::cos (ang), std::sin (ang)) * (body * 0.25f);
        const auto p2 = c + juce::Point<float> (std::cos (ang), std::sin (ang)) * (body * 0.78f);
        g.setColour (white);
        g.drawLine ({ p1, p2 }, juce::jmax (1.6f, body * 0.12f));
    }

    static juce::Point<float> polar (juce::Point<float> c, float rad, float angle)
    {
        const float a = angle - juce::MathConstants<float>::halfPi;
        return c + juce::Point<float> (std::cos (a), std::sin (a)) * rad;
    }

    // Escala impresa alrededor del mando (como en el panel de la maquina)
    static void drawScale (juce::Graphics& g, juce::Point<float> c, float r0, float r1, float a0, float a2, juce::Colour col, int ticks, bool numbers)
    {
        g.setColour (col);
        for (int i = 0; i < ticks; ++i)
        {
            const float t = i / (float) (ticks - 1), a = a0 + t * (a2 - a0);
            const bool major = (i % 5 == 0) || i == ticks - 1;
            g.drawLine ({ polar (c, major ? r0 : r0 + (r1 - r0) * 0.45f, a), polar (c, r1, a) }, major ? 1.3f : 0.8f);
        }
        if (numbers)
        {
            g.setFont (font (juce::jlimit (6.5f, 9.0f, r1 * 0.2f), 600));
            for (int i = 0; i <= 10; i += 2)
            {
                const float a = a0 + (i / 10.0f) * (a2 - a0);
                const auto p = polar (c, r1 + r1 * 0.16f, a);
                g.drawText (juce::String (i), juce::Rectangle<float> (16, 10).withCentre (p), juce::Justification::centred);
            }
        }
    }

    static void drawVintageKnob (juce::Graphics& g, const juce::String& style, juce::Point<float> c, float R,
                                 float a, float a0, float a2, juce::Colour accent)
    {
        using juce::Colour;
        auto circle = [&] (float rad) { return juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c); };
        auto radialFill = [&] (float rad, Colour top, Colour bottom)
        {
            juce::ColourGradient gr (top, c.x - rad * 0.4f, c.y - rad * 0.6f, bottom, c.x + rad * 0.5f, c.y + rad * 0.8f, true);
            g.setGradientFill (gr); g.fillEllipse (circle (rad));
        };
        auto pointer = [&] (float from, float to, Colour col, float wdt) { g.setColour (col); g.drawLine ({ polar (c, from, a), polar (c, to, a) }, wdt); };
        const Colour scaleCol = fg().withAlpha (0.65f);
        const float sh = juce::jmax (1.0f, R * 0.05f);
        auto shadow = [&] (float rad) { g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillEllipse (circle (rad).translated (0, sh)); };

        if (style == "walkie")
        {
            // Mando de walkie-talkie: de goma negra con dientes anchos (el canal / volumen de arriba
            // del aparato), escala numerada alrededor y flecha blanca en relieve.
            const Colour rubber (0xff1b1c1e), rubberTop (0xff2c2e31), mark (0xfff4f4ef);
            drawScale (g, c, R * 0.80f, R * 0.88f, a0, a2, scaleCol, 11, true);
            juce::Path val; val.addCentredArc (c.x, c.y, R * 0.75f, R * 0.75f, 0.0f, a0, a, true);
            g.setColour (accent); g.strokePath (val, juce::PathStrokeType (R * 0.05f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            // silueta dentada: 12 dientes redondeados que giran con el mando
            const int teeth = 12;
            juce::Path gear;
            for (int i = 0; i <= teeth * 8; ++i)
            {
                const float t = a + i * juce::MathConstants<float>::twoPi / (teeth * 8);
                const float phase = std::fmod ((float) i, 8.0f) / 8.0f;                 // 0..1 dentro de cada diente
                const float bump = 0.5f + 0.5f * std::cos (phase * juce::MathConstants<float>::twoPi);
                const float rad = R * (0.58f + 0.08f * bump);
                const auto pt = polar (c, rad, t);
                if (i == 0) gear.startNewSubPath (pt); else gear.lineTo (pt);
            }
            gear.closeSubPath();
            g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillPath (gear, juce::AffineTransform::translation (0, sh));
            g.setColour (rubber); g.fillPath (gear);
            g.setColour (Colour (0xff0c0d0e)); g.strokePath (gear, juce::PathStrokeType (1.0f));
            // cara superior algo mas clara, con un aro como el de la goma moldeada
            radialFill (R * 0.48f, rubberTop, rubber);
            g.setColour (Colour (0xff3a3d41)); g.drawEllipse (circle (R * 0.48f), 1.0f);
            // flecha blanca en relieve, apuntando al borde
            juce::Path arrow;
            arrow.startNewSubPath (polar (c, R * 0.56f, a));
            arrow.lineTo (polar (c, R * 0.38f, a - 0.22f));
            arrow.lineTo (polar (c, R * 0.38f, a + 0.22f));
            arrow.closeSubPath();
            g.setColour (mark); g.fillPath (arrow);
            g.drawLine ({ polar (c, R * 0.10f, a), polar (c, R * 0.40f, a) }, juce::jmax (1.6f, R * 0.05f));
            return;
        }
        if (style == "radio")
        {
            // Mando de radio de avion (VHF/COM): doble mando concentrico. Faldon grande estriado
            // y mando pequeno encima con su marca; el arco de color en la escala dice el valor.
            const Colour metal (0xff2a2e33), ridge (0xff4a5058), capC (0xff16191c), mark (0xfff2f2ec);
            drawScale (g, c, R * 0.86f, R * 0.98f, a0, a2, scaleCol, 21, false);
            juce::Path val; val.addCentredArc (c.x, c.y, R * 0.80f, R * 0.80f, 0.0f, a0, a, true);
            g.setColour (accent); g.strokePath (val, juce::PathStrokeType (R * 0.07f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            // mando exterior (gira con el valor): 24 estrias anchas, como los de las radios de cabina
            shadow (R * 0.72f);
            g.setColour (metal); g.fillEllipse (circle (R * 0.72f));
            for (int k = 0; k < 24; ++k)
            {
                const float t = a + k * juce::MathConstants<float>::twoPi / 24.0f;
                juce::Path flute; flute.addCentredArc (c.x, c.y, R * 0.68f, R * 0.68f, 0.0f, t - 0.07f, t + 0.07f, true);
                g.setColour (ridge); g.strokePath (flute, juce::PathStrokeType (R * 0.08f));
            }
            g.setColour (Colour (0xff1d2024)); g.drawEllipse (circle (R * 0.72f), 1.2f);
            // escalon entre los dos mandos
            g.setColour (Colour (0xff0e1012)); g.fillEllipse (circle (R * 0.50f));
            // mando interior con su marca blanca
            shadow (R * 0.42f);
            radialFill (R * 0.42f, Colour (0xff3a3f45), capC);
            g.setColour (Colour (0xff4a5058)); g.drawEllipse (circle (R * 0.42f), 1.0f);
            pointer (R * 0.10f, R * 0.40f, mark, juce::jmax (2.0f, R * 0.07f));
            // muesca en el mando exterior, alineada con la marca
            g.setColour (mark.withAlpha (0.8f)); g.fillEllipse (circle (R * 0.035f).withCentre (polar (c, R * 0.62f, a)));
            return;
        }
        if (style == "cabina")
        {
            // Mando de cabina: cuerpo negro moleteado, indice blanco y arco ambar en la escala (como los de un panel de avion)
            const Colour amber (0xfff2b544), bezel (0xff2b3440);
            drawScale (g, c, R * 0.86f, R * 0.98f, a0, a2, scaleCol, 11, false);
            juce::Path val; val.addCentredArc (c.x, c.y, R * 0.80f, R * 0.80f, 0.0f, a0, a, true);
            g.setColour (accent); g.strokePath (val, juce::PathStrokeType (R * 0.07f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            shadow (R * 0.70f);
            g.setColour (bezel); g.fillEllipse (circle (R * 0.70f));
            g.setColour (Colour (0xff0d1116)); g.fillEllipse (circle (R * 0.62f));
            g.setColour (Colour (0xff3a4552));   // moleteado
            for (int k = 0; k < 40; ++k)
            {
                const float t = k * juce::MathConstants<float>::twoPi / 40.0f;
                g.drawLine ({ polar (c, R * 0.62f, t), polar (c, R * 0.54f, t) }, 1.0f);
            }
            g.setColour (Colour (0xff151b22)); g.fillEllipse (circle (R * 0.44f));
            pointer (R * 0.12f, R * 0.60f, juce::Colours::white, juce::jmax (2.0f, R * 0.07f));
            g.setColour (amber); g.fillEllipse (circle (R * 0.06f).withCentre (polar (c, R * 0.30f, a)));
            return;
        }
        if (style == "carta")
        {
            // Rosa de compas de una carta de navegacion: cara de papel, escala de rumbos y aguja de ruta magenta
            const bool dk = isDark();
            const Colour paperC = dk ? Colour (0xff142238) : Colour (0xffe7eedc);
            const Colour ink    = dk ? Colour (0xffe8eef8) : Colour (0xff1f3b63);
            const Colour route  = dk ? Colour (0xffd36fc3) : Colour (0xff9a3b8a);
            const float face = R * 0.78f;
            // valor: arco del color de la seccion por fuera de la escala
            juce::Path val; val.addCentredArc (c.x, c.y, R * 0.94f, R * 0.94f, 0.0f, a0, a, true);
            g.setColour (ink.withAlpha (0.15f));
            { juce::Path bg; bg.addCentredArc (c.x, c.y, R * 0.94f, R * 0.94f, 0.0f, a0, a2, true); g.strokePath (bg, juce::PathStrokeType (R * 0.08f)); }
            g.setColour (accent); g.strokePath (val, juce::PathStrokeType (R * 0.08f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            g.setColour (paperC); g.fillEllipse (circle (face));
            g.setColour (ink); g.drawEllipse (circle (face), 1.4f);
            for (int k = 0; k < 36; ++k)   // escala de rumbos cada 10 grados
            {
                const float t = k * juce::MathConstants<float>::twoPi / 36.0f;
                const float len = k % 9 == 0 ? face * 0.22f : face * 0.11f;
                g.drawLine ({ polar (c, face, t), polar (c, face - len, t) }, k % 9 == 0 ? 1.3f : 0.8f);
            }
            // aguja de rumbo: flecha magenta con borde claro
            juce::Path needle;
            const auto tip = polar (c, face * 0.86f, a), tail = polar (c, face * 0.36f, a + juce::MathConstants<float>::pi);
            const auto l = polar (c, face * 0.16f, a - juce::MathConstants<float>::halfPi), rr = polar (c, face * 0.16f, a + juce::MathConstants<float>::halfPi);
            needle.startNewSubPath (tip); needle.lineTo (l); needle.lineTo (tail); needle.lineTo (rr); needle.closeSubPath();
            g.setColour (paperC); g.strokePath (needle, juce::PathStrokeType (2.6f));
            g.setColour (route); g.fillPath (needle);
            g.setColour (ink); g.fillEllipse (circle (face * 0.09f));
            return;
        }
        if (style == "britanico")
        {
            // faldon metalico con estrias y tapa de color (el color de la seccion)
            drawScale (g, c, R * 0.86f, R * 0.98f, a0, a2, scaleCol, 11, false);
            const float skirt = R * 0.76f, cap = R * 0.46f;
            shadow (skirt);
            radialFill (skirt, Colour (0xffd9dcdf), Colour (0xff70767c));
            g.setColour (Colour (0xff4a5056).withAlpha (0.5f));
            for (int i = 0; i < 36; ++i) { const float t = i * juce::MathConstants<float>::twoPi / 36; g.drawLine ({ polar (c, skirt * 0.82f, t), polar (c, skirt * 0.97f, t) }, 0.6f); }
            g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawEllipse (circle (skirt), 0.8f);
            pointer (cap * 1.02f, skirt * 0.98f, Colour (0xff1c1c1c), juce::jmax (1.6f, R * 0.07f));   // marca en el faldon
            const Colour capCol = accent.getSaturation() < 0.25f ? Colour (0xff5c6873) : accent;
            radialFill (cap, capCol.brighter (0.35f), capCol.darker (0.45f));
            g.setColour (juce::Colours::black.withAlpha (0.3f)); g.drawEllipse (circle (cap), 0.8f);
            pointer (cap * 0.15f, cap * 0.92f, juce::Colours::white.withAlpha (0.95f), juce::jmax (1.4f, R * 0.06f));
        }
        else if (style == "valvulas")
        {
            // esfera numerada 0-10 y puntero negro de "cabeza de pollo"
            drawScale (g, c, R * 0.74f, R * 0.84f, a0, a2, scaleCol, 21, R > 30.0f);
            const float hub = R * 0.36f, tip = R * 0.8f;
            juce::Path ptr;
            ptr.addCentredArc (0, 0, hub, hub, 0.0f, juce::MathConstants<float>::halfPi * 0.55f, juce::MathConstants<float>::twoPi - juce::MathConstants<float>::halfPi * 0.55f, true);
            ptr.lineTo (-hub * 0.32f, -tip); ptr.quadraticTo (0, -tip - hub * 0.25f, hub * 0.32f, -tip); ptr.closeSubPath();
            ptr.startNewSubPath (0, 0);
            juce::Path tail; tail.addRoundedRectangle (-hub * 0.42f, 0, hub * 0.84f, hub * 1.45f, hub * 0.4f);
            ptr.addPath (tail);
            ptr.applyTransform (juce::AffineTransform::rotation (a).translated (c.x, c.y));
            g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillPath (ptr, juce::AffineTransform::translation (0, sh));
            juce::ColourGradient gr (Colour (0xff4a4a4a), c.x - hub, c.y - hub, Colour (0xff0e0e0e), c.x + hub, c.y + hub, false);
            g.setGradientFill (gr); g.fillPath (ptr);
            pointer (hub * 0.5f, tip * 0.95f, juce::Colours::white.withAlpha (0.9f), juce::jmax (1.2f, R * 0.045f));
            g.setColour (Colour (0xff8a8a8a)); g.fillEllipse (circle (hub * 0.22f));
        }
        else if (style == "optico")
        {
            // placa plateada con escala y mando negro grande
            const float plate = R * 0.98f, knob = R * 0.64f;
            radialFill (plate, Colour (0xffe6e7e8), Colour (0xffa9adb1));
            g.setColour (juce::Colours::black.withAlpha (0.25f)); g.drawEllipse (circle (plate), 0.8f);
            drawScale (g, c, R * 0.74f, R * 0.9f, a0, a2, Colour (0xff202326), 11, false);
            shadow (knob);
            radialFill (knob, Colour (0xff3b3d40), Colour (0xff0b0c0d));
            g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawEllipse (circle (knob * 0.8f), 0.8f);
            pointer (knob * 0.2f, knob * 0.94f, juce::Colours::white, juce::jmax (1.6f, R * 0.07f));
        }
        else if (style == "fet")
        {
            // mando negro estriado y escala fina
            drawScale (g, c, R * 0.82f, R * 0.96f, a0, a2, scaleCol, 11, false);
            const float knob = R * 0.7f;
            juce::Path fl;
            const int n = 20;
            for (int i = 0; i <= n * 2; ++i)
            {
                const float t = i * juce::MathConstants<float>::pi / n, rr = (i % 2 == 0) ? knob : knob * 0.92f;
                const auto p = polar (c, rr, t + a);
                if (i == 0) fl.startNewSubPath (p); else fl.lineTo (p);
            }
            fl.closeSubPath();
            g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillPath (fl, juce::AffineTransform::translation (0, sh));
            juce::ColourGradient gr (Colour (0xff3c3c3c), c.x - knob * 0.5f, c.y - knob * 0.7f, Colour (0xff070707), c.x + knob * 0.5f, c.y + knob * 0.8f, false);
            g.setGradientFill (gr); g.fillPath (fl);
            radialFill (knob * 0.62f, Colour (0xff2c2c2c), Colour (0xff111111));
            pointer (knob * 0.1f, knob * 0.86f, juce::Colours::white, juce::jmax (1.5f, R * 0.06f));
        }
        else if (style == "mustang")
        {
            // baquelita marron con faldon grabado y flecha en el borde
            drawScale (g, c, R * 0.86f, R * 0.98f, a0, a2, scaleCol, 11, false);
            const float skirt = R * 0.8f, cap = R * 0.52f;
            shadow (skirt);
            radialFill (skirt, Colour (0xff5a4232), Colour (0xff1e140e));
            g.setColour (Colour (0xffc9b79c).withAlpha (0.35f));
            for (int i = 0; i < 24; ++i) { const float t = i * juce::MathConstants<float>::twoPi / 24; g.drawLine ({ polar (c, cap * 1.08f, t), polar (c, skirt * 0.95f, t) }, 0.6f); }
            juce::Path arrow; arrow.addTriangle (0, -skirt * 0.98f, -R * 0.09f, -skirt * 0.76f, R * 0.09f, -skirt * 0.76f);
            g.setColour (Colour (0xfff2ead8)); g.fillPath (arrow, juce::AffineTransform::rotation (a).translated (c.x, c.y));
            radialFill (cap, Colour (0xff5b4434), Colour (0xff160f0a));
            g.setColour (juce::Colours::white.withAlpha (0.18f)); g.drawEllipse (circle (cap * 0.72f).translated (-cap * 0.08f, -cap * 0.1f), 1.0f);
        }
        else   // formacion: mando gris de bus con tapa de color
        {
            drawScale (g, c, R * 0.84f, R * 0.97f, a0, a2, scaleCol, 11, false);
            const float knob = R * 0.7f, cap = R * 0.3f;
            shadow (knob);
            radialFill (knob, Colour (0xffb7bcc1), Colour (0xff5d6369));
            g.setColour (juce::Colours::black.withAlpha (0.3f)); g.drawEllipse (circle (knob), 0.8f);
            pointer (cap * 1.05f, knob * 0.95f, Colour (0xff15181b), juce::jmax (1.6f, R * 0.07f));
            const Colour capCol = accent.getSaturation() < 0.25f ? Colour (0xff3d454d) : accent;
            radialFill (cap, capCol.brighter (0.3f), capCol.darker (0.35f));
        }
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) width, (float) height).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

        juce::Path arrow;
        const float ax = (float) width - 14.0f, ay = (float) height * 0.5f;
        arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        g.fillPath (arrow);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (10, 1, box.getWidth() - 28, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centredLeft);
    }

    // Interruptores tipo pastilla
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto accent = themedText (b.findColour (juce::ToggleButton::tickColourId));
        if (isDark() && isFgLike (accent)) accent = juce::Colour (0xff3f6a8c);   // en oscuro, "encendido" en azul, no en crema
        const bool on = b.getToggleState();

        g.setColour (on ? accent : bg());
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (on ? accent.darker (0.3f) : fg().withAlpha (over ? 0.8f : 0.5f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

        const auto textCol = on ? (accent.getPerceivedBrightness() > 0.6f ? ink : white) : fg();
        g.setColour (b.isEnabled() ? textCol : textCol.withAlpha (0.4f));
        g.setFont (font (11.0f, 700, 0.12f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), juce::Justification::centred, 1);
    }

    // Caja de valor de los mandos: admite escribir con coma ("3,5") ademas de punto
    struct CommaLabel : juce::Label
    {
        void textWasEdited() override { setText (getText().replaceCharacter (',', '.'), juce::dontSendNotification); }
    };
    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* base = juce::LookAndFeel_V4::createSliderTextBox (s);
        auto* l = new CommaLabel();
        l->setKeyboardType (juce::TextInputTarget::decimalKeyboard);
        for (int id : { (int) juce::Label::textColourId, (int) juce::Label::backgroundColourId, (int) juce::Label::outlineColourId,
                        (int) juce::TextEditor::textColourId, (int) juce::TextEditor::backgroundColourId, (int) juce::TextEditor::outlineColourId,
                        (int) juce::TextEditor::highlightColourId })
            l->setColour (id, base->findColour (id));
        delete base;
        l->setFont (font (11.5f, 600));
        l->setJustificationType (juce::Justification::centred);
        return l;
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (11.0f, 700, 0.1f); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgIn, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const auto bg = isBgLike (bgIn) ? heq::theme::bg() : isFgLike (bgIn) ? fill() : bgIn;
        g.setColour (down ? bg.darker (0.15f) : over ? bg.brighter (0.05f) : bg);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (fg().withAlpha (0.5f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
    }

    // Etiquetas de los mandos: siguen el tema (propiedad "hsFg" = opacidad)
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        const auto c = l.findColour (juce::Label::textColourId);
        if (isFgLike (c) && ! c.withAlpha (1.0f).isTransparent()) l.setColour (juce::Label::textColourId, fg().withAlpha (c.getFloatAlpha()));
        juce::LookAndFeel_V4::drawLabel (g, l);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        auto c = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
        const auto back = b.findColour (juce::TextButton::buttonColourId);
        if (isFgLike (back) && (isBgLike (c) || sameRgb (c, paper.getARGB()))) c = onFill();   // texto sobre relleno
        else c = themedText (c);
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (navyDeep);
        g.setColour (paper.withAlpha (0.25f));
        g.drawRect (0, 0, w, h, 1);
    }
};

} // namespace heq::theme
