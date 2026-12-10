// Renderiza la interfaz de un plugin de la coleccion a PNG, con una senal de
// prueba (bajo + bombo) pasando por el analizador.
#include "DrumSignal.h"
#include "Theme.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

#if HS_TORRE
juce::MemoryBlock hsTorrePdf (juce::AudioProcessor& p);
#endif

int main (int argc, char** argv)
{
    if (auto* sc = std::getenv ("HS_SCALE")) if (atof (sc) < 0.99) heq::theme::smallTextBoost() = 1.15f;   // como la vista al 75 %
    juce::ScopedJuceInitialiser_GUI init;
    const double fs = 48000.0;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (2, 2, fs, 512);
    p->prepareToPlay (fs, 512);

    // Preset: por numero, o por parte del nombre si el argumento no es un numero
    if (argc > 2)
    {
        const juce::String a = juce::String::fromUTF8 (argv[2]);
        if (a.containsOnly ("0123456789")) p->setCurrentProgram (a.getIntValue());
        else
        {
            for (int i = 0; i < p->getNumPrograms(); ++i)
                if (p->getProgramName (i).containsIgnoreCase (a)) { p->setCurrentProgram (i); break; }
        }
    }
    // Parametros sueltos: HS_PARAMS="id=valor,id=valor" (valor real, no normalizado)
    if (auto* env = std::getenv ("HS_PARAMS"))
        for (auto& kv : juce::StringArray::fromTokens (env, ",", ""))
            for (auto* q : p->getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (q))
                    if (rp->paramID == kv.upToFirstOccurrenceOf ("=", false, false))
                        rp->setValueNotifyingHost (rp->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    // Lista de presets: HS_LIST=1
    if (std::getenv ("HS_LIST") != nullptr) { for (int i = 0; i < p->getNumPrograms(); ++i) std::printf ("%d\t%s\n", i, p->getProgramName (i).toRawUTF8()); return 0; }
    // Propiedades de vista: HS_VIEW="clave=valor,clave=valor"
    if (auto* env = std::getenv ("HS_VIEW"))
    {
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()))
        {
            for (auto& kv : juce::StringArray::fromTokens (env, ",", ""))
                xml->setAttribute (kv.upToFirstOccurrenceOf ("=", false, false), kv.fromFirstOccurrenceOf ("=", false, false).getIntValue());
            juce::MemoryBlock out;
            juce::AudioProcessor::copyXmlToBinary (*xml, out);
            p->setStateInformation (out.getData(), (int) out.getSize());
        }
    }
    auto* ed = p->createEditorIfNeeded();
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    juce::Random rng (3);
    double ph = 0, phb = 0;
    const int blocks = argc > 3 ? (int) (atof (argv[3]) * fs / 512) : 160;
    for (int blk = 0; blk < blocks; ++blk)
    {
        for (int i = 0; i < 512; ++i)
        {
            const int t = (blk * 512 + i) % 24000;
            const double kf = 48 + 120 * std::exp (-t / 500.0);
            ph += 2 * juce::MathConstants<double>::pi * kf / fs;
            phb += 2 * juce::MathConstants<double>::pi * 98.0 / fs;
            const double v = 0.5 * std::exp (-t / 5000.0) * std::sin (ph) + 0.25 * std::sin (phb) + 0.25 * std::sin (2 * phb)
                           + 0.01 * (rng.nextFloat() * 2 - 1);
            // Un poco de detalle distinto en cada lado para que la imagen estereo no sea una linea
            const double hatL = 0.04 * (rng.nextFloat() * 2 - 1) * std::exp (-((t % 6000) / 600.0));
            const double hatR = 0.04 * (rng.nextFloat() * 2 - 1) * std::exp (-((t % 6000) / 600.0));
            double L = v + hatL, R = v + hatR;
            // Senales especiales para los plugins de reparacion (HS_SNAP_SIGNAL)
            static const juce::String sig = std::getenv ("HS_SNAP_SIGNAL") ? std::getenv ("HS_SNAP_SIGNAL") : "";
            const long n = (long) blk * 512 + i;
            if (sig == "voz" || sig == "ruido")
            {
                // frase de 1,2 s: 0,7 s de voz (con una "s"), 0,35 s de respiracion, pausa
                const long k = n % 57600;
                double vv = 0;
                static double vph = 0; vph += 2 * juce::MathConstants<double>::pi * (190.0 + 25.0 * std::sin (n * 2e-4)) / fs;
                static float prevN = 0; const float nz = rng.nextFloat() * 2 - 1; const double hf = 0.5 * (nz - prevN); prevN = nz;
                if (k < 33600)
                {
                    for (int h = 1; h <= 8; ++h) vv += std::sin (h * vph) / (h * 1.3);
                    vv *= 0.16 * (0.7 + 0.3 * std::sin (k / 3000.0));
                    if (k > 14000 && k < 18500) vv = 0.45 * hf + 0.03 * vv;                 // "s"
                    if (sig == "voz" && k == 25000) vv += 0.35;                               // click
                    if (sig == "voz" && k < 2400) vv += 0.6 * std::sin (2 * juce::MathConstants<double>::pi * 45.0 * k / fs) * std::exp (-k / 960.0);   // pop
                }
                else if (k < 50400) vv = 0.02 * hf * std::sin (juce::MathConstants<double>::pi * (k - 33600) / 16800.0);   // respiracion
                if (sig == "ruido") vv += 0.012 * (nz) + 0.02 * std::sin (2 * juce::MathConstants<double>::pi * 50.0 * n / fs) + 0.008 * std::sin (2 * juce::MathConstants<double>::pi * 150.0 * n / fs);
                L = vv; R = vv * 0.95;
            }
            else if (sig == "bateria" || sig == "bombo")   // micro de caja (o de bombo) con sangrado del kit
            {
                L = drumsig::sample (n, fs, sig == "bombo" ? 0 : 1); R = 0.92 * L;
            }
            else if (sig == "tono")   // un La2 de bajo, 4 cents alto, con armonicos
            {
                const double f0 = 110.0 * std::pow (2.0, 4.0 / 1200.0);
                double v2 = 0; for (int h = 1; h <= 5; ++h) v2 += std::sin (juce::MathConstants<double>::twoPi * f0 * h * n / fs) / (h * 1.5);
                L = R = 0.25 * v2 * (0.7 + 0.3 * std::exp (-(n % 96000) / 30000.0));
            }
            else if (sig == "recorte")
            {
                L = juce::jlimit (-0.5, 0.5, 1.2 * L); R = juce::jlimit (-0.5, 0.5, 1.2 * R);
            }
            buf.setSample (0, i, (float) L);
            buf.setSample (1, i, (float) R);
        }
        p->processBlock (buf, midi);
        if (blocks <= 200 || blk % 4 == 0 || blk > blocks - 40) juce::MessageManager::getInstance()->runDispatchLoopUntil (blocks > 200 ? 12 : 10);
    }

    if (auto* e = std::getenv ("HS_SNAP_IDLE"))   // segundos sin audio antes de la captura (fin de la reproduccion)
        juce::MessageManager::getInstance()->runDispatchLoopUntil ((int) (1000 * atof (e)));
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, std::getenv ("HS_SCALE") ? (float) atof (std::getenv ("HS_SCALE")) : 2.0f);
   #if HS_TORRE
    if (auto* e = std::getenv ("HS_EXPORT_PDF")) { auto mb = hsTorrePdf (*p); juce::File (e).replaceWithData (mb.getData(), mb.getSize()); }
   #endif
    juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshot.png"));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    p->editorBeingDeleted (ed);
    delete ed;
    return 0;
}
