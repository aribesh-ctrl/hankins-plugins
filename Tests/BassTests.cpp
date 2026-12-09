// Pruebas numericas de los motores de The Bass y The Sub
#include <juce_core/juce_core.h>
#include "BassDsp.h"
#include "LoudnessProfiles.h"
#include <cstdio>
#include <complex>
#include <vector>

using namespace hb;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("  FALLO: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static const double fs = 48000.0;

// Amplitud (dBFS de pico) de la componente f en una ventana de la senal
static double levelAt (const std::vector<float>& x, size_t start, size_t len, double f)
{
    std::complex<double> acc;
    double wsum = 0;
    for (size_t n = 0; n < len; ++n)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * kPi * n / (len - 1));
        acc += w * (double) x[start + n] * std::polar (1.0, -2 * kPi * f * (double) n / fs);
        wsum += w;
    }
    return heq::gainToDb (2.0 * std::abs (acc) / wsum);
}

static std::vector<float> sine (double f, double dbfs, int n)
{
    std::vector<float> v ((size_t) n);
    const double a = std::pow (10.0, dbfs / 20.0);
    for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (a * std::sin (2 * kPi * f * i / fs));
    return v;
}

template <typename Engine, typename Params>
static std::vector<float> run (Engine& e, std::vector<float> in, const Params& p)
{
    std::vector<float> r = in;
    for (size_t pos = 0; pos < in.size(); pos += 512)
    {
        const int n = (int) std::min<size_t> (512, in.size() - pos);
        e.process (in.data() + pos, r.data() + pos, n, p);
    }
    return in;   // canal izquierdo
}

