// Pruebas de Altitud Maxima L: techo de true peak con todos los estilos
#define HB_NO_PLUGIN_ENTRY 1
#include "../Plugins/Altitud/Altitud.cpp"
#include <cstdio>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AltitudProcessor(); }

static void setP (AltitudProcessor& p, const juce::String& id, float v)
{ auto* x = p.apvts.getParameter (id); x->setValueNotifyingHost (x->convertTo0to1 (v)); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    int fails = 0;
    const double fs = 48000.0;
    for (int style = 0; style < kNumStyles; ++style)
        for (bool tpOn : { true, false })
        {
            AltitudProcessor p;
            p.setPlayConfigDetails (2, 2, fs, 512);
            p.prepareToPlay (fs, 512);
            setP (p, ids::gain, 12); setP (p, ids::ceiling, -1); setP (p, ids::style, (float) style); setP (p, ids::truePeak, tpOn ? 1.0f : 0.0f);
            hs::meter::LoudnessMeter m; m.prepare (fs);
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (7);
            double ph = 0; float samplePeak = 0;
            for (int blk = 0; blk < 600; ++blk)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const int t = blk * 512 + i;
                    ph += 2 * juce::MathConstants<double>::pi * (11000.0 + 3000.0 * std::sin (t * 1e-4)) / fs;   // agudos para provocar picos entre muestras
                    const double kick = std::exp (-(t % 12000) / 900.0) * std::sin (2 * juce::MathConstants<double>::pi * 55 * (t % 12000) / fs);
                    const double v = 0.35 * std::sin (ph) + 0.5 * kick + 0.1 * (rng.nextFloat() * 2 - 1);
                    b.setSample (0, i, (float) v); b.setSample (1, i, (float) (v * 0.9));
                }
                p.processBlock (b, midi);
                if (blk > 20)
                {
                    m.process (b.getReadPointer (0), b.getReadPointer (1), 512);
                    samplePeak = std::max (samplePeak, b.getMagnitude (0, 512));
                }
            }
            const double tp = m.truePeakMax.load(), sp = juce::Decibels::gainToDecibels (samplePeak);
            const bool ok = sp <= -0.99 && (! tpOn || tp <= -0.8);
            std::printf ("%s %-13s TP %-3s  pico de muestra %6.2f dB   true peak %6.2f dBTP\n", ok ? "OK  " : "FALLO",
                         kStyles[style].name, tpOn ? "si" : "no", sp, tp);
            if (! ok) ++fails;
        }
    std::printf (fails == 0 ? "TODAS LAS PRUEBAS SUPERADAS\n" : "HAY FALLOS\n");
    return fails == 0 ? 0 : 1;
}
