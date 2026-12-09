// Pruebas de Locutor VX: limitador, puerta y nivelado
#define HB_NO_PLUGIN_ENTRY 1
#include "../Plugins/Locutor/Locutor.cpp"
#include <cstdio>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LocutorProcessor(); }
static void setP (LocutorProcessor& p, const juce::String& id, float v) { auto* x = p.apvts.getParameter (id); x->setValueNotifyingHost (x->convertTo0to1 (v)); }
static int fails = 0;
static void check (const char* n, bool ok, double v) { std::printf ("%s %-60s %8.2f\n", ok ? "OK  " : "FALLO", n, v); if (! ok) ++fails; }

// Frase: 1 s de "voz" (seno modulado) a nivel a, luego 1 s de ruido de fondo a -60 dBFS
static void phrase (LocutorProcessor& p, double aDb, double& voicePk, double& noiseRms)
{
    juce::AudioBuffer<float> b (2, 480); juce::MidiBuffer m; juce::Random rng (3);
    const double a = juce::Decibels::decibelsToGain (aDb), nz = juce::Decibels::decibelsToGain (-60.0);
    double ph = 0, e = 0; long cnt = 0; voicePk = 0;
    for (int blk = 0; blk < 200; ++blk)
    {
        const bool voice = blk < 100;
        for (int i = 0; i < 480; ++i)
        {
            ph += 2 * juce::MathConstants<double>::pi * 220.0 / 48000.0;
            const double v = voice ? a * std::sin (ph) * (0.6 + 0.4 * std::sin (ph * 0.013)) : nz * (rng.nextFloat() * 2 - 1);
            b.setSample (0, i, (float) v); b.setSample (1, i, (float) v);
        }
        p.processBlock (b, m);
        if (voice && blk > 50) voicePk = std::max (voicePk, (double) b.getMagnitude (0, 480));
        if (! voice && blk > 160) { for (int i = 0; i < 480; ++i) e += b.getSample (0, i) * b.getSample (0, i); cnt += 480; }
    }
    noiseRms = std::sqrt (e / std::max (1L, cnt));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    {
        LocutorProcessor p; p.setPlayConfigDetails (2, 2, 48000, 480); p.prepareToPlay (48000, 480);
        setP (p, ids::comp, -24); setP (p, ids::gain, 24);
        double vp, nr; phrase (p, -6, vp, nr);
        check ("Limitador: con +24 dB de ganancia la salida no pasa de 0 dBFS", vp <= 1.0001, juce::Decibels::gainToDecibels (vp));
    }
    {
        double nrOff, nrOn, vp;
        { LocutorProcessor p; p.setPlayConfigDetails (2, 2, 48000, 480); p.prepareToPlay (48000, 480); setP (p, ids::comp, -12); phrase (p, -12, vp, nrOff); }
        { LocutorProcessor p; p.setPlayConfigDetails (2, 2, 48000, 480); p.prepareToPlay (48000, 480); setP (p, ids::comp, -12); setP (p, ids::gate, -45); phrase (p, -12, vp, nrOn); }
        const double red = juce::Decibels::gainToDecibels (nrOff) - juce::Decibels::gainToDecibels (nrOn);
        check ("Puerta: baja el ruido entre frases mas de 20 dB", red > 20.0, red);
    }
    {
        double loud, quiet, nr;
        auto run = [&] (double level) { LocutorProcessor p; p.setPlayConfigDetails (2, 2, 48000, 480); p.prepareToPlay (48000, 480); setP (p, ids::comp, -30); double v; phrase (p, level, v, nr); return juce::Decibels::gainToDecibels (v); };
        loud = run (-6); quiet = run (-24);
        check ("Compresion: 18 dB de diferencia a la entrada quedan en menos de 9 dB", loud - quiet < 9.0, loud - quiet);
    }
    std::printf (fails == 0 ? "TODAS LAS PRUEBAS SUPERADAS\n" : "HAY FALLOS\n");
    return fails;
}
