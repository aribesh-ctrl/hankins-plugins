// Damper: 90 s de musica sintetica en todos los modos, tamanos de bloque variables,
// 44,1 y 48 kHz. Comprueba que la salida y los datos de la pantalla siguen siendo
// numeros finitos y que la pantalla sigue recibiendo datos al final.
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Plugins/Turbulencia/Turbulencia.cpp"
#include <cstdio>

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    int fails = 0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int mode = 0; mode < 5; ++mode)
            for (int live = 0; live < 2; ++live)
            {
                TurbulenciaProcessor p;
                p.setPlayConfigDetails (2, 2, fs, 1024);
                p.prepareToPlay (fs, 1024);
                auto set = [&] (const char* id, float v) { if (auto* x = p.apvts.getParameter (id)) x->setValueNotifyingHost (x->convertTo0to1 (v)); };
                set ("tz_mode", (float) mode); set ("tz_depth", 70.0f); set ("tz_sel", 30.0f);
                if (auto* x = p.apvts.getParameter ("live")) x->setValueNotifyingHost (live ? 1.0f : 0.0f);
                juce::Random rng (mode * 7 + live);
                juce::MidiBuffer midi; double ph = 0, ph2 = 0; int total = 0; bool bad = false;
                const int N = (int) (fs * 90);
                while (total < N)
                {
                    const int bs = 32 + rng.nextInt (1000);
                    juce::AudioBuffer<float> b (2, bs);
                    for (int i = 0; i < bs; ++i)
                    {
                        const double t = (total + i) / fs;
                        const double f = 220.0 * std::pow (2.0, std::floor (std::fmod (t * 2.0, 12.0)) / 12.0);
                        ph += f / fs; ph2 += 3150.0 / fs;
                        const double beat = std::fmod (t, 0.5) < 0.02 ? (rng.nextFloat() * 2 - 1) : 0.0;
                        const double sil = std::fmod (t, 20.0) > 17.0 ? 0.0 : 1.0;   // silencios de 3 s
                        const float s = (float) (sil * (0.4 * std::sin (2 * M_PI * ph) + 0.2 * std::sin (2 * M_PI * ph2) + 0.6 * beat + 0.02 * (rng.nextFloat() * 2 - 1)));
                        b.setSample (0, i, s); b.setSample (1, i, 0.7f * s);
                    }
                    p.processBlock (b, midi);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) if (! std::isfinite (b.getSample (c, i))) bad = true;
                    total += bs;
                }
                int nf = 0; float mx = -1000;
                for (int k = 0; k < p.dispBins.load(); ++k)
                {
                    for (auto* a : { &p.dispIn, &p.dispRef, &p.dispGr, &p.dispHot })
                        if (! std::isfinite ((*a)[(size_t) k].load())) ++nf;
                    mx = std::max (mx, p.dispIn[(size_t) k].load());
                }
                const bool ok = ! bad && nf == 0 && mx > -100.0f;
                if (! ok) ++fails;
                std::printf ("%s fs=%.0f modo=%d directo=%d  salida_finita=%d  pantalla_no_finitos=%d  pico_pantalla=%.1f dB\n",
                             ok ? "PASS" : "FAIL", fs, mode, live, ! bad, nf, mx);
            }
    std::printf (fails ? "HAY FALLOS: %d\n" : "TODO BIEN\n", fails);
    return fails ? 1 : 0;
}
