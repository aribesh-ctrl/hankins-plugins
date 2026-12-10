// Renderiza la interfaz a PNG (para revisar el diseno sin DAW)
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "EqDisplay.h"
using namespace heq;
static void setP (TheEQAudioProcessor& p, const juce::String& id, float v)
{ auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double fs = 48000.0;
    auto p = std::make_unique<TheEQAudioProcessor>();
    p->setPlayConfigDetails (2, 2, fs, 512);
    p->prepareToPlay (fs, 512);
    struct B { int b; BandType t; float f, g, q; bool dyn; };
    for (auto x : { B { 0, BandType::LowCut, 35, 0, 0.707f, false }, B { 1, BandType::LowShelf, 110, 3.5f, 0.707f, false },
                    B { 2, BandType::Bell, 320, -4, 1.6f, false }, B { 4, BandType::Bell, 2500, -3, 2.5f, true },
                    B { 5, BandType::Bell, 5200, 2.5f, 1.0f, false }, B { 6, BandType::HighShelf, 11000, 4, 0.707f, false } })
    {
        setP (*p, ids::band (x.b, ids::type), (float) (int) x.t); setP (*p, ids::band (x.b, ids::freq), x.f);
        setP (*p, ids::band (x.b, ids::gain), x.g); setP (*p, ids::band (x.b, ids::q), x.q);
        setP (*p, ids::band (x.b, ids::on), 1); setP (*p, ids::band (x.b, ids::dynOn), x.dyn ? 1.0f : 0.0f);
    }
    setP (*p, ids::band (4, ids::threshold), -40);
    if (argc > 4) p->setCurrentProgram (atoi (argv[4]));
    if (std::getenv ("HS_SNAP_MESETA") != nullptr)   // banda de meseta (estilo Kirchhoff)
    {
        setP (*p, ids::band (3, ids::type), (float) (int) BandType::BandShelf); setP (*p, ids::band (3, ids::freq), 1200);
        setP (*p, ids::band (3, ids::gain), 6); setP (*p, ids::band (3, ids::q), 0.45f); setP (*p, ids::band (3, ids::slope), 4);
        setP (*p, ids::band (3, ids::on), 1);
    }
    if (auto* m = std::getenv ("HS_SNAP_MODE")) setP (*p, ids::eqMode, (float) atoi (m));
    if (auto* sb = std::getenv ("HS_SNAP_SOLO")) p->soloBand.store (atoi (sb));
    // Ruido rosa aproximado para el analizador
    juce::Random rng (1); juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    double b0=0,b1=0,b2=0;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    ed->setSize (argc > 2 ? atoi (argv[2]) : 1060, argc > 3 ? atoi (argv[3]) : 680);
    for (int i = 0; i < 120; ++i)
    {
        for (int n = 0; n < 512; ++n) { double w = rng.nextFloat()*2-1; b0=0.99765*b0+w*0.0990460; b1=0.96300*b1+w*0.2965164; b2=0.57000*b2+w*1.0526913;
            float v = (float) (0.12*(b0+b1+b2+w*0.1848));
            if (std::getenv ("HS_SNAP_TONES") != nullptr)   // resonancias para ver los picos marcados
            { const double t = (i * 512 + n) / fs; v = v * 0.3f + (float) (0.25 * std::sin (2*juce::MathConstants<double>::pi*180*t) + 0.12 * std::sin (2*juce::MathConstants<double>::pi*1240*t) + 0.06 * std::sin (2*juce::MathConstants<double>::pi*3520*t)); }
            buf.setSample (0,n,v); buf.setSample (1,n,v*0.9f); }
        p->processBlock (buf, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (12);
    }
    if (auto* e = std::getenv ("HS_SNAP_PEAK"))   // "fx,fy[,grab]"
    {
        auto parts = juce::StringArray::fromTokens (e, ",", "");
        std::function<void (juce::Component&)> find = [&] (juce::Component& c)
        {
            if (auto* d = dynamic_cast<EqDisplay*> (&c)) d->captureMouse (parts[0].getFloatValue(), parts[1].getFloatValue(), parts.size() > 2);
            for (auto* ch : c.getChildren()) find (*ch);
        };
        find (*ed);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshot.png"));
    out.deleteFile(); juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
    ed.reset();
    return 0;
}
