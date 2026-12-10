// Hojas de referencia de los paisajes de fondo (para validar el diseño)
//   SceneSheet <salida.png>            todos, intensidad aumentada
//   SceneSheet <salida.png> real       todos, a la intensidad de la interfaz
//   SceneSheet <salida.png> opciones   tres opciones de los que faltan por decidir
#include <juce_gui_basics/juce_gui_basics.h>
#include "Scenery.h"
static juce::String U (const char* t) { return juce::String::fromUTF8 (t); }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String mode = argc > 2 ? juce::String (argv[2]) : juce::String();
    const float realOpacity = 0.30f;
    struct Cell { const char* name; int variant; const char* label; };
    std::vector<Cell> cells;
    int cols = 3;
    if (mode == "opciones")
    {
        cells = {
            { "Vuelo EQ", 0, "1 Vuelo EQ · A: colinas como curvas" }, { "Vuelo EQ", 1, "1 Vuelo EQ · B: mapa topográfico y ruta" }, { "Vuelo EQ", 2, "1 Vuelo EQ · C: el ala por la ventanilla" },
            { "Altitud", 0, "4 Altitud · A: sobre el mar de nubes" }, { "Altitud", 1, "4 Altitud · B: altímetro al máximo" }, { "Altitud", 2, "4 Altitud · C: estela hasta el techo" },
            { "Controlador", 0, "5 Controlador · A: cascos con micro" }, { "Controlador", 1, "5 Controlador · B: panel de radio 118.70" }, { "Controlador", 2, "5 Controlador · C: micro de mesa de la torre" },
            { "Torre", 0, "6 Torre · A: desde dentro" }, { "Torre", 1, "6 Torre · B: por fuera, con el radar" }, { "Torre", 2, "6 Torre · C: pista de noche, luces" },
            { "Niebla", 0, "7 Niebla · A: colinas entre bancos" }, { "Niebla", 1, "7 Niebla · B: la pista se pierde en la niebla" }, { "Niebla", 2, "7 Niebla · C: cimas sobre el valle" },
            { "Cleaner", 0, "10 Cleaner · A: lago en calma" }, { "Cleaner", 1, "10 Cleaner · B: limpiaparabrisas" }, { "Cleaner", 2, "10 Cleaner · C: cielo despejado (CAVOK)" },
            { "Eco", 0, "12 Eco Charlie · A: cañón" }, { "Eco", 1, "12 Eco Charlie · B: ondas entre montañas" }, { "Eco", 2, "12 Eco Charlie · C: formación que se repite" },
        };
    }
    else
    {
        cells = { { "Vuelo EQ", 0, "Vuelo EQ" }, { "Vuelo Raso BX", 0, "Vuelo Raso BX" }, { "Axial Compressor", 0, "Axial Compressor" }, { "Altitud", 0, "Altitud Máxima L" },
                  { "Controlador", 0, "Roger Vocal" }, { "Torre", 0, "Caja Negra" }, { "Niebla", 0, "Niebla NR" }, { "Brisa", 0, "Brissa" },
                  { "Karman", 0, "Kármán CP" }, { "Cleaner", 0, "Loud&Clear" }, { "Hangar", 0, "Hangar RB" }, { "Eco", 0, "Eco Charlie DL" },
                  { "Carga", 0, "Carga Pesada FT · avión de carga con el morro abierto" }, { "Chispa", 0, "Chispa XC · motor radial y hélice: la chispa" },
                  { "Diapason", 0, "Tuning · rosa de los vientos" }, { "Sonrisa", 0, "Sonrisa RS · el despegue" },
                  { "Turbulencia", 0, "Damper Resonances · aire en calma, vuelo nivelado" },
                  { "Pista Libre", 0, "Pista Libre GT · pista despejada" },
                  { "Canal Hankins", 0, "Canal Hankins CH · la aerovía entre dos radiofaros" } };
    }
    const bool real = mode == "real" || mode == "opciones";
    const int cw = 520, ch = 370, pad = 16, rows = ((int) cells.size() + cols - 1) / cols;
    juce::Image sheet (juce::Image::RGB, cols * (cw + pad) + pad, rows * (ch + pad + 26) + pad + 50, true);
    juce::Graphics g (sheet);
    g.fillAll (juce::Colour (0xfff3efe6));
    g.setColour (juce::Colour (0xff203f57));
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText (mode == "opciones" ? U ("Opciones para los paisajes por decidir · a la intensidad real (30 %)")
                                   : real ? U ("Paisajes a la intensidad real de la interfaz (30 %)") : U ("Paisajes de fondo · intensidad aumentada para verlos"),
                pad, 10, sheet.getWidth() - 2 * pad, 32, juce::Justification::centredLeft);
    for (size_t i = 0; i < cells.size(); ++i)
    {
        const int x = pad + (int) (i % cols) * (cw + pad), y = 50 + pad + (int) (i / cols) * (ch + pad + 26);
        juce::ColourGradient bg (juce::Colour (0xff203f57), 0, (float) y, juce::Colour (0xff142c40), 0, (float) (y + ch), false);
        g.setGradientFill (bg); g.fillRect (x, y, cw, ch);
        auto img = heq::scenery::sceneImage (cells[i].name, cells[i].variant);
        g.setOpacity (real ? realOpacity : 0.75f);
        g.drawImage (img, juce::Rectangle<float> ((float) x, (float) y, (float) cw, (float) ch), juce::RectanglePlacement::centred);
        g.setOpacity (1.0f);
        g.setColour (juce::Colour (0xff203f57));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (U (cells[i].label), x, y + ch + 4, cw, 22, juce::Justification::centredLeft);
    }
    juce::File out (argc > 1 ? argv[1] : "/tmp/scenes.png"); out.deleteFile();
    juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (sheet, os);
    return 0;
}