int main()
{
    const int N = (int) fs * 2;
    const size_t win = 24000, at = (size_t) fs;   // medimos el segundo 1 a 1,5

    // ---------------------------------------------------------------- The Bass
    std::printf ("[1] The Bass: armonicos de un seno de 50 Hz (corte en 100 Hz)\n");
    for (double color : { 0.0, 1.0 })
    {
        HarmonicsEngine e; e.prepare (fs);
        HarmonicsEngine::Params p; p.freq = 100; p.intensity = 0.5; p.color = color;
        auto out = run (e, sine (50, -12, N), p);
        const double h1 = levelAt (out, at, win, 50), h2 = levelAt (out, at, win, 100), h3 = levelAt (out, at, win, 150), h4 = levelAt (out, at, win, 200);
        std::printf ("    color %s: 50 Hz %6.1f | 100 Hz %6.1f | 150 Hz %6.1f | 200 Hz %6.1f dBFS\n", color < 0.5 ? "pares  " : "impares", h1, h2, h3, h4);
        CHECK (std::abs (h1 + 12) < 0.3, "la fundamental original cambia");
        if (color < 0.5) CHECK (h2 > -30 && h3 < h2 - 25, "pares: falta el 2.º armonico o sobra el 3.º");
        else             CHECK (h3 > -30 && h2 < h3 - 25, "impares: falta el 3.er armonico o sobra el 2.º");
    }

    std::printf ("[2] The Bass: proporcion de armonicos independiente del nivel\n");
    {
        double rel[2]; int i = 0;
        for (double lvl : { -6.0, -36.0 })
        {
            HarmonicsEngine e; e.prepare (fs);
            HarmonicsEngine::Params p; p.freq = 100; p.intensity = 0.5; p.color = 0.0;
            auto out = run (e, sine (50, lvl, N), p);
            rel[i] = levelAt (out, at, win, 100) - levelAt (out, at, win, 50);
            std::printf ("    entrada %5.1f dBFS -> 2.º armonico %6.2f dB respecto a la fundamental\n", lvl, rel[i]);
            ++i;
        }
        CHECK (std::abs (rel[0] - rel[1]) < 1.0, "la proporcion cambia con el nivel");
    }

    std::printf ("[3] The Bass: 'grave original' apagado y señal sin graves\n");
    {
        HarmonicsEngine e; e.prepare (fs);
        HarmonicsEngine::Params p; p.freq = 100; p.intensity = 0.5; p.original = false;
        auto out = run (e, sine (50, -12, N), p);
        const double f = levelAt (out, at, win, 50);
        std::printf ("    fundamental de 50 Hz con original apagado: %6.1f dBFS (antes -12)\n", f);
        CHECK (f < -30, "no se quita el grave original");

        HarmonicsEngine e2; e2.prepare (fs);
        HarmonicsEngine::Params p2; p2.freq = 100; p2.intensity = 1.0;
        auto out2 = run (e2, sine (1000, -12, N), p2);
        const double k = levelAt (out2, at, win, 1000), junk = std::max (levelAt (out2, at, win, 200), levelAt (out2, at, win, 300));
        std::printf ("    tono de 1 kHz: %6.2f dBFS, ruido generado en graves %6.1f dBFS\n", k, junk);
        CHECK (std::abs (k + 12) < 0.1 && junk < -70, "afecta a señales sin graves");
    }

    // ----------------------------------------------------------------- The Sub
    std::printf ("[4] The Sub: seno de 100 Hz, rango 40-160 Hz, solo sub\n");
    for (int which = 1; which <= 2; ++which)
    {
        SubEngine e; e.prepare (fs);
        SubEngine::Params p; p.rangeLo = 40; p.rangeHi = 160; p.mix = 1.0;
        p.sub1 = which == 1 ? 1.0 : 0.0; p.sub2 = which == 2 ? 1.0 : 0.0;
        auto out = run (e, sine (100, -12, N), p);
        const double target = which == 1 ? 50.0 : 25.0;
        const double s = levelAt (out, at, win, target), src = levelAt (out, at, win, 100);
        const double other = levelAt (out, at, win, which == 1 ? 25.0 : 50.0);
        std::printf ("    sub -%d: %4.0f Hz %6.1f dBFS | 100 Hz %6.1f | otra octava %6.1f | detectado %.1f Hz\n",
                     which, target, s, src, other, e.detectedHz.load());
        CHECK (s > -16 && s < -8, "nivel del sub fuera de lo esperado");
        CHECK (src < s - 30 && other < s - 30, "sub impuro");
        CHECK (std::abs (e.detectedHz.load() - 100.0f) < 1.0f, "tono mal detectado");
    }

    std::printf ("[5] The Sub: sigue un cambio de nota (82 Hz -> 123 Hz)\n");
    {
        SubEngine e; e.prepare (fs);
        SubEngine::Params p; p.rangeLo = 40; p.rangeHi = 160; p.mix = 1.0; p.sub1 = 1.0;
        auto in = sine (82.4, -12, N);
        auto b = sine (123.5, -12, N);
        for (int i = N / 2; i < N; ++i) in[(size_t) i] = b[(size_t) i];
        auto out = run (e, in, p);
        const double s1 = levelAt (out, 12000, 12000, 41.2), s2 = levelAt (out, (size_t) (N / 2 + 12000), 12000, 61.75);
        std::printf ("    primera nota -> 41.2 Hz: %6.1f dBFS | segunda -> 61.75 Hz: %6.1f dBFS | detectado al final %.1f Hz\n",
                     s1, s2, e.detectedHz.load());
        CHECK (s1 > -16 && s2 > -16, "no sigue el cambio de nota");
        CHECK (std::abs (e.detectedHz.load() - 123.5f) < 1.5f, "no detecta la segunda nota");
    }

    std::printf ("[6] The Sub: silencio tras la nota y señal fuera de rango\n");
    {
        SubEngine e; e.prepare (fs);
        SubEngine::Params p; p.rangeLo = 40; p.rangeHi = 160; p.mix = 1.0; p.sub1 = 1.0; p.dynamics = 0.3;
        auto in = sine (100, -12, N);
        for (int i = N / 2; i < N; ++i) in[(size_t) i] = 0.0f;
        auto out = run (e, in, p);
        float tail = 0.0f;
        for (int i = N / 2 + (int) (0.5 * fs); i < N; ++i) tail = std::max (tail, std::abs (out[(size_t) i]));
        std::printf ("    pico 0,5 s despues de parar: %.1f dBFS\n", heq::gainToDb (tail));
        CHECK (heq::gainToDb (tail) < -70, "el sub no se apaga");

        SubEngine e2; e2.prepare (fs);
        auto out2 = run (e2, sine (2000, -6, N), p);
        float peak = 0.0f;
        for (size_t i = (size_t) (0.2 * fs); i < out2.size(); ++i) peak = std::max (peak, std::abs (out2[i]));
        std::printf ("    tono de 2 kHz (fuera de rango), salida solo sub: %.1f dBFS\n", heq::gainToDb (peak));
        CHECK (heq::gainToDb (peak) < -60, "genera sub con señal fuera de rango");
    }

    std::printf ("[7] Estres: bombos y bajos sinteticos, automatizacion aleatoria\n");
    {
        juce::Random rng (7);
        HarmonicsEngine hbE; hbE.prepare (fs);
        SubEngine sbE; sbE.prepare (fs);
        std::vector<float> l (512), r (512);
        bool finite = true; float peak = 0;
        double ph = 0;
        for (int blk = 0; blk < 3000; ++blk)
        {
            HarmonicsEngine::Params hp; hp.freq = 32 + rng.nextFloat() * 224; hp.intensity = rng.nextFloat(); hp.color = rng.nextFloat();
            hp.original = rng.nextBool(); hp.soloHarmonics = rng.nextInt (10) == 0;
            SubEngine::Params sp; sp.rangeLo = 20 + rng.nextFloat() * 220; sp.rangeHi = 20 + rng.nextFloat() * 220;
            sp.sub1 = rng.nextFloat(); sp.sub2 = rng.nextFloat(); sp.drive = rng.nextFloat(); sp.dynamics = rng.nextFloat(); sp.mix = rng.nextFloat();
            for (int i = 0; i < 512; ++i)
            {
                const int t = (blk * 512 + i) % 12000;
                const double kf = 50 + 150 * std::exp (-t / 600.0);
                ph += 2 * kPi * kf / fs;
                const double kick = std::exp (-t / 4000.0) * std::sin (ph);
                const double noise = 0.05 * (rng.nextFloat() * 2 - 1);
                l[(size_t) i] = (float) (0.7 * kick + noise);
                r[(size_t) i] = (float) (0.6 * kick - noise);
            }
            hbE.process (l.data(), r.data(), 512, hp);
            sbE.process (l.data(), r.data(), 512, sp);
            for (int i = 0; i < 512; ++i)
            {
                if (! std::isfinite (l[(size_t) i]) || ! std::isfinite (r[(size_t) i])) finite = false;
                peak = std::max ({ peak, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) });
            }
        }
        std::printf ("    pico %.2f, todo finito: %s\n", peak, finite ? "si" : "NO");
        CHECK (finite && peak < 20.0f, "salida no valida");
    }

    std::printf ("[8] Caja Negra: perfiles de medicion\n");
    {
        using namespace hs::loudness;
        const auto all = profiles();
        std::printf ("    %d perfiles\n", (int) all.size());
        CHECK (all.size() >= 15, "faltan perfiles");
        auto find = [&] (const char* n) { for (auto& p : all) if (p.name == n) return p; return all[0]; };

        Measurement loudMaster { -9.0, -0.3, -7.0, 5.0 };
        auto v1 = evaluate (find ("Spotify"), loudMaster);
        std::printf ("    Spotify, master a -9 LUFS / -0.3 dBTP: %s | ganancia %.1f dB\n", v1.lines.joinIntoString (" | ").toRawUTF8(), v1.platformGain);
        CHECK (v1.overall == Status::Warning && std::abs (v1.platformGain + 5.0) < 0.01, "Spotify mal evaluado");

        Measurement tv { -23.2, -1.5, -19.0, 8.0 };
        auto v2 = evaluate (find ("Europa (EBU R128)"), tv);
        std::printf ("    EBU R128, -23.2 LUFS / -1.5 dBTP: %s\n", v2.lines.joinIntoString (" | ").toRawUTF8());
        CHECK (v2.overall == Status::Ok, "R128 deberia pasar");

        Measurement netflixBad { -24.0, -1.2, -15.0, 12.0 };
        auto v3 = evaluate (find ("Netflix"), netflixBad);
        std::printf ("    Netflix, dialogo -24 / -1.2 dBTP: %s\n", v3.lines.joinIntoString (" | ").toRawUTF8());
        CHECK (v3.overall == Status::Fail, "Netflix deberia suspender");

        Measurement yt { -18.0, -3.0, -14.0, 7.0 };
        auto v4 = evaluate (find ("YouTube"), yt);
        std::printf ("    YouTube, -18 LUFS: %s | ganancia %.1f dB\n", v4.lines.joinIntoString (" | ").toRawUTF8(), v4.platformGain);
        CHECK (std::abs (v4.platformGain) < 0.01, "YouTube no sube temas flojos");
    }

    std::printf (failures == 0 ? "\nTODAS LAS PRUEBAS SUPERADAS\n" : "\n%d FALLOS\n", failures);
    return failures == 0 ? 0 : 1;
}
