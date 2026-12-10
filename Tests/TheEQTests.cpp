// Pruebas numericas del motor de The EQ (no hacen falta para usar el plugin).
#include "RefMatch.h"
#include "PluginProcessor.h"
#include <thread>
#include <cstdio>

using namespace heq;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("  FALLO: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static void setP (TheEQAudioProcessor& p, const juce::String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static void setBand (TheEQAudioProcessor& p, int b, BandType t, float f, float g, float q, int place = 0)
{
    setP (p, ids::band (b, ids::type), (float) (int) t);
    setP (p, ids::band (b, ids::freq), f);
    setP (p, ids::band (b, ids::gain), g);
    setP (p, ids::band (b, ids::q), q);
    setP (p, ids::band (b, ids::placement), (float) place);
    setP (p, ids::band (b, ids::on), 1.0f);
}

static void resetAll (TheEQAudioProcessor& p)
{
    for (int b = 0; b < kNumBands; ++b) { setP (p, ids::band (b, ids::on), 0.0f); setP (p, ids::band (b, ids::dynOn), 0.0f); }
    setP (p, ids::phaseMode, 0); setP (p, ids::character, 0); setP (p, ids::outputGain, 0); setP (p, ids::analogQ, 0);
}

// Respuesta al impulso: entra un impulso por el canal inCh, se devuelven ambas salidas
static std::array<std::vector<float>, 2> impulseResponse (TheEQAudioProcessor& p, int inCh, int length, int warmupBlocks = 40)
{
    const int bs = 512;
    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;

    for (int i = 0; i < warmupBlocks; ++i) { buf.clear(); p.processBlock (buf, midi); std::this_thread::sleep_for (std::chrono::milliseconds (5)); }

    std::array<std::vector<float>, 2> out;
    out[0].reserve ((size_t) length); out[1].reserve ((size_t) length);
    for (int pos = 0; pos < length; pos += bs)
    {
        buf.clear();
        if (pos == 0) buf.setSample (inCh, 0, 1.0f);
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < bs && pos + i < length; ++i) out[(size_t) c].push_back (buf.getSample (c, i));
    }
    return out;
}

static double magnitudeDb (const std::vector<float>& ir, double freq, double fs)
{
    std::complex<double> acc;
    for (size_t n = 0; n < ir.size(); ++n)
        acc += (double) ir[n] * std::polar (1.0, -2.0 * kPi * freq / fs * (double) n);
    return gainToDb (std::abs (acc));
}

static double expectedDb (const BandSettings& s, double f, double fs)
{
    return gainToDb (bandMagnitude (designBand (s, fs), 2.0 * kPi * f / fs));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double fs = 48000.0;

    TheEQAudioProcessor p;
    p.setPlayConfigDetails (2, 2, fs, 512);
    p.prepareToPlay (fs, 512);

    const double freqs[] { 30, 100, 500, 1000, 2000, 5000, 10000, 16000, 20000 };

    // 1) Cero latencia: dos bandas, comparadas con el diseno teorico
    {
        std::printf ("[1] Cero latencia: campana +6 dB @1 kHz + estante agudo -4 dB @8 kHz\n");
        resetAll (p);
        setBand (p, 2, BandType::Bell, 1000, 6, 1);
        setBand (p, 5, BandType::HighShelf, 8000, -4, 0.707f);
        auto ir = impulseResponse (p, 0, 48000);
        BandSettings a; a.type = BandType::Bell; a.freqHz = 1000; a.gainDb = 6; a.q = 1;
        BandSettings b; b.type = BandType::HighShelf; b.freqHz = 8000; b.gainDb = -4; b.q = 0.707;
        for (double f : freqs)
        {
            const double got = magnitudeDb (ir[0], f, fs), exp = expectedDb (a, f, fs) + expectedDb (b, f, fs);
            std::printf ("    %6.0f Hz: %6.2f dB (esperado %6.2f)\n", f, got, exp);
            CHECK (std::abs (got - exp) < 0.05, "cero latencia %f Hz", f);
        }
        CHECK (p.getReportedLatency() == 0, "latencia debería ser 0");
    }

    // 2) Fase lineal: misma curva, latencia K/2 e impulso simetrico
    {
        std::printf ("[2] Fase lineal (misma EQ)\n");
        setP (p, ids::phaseMode, 1);
        p.rebuildLinearPhaseNow();
        auto ir = impulseResponse (p, 0, 48000, 120);
        const int lat = LinearPhaseEngine::kernelSizeFor (1, fs) / 2 + 256;   // FIR centrado + un bloque de la convolucion

        int peak = 0;
        for (int i = 1; i < (int) ir[0].size(); ++i) if (std::abs (ir[0][(size_t) i]) > std::abs (ir[0][(size_t) peak])) peak = i;
        std::printf ("    pico del impulso en %d (latencia esperada %d)\n", peak, lat);
        CHECK (peak == lat, "pico en %d, esperado %d", peak, lat);

        double asym = 0.0;
        for (int k = 1; k < 2000; ++k) asym = std::max (asym, (double) std::abs (ir[0][(size_t) (lat + k)] - ir[0][(size_t) (lat - k)]));
        std::printf ("    asimetria maxima: %.2e\n", asym);
        CHECK (asym < 1e-4, "impulso no simetrico");

        BandSettings a; a.type = BandType::Bell; a.freqHz = 1000; a.gainDb = 6; a.q = 1;
        BandSettings b; b.type = BandType::HighShelf; b.freqHz = 8000; b.gainDb = -4; b.q = 0.707;
        for (double f : freqs)
        {
            const double got = magnitudeDb (ir[0], f, fs), exp = expectedDb (a, f, fs) + expectedDb (b, f, fs);
            std::printf ("    %6.0f Hz: %6.2f dB (esperado %6.2f)\n", f, got, exp);
            CHECK (std::abs (got - exp) < (f < 60 ? 0.5 : 0.15), "fase lineal %f Hz", f);
        }
    }

    // 3) Mid/Side: fase lineal y cero latencia deben dar la misma magnitud L->L y L->R
    {
        std::printf ("[3] Banda Mid +8 dB @2 kHz: cero latencia vs fase lineal\n");
        resetAll (p);
        setBand (p, 0, BandType::Bell, 2000, 8, 0.8f, (int) Placement::Mid);
        setBand (p, 1, BandType::LowShelf, 200, -5, 0.707f, (int) Placement::Left);
        auto irZ = impulseResponse (p, 0, 48000);
        setP (p, ids::phaseMode, 1);
        p.rebuildLinearPhaseNow();
        auto irL = impulseResponse (p, 0, 48000, 120);
        // Teoria: L' = HL (HM + 1)/2 * L,  R' = HL (HM - 1)/2 * L
        // Cero latencia usa la respuesta compleja (con fase); fase lineal, solo magnitudes.
        BandSettings m; m.type = BandType::Bell; m.freqHz = 2000; m.gainDb = 8; m.q = 0.8;
        BandSettings l; l.type = BandType::LowShelf; l.freqHz = 200; l.gainDb = -5; l.q = 0.707;
        const auto dm = designBand (m, fs), dl = designBand (l, fs);
        for (double f : { 100.0, 500.0, 2000.0, 8000.0 })
        {
            const double w = 2.0 * kPi * f / fs;
            std::complex<double> hm = responseAt (dm.sections[0], w), hl = responseAt (dl.sections[0], w);
            const double zTheory[2] { gainToDb (std::abs (hl * (hm + 1.0) * 0.5)), gainToDb (std::abs (hl * (hm - 1.0) * 0.5)) };
            const double lTheory[2] { gainToDb (std::abs (hl) * (std::abs (hm) + 1.0) * 0.5), gainToDb (std::abs (hl) * std::abs (std::abs (hm) - 1.0) * 0.5) };
            for (int c = 0; c < 2; ++c)
            {
                const double z = magnitudeDb (irZ[(size_t) c], f, fs), li = magnitudeDb (irL[(size_t) c], f, fs);
                std::printf ("    %6.0f Hz  L->%c: cero %6.2f (teoria %6.2f) | lineal %6.2f (teoria %6.2f)\n",
                             f, c == 0 ? 'L' : 'R', z, zTheory[c], li, lTheory[c]);
                CHECK (std::abs (z - zTheory[c]) < 0.1, "M/S cero latencia %f Hz canal %d", f, c);
                if (lTheory[c] > -40.0) CHECK (std::abs (li - lTheory[c]) < 0.3, "M/S lineal %f Hz canal %d", f, c);
            }
        }
    }

    // 4) Modo mixto: la latencia es la de la fase lineal y la magnitud se conserva
    {
        std::printf ("[4] Modo mixto (cruce 250 Hz)\n");
        resetAll (p);
        setP (p, ids::phaseMode, 2);
        setBand (p, 0, BandType::Bell, 80, 5, 1);
        setBand (p, 1, BandType::Bell, 3000, -6, 2);
        p.rebuildLinearPhaseNow();
        auto ir = impulseResponse (p, 0, 48000, 120);
        BandSettings a; a.type = BandType::Bell; a.freqHz = 80; a.gainDb = 5; a.q = 1;
        BandSettings b; b.type = BandType::Bell; b.freqHz = 3000; b.gainDb = -6; b.q = 2;
        for (double f : { 80.0, 300.0, 3000.0, 10000.0 })
        {
            const double got = magnitudeDb (ir[0], f, fs), exp = expectedDb (a, f, fs) + expectedDb (b, f, fs);
            std::printf ("    %6.0f Hz: %6.2f dB (esperado %6.2f)\n", f, got, exp);
            CHECK (std::abs (got - exp) < 0.25, "mixto %f Hz", f);
        }
    }

    // 5) Dinamica: un tono fuerte se atenua, uno debil no
    {
        std::printf ("[5] EQ dinamica: campana 1 kHz, umbral -30 dB, rango -12 dB, ratio 10\n");
        resetAll (p);
        setBand (p, 3, BandType::Bell, 1000, 0, 1);
        setP (p, ids::band (3, ids::dynOn), 1);
        setP (p, ids::band (3, ids::threshold), -30);
        setP (p, ids::band (3, ids::range), -12);
        setP (p, ids::band (3, ids::ratio), 10);

        for (float levelDb : { -6.0f, -50.0f })
        {
            const float amp = juce::Decibels::decibelsToGain (levelDb);
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            double inE = 0, outE = 0; long n = 0;
            for (int blk = 0; blk < 200; ++blk)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const float v = amp * (float) std::sin (2.0 * kPi * 1000.0 * (blk * 512 + i) / fs);
                    buf.setSample (0, i, v); buf.setSample (1, i, v);
                    if (blk >= 150) inE += (double) v * v;
                }
                p.processBlock (buf, midi);
                if (blk >= 150) for (int i = 0; i < 512; ++i) { outE += (double) buf.getSample (0, i) * buf.getSample (0, i); ++n; }
            }
            const double change = 10.0 * std::log10 (outE / inE);
            std::printf ("    tono a %5.1f dBFS -> cambio %6.2f dB (ganancia dinamica %5.2f dB)\n", levelDb, change, p.dynGainDb[3].load());
            if (levelDb > -20) CHECK (change < -10.0 && change > -12.5, "la dinamica no atenua lo esperado");
            else               CHECK (std::abs (change) < 0.1, "la dinamica actua por debajo del umbral");
        }
    }

    // 6) Caracter: sin cambio de nivel en senales bajas, armonicos con senal alta
    {
        std::printf ("[6] Modos de caracter\n");
        for (int mode = 1; mode <= 3; ++mode)
        {
            resetAll (p);
            setP (p, ids::character, (float) mode);
            for (float levelDb : { -40.0f, -3.0f })
            {
                const float amp = juce::Decibels::decibelsToGain (levelDb);
                juce::AudioBuffer<float> buf (2, 512);
                juce::MidiBuffer midi;
                std::vector<float> out;
                for (int blk = 0; blk < 60; ++blk)
                {
                    for (int i = 0; i < 512; ++i)
                    {
                        const float v = amp * (float) std::sin (2.0 * kPi * 1000.0 * (blk * 512 + i) / fs);
                        buf.setSample (0, i, v); buf.setSample (1, i, v);
                    }
                    p.processBlock (buf, midi);
                    if (blk >= 20) for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
                }
                std::vector<float> seg (out.begin(), out.begin() + 9600);
                const double h1 = magnitudeDb (seg, 1000, fs), h2 = magnitudeDb (seg, 2000, fs), h3 = magnitudeDb (seg, 3000, fs);
                const double ref = gainToDb (amp * 9600 / 2.0);
                std::printf ("    modo %d, %5.1f dBFS: fundamental %+6.2f dB, H2 %7.1f dBc, H3 %7.1f dBc\n",
                             mode, levelDb, h1 - ref, h2 - h1, h3 - h1);
                if (levelDb < -20) CHECK (std::abs (h1 - ref) < 0.3, "el caracter cambia el nivel en senal baja");
                for (float v : out) CHECK (std::isfinite (v), "valor no finito");
            }
        }
    }

    // 7) Estres: automatizacion aleatoria en los tres modos, sin NaN ni explosiones
    {
        std::printf ("[7] Estres con automatizacion aleatoria\n");
        juce::Random rng (42);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        bool finite = true;
        for (int mode = 0; mode < 3; ++mode)
        {
            resetAll (p);
            setP (p, ids::phaseMode, (float) mode);
            setP (p, ids::character, (float) (mode + 1));
            for (int blk = 0; blk < 400; ++blk)
            {
                if (blk % 10 == 0)
                {
                    const int b = rng.nextInt (kNumBands);
                    setBand (p, b, (BandType) rng.nextInt (8), 20.0f * std::pow (1000.0f, rng.nextFloat()),
                             rng.nextFloat() * 36 - 18, 0.1f * std::pow (100.0f, rng.nextFloat()), rng.nextInt (5));
                    setP (p, ids::band (b, ids::slope), (float) rng.nextInt (6));
                    setP (p, ids::band (b, ids::dynOn), rng.nextBool() ? 1.0f : 0.0f);
                    if (mode > 0 && blk % 30 == 0) p.rebuildLinearPhaseNow();
                }
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 512; ++i) buf.setSample (c, i, 0.25f * (rng.nextFloat() * 2 - 1));
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 512; ++i)
                    {
                        const float v = buf.getSample (c, i);
                        if (! std::isfinite (v)) finite = false;
                        peak = std::max (peak, std::abs (v));
                    }
            }
        }
        std::printf ("    pico maximo %.2f, todo finito: %s\n", peak, finite ? "si" : "NO");
        CHECK (finite, "valores no finitos");
        CHECK (peak < 50.0f, "salida desbocada");
    }

    // 9) Fase lineal determinista: dos exportaciones desde cero salen iguales y filtradas desde el principio
    {
        std::printf ("[9] Fase lineal: exportacion inmediata, determinista\n");
        auto render = [&] (double& level1k)
        {
            TheEQAudioProcessor q;
            q.setPlayConfigDetails (2, 2, fs, 512);
            resetAll (q);
            setP (q, ids::phaseMode, 1);
            setBand (q, 0, BandType::Bell, 1000, -12, 1);
            q.prepareToPlay (fs, 512);   // como al abrir la sesion y exportar
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
            std::vector<float> out;
            for (int blk = 0; blk < 40; ++blk)
            {
                for (int i = 0; i < 512; ++i) { const float x = 0.3f * (float) std::sin (2 * kPi * 1000.0 * (blk * 512 + i) / fs); buf.setSample (0, i, x); buf.setSample (1, i, x); }
                q.processBlock (buf, midi);
                for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
            }
            const int lat = q.getLatencySamples();
            double e = 0; int cnt = 0;
            for (int i = lat + 2048; i < lat + 6144 && i < (int) out.size(); ++i) { e += (double) out[(size_t) i] * out[(size_t) i]; ++cnt; }
            level1k = 10 * std::log10 (e / juce::jmax (1, cnt) + 1e-30) - 10 * std::log10 (0.3 * 0.3 / 2);
            return out;
        };
        double l1 = 0, l2 = 0;
        auto a = render (l1), b = render (l2);
        double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i]));
        std::printf ("    diferencia entre dos exportaciones %.2e, nivel a 1 kHz en los primeros 150 ms: %.2f dB (esperado -12)\n", d, l1);
        CHECK (d < 1e-7, "dos exportaciones distintas");
        CHECK (std::abs (l1 + 12.0) < 0.5, "al principio no filtra");
    }

    // Meseta (band shelf estilo Kirchhoff) y escucha de banda
    {
        std::printf ("[M] Meseta +6 dB @1 kHz, Q 0,5, 72 dB/oct; escucha de banda\n");
        resetAll (p);
        setP (p, ids::eqMode, 0);
        setBand (p, 3, BandType::BandShelf, 1000, 6, 0.5f);
        setP (p, ids::band (3, ids::slope), 4);
        BandSettings m; m.type = BandType::BandShelf; m.freqHz = 1000; m.gainDb = 6; m.q = 0.5; m.slopeIndex = 4;
        const double c = expectedDb (m, 1000, fs), lo = expectedDb (m, 100, fs), hi = expectedDb (m, 10000, fs);
        const double e1 = expectedDb (m, 600, fs), e2 = expectedDb (m, 1700, fs);
        std::printf ("    teorico: 100 Hz %.2f  600 Hz %.2f  1 kHz %.2f  1,7 kHz %.2f  10 kHz %.2f dB\n", lo, e1, c, e2, hi);
        CHECK (std::abs (c - 6.0) < 0.3, "meseta centro %.2f", c);
        CHECK (std::abs (e1 - 6.0) < 1.0 && std::abs (e2 - 6.0) < 1.0, "meseta no plana: %.2f / %.2f", e1, e2);
        CHECK (std::abs (lo) < 0.3 && std::abs (hi) < 0.3, "meseta fuera: %.2f / %.2f", lo, hi);
        auto ir = impulseResponse (p, 0, 48000);
        for (double f : { 100.0, 1000.0, 10000.0 })
        {
            const double got = magnitudeDb (ir[0], f, fs), exp = expectedDb (m, f, fs);
            std::printf ("    medido %6.0f Hz: %6.2f dB (esperado %6.2f)\n", f, got, exp);
            CHECK (std::abs (got - exp) < 0.1, "meseta medida %f Hz", f);
        }

        // Escucha: con el solo en la banda de 1 kHz, un tono de 100 Hz casi desaparece y uno de 1 kHz pasa
        auto tone = [&] (double hz)
        {
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; double rms = 0; int n = 0;
            for (int blk = 0; blk < 60; ++blk)
            {
                for (int i = 0; i < 512; ++i) { const float v = 0.25f * (float) std::sin (2 * kPi * hz * (blk * 512 + i) / fs); buf.setSample (0, i, v); buf.setSample (1, i, v); }
                p.processBlock (buf, midi);
                if (blk >= 30) for (int i = 0; i < 512; ++i) { rms += buf.getSample (0, i) * buf.getSample (0, i); ++n; }
            }
            return gainToDb (std::sqrt (rms / n) / (0.25 / std::sqrt (2.0)));
        };
        setP (p, ids::band (3, ids::gain), 0.0f);
        p.soloBand.store (3);
        const double t100 = tone (100), t1k = tone (1000);
        p.soloBand.store (-1);
        const double back = tone (100);
        std::printf ("    escucha banda: 100 Hz %.1f dB, 1 kHz %.1f dB; sin solo 100 Hz %.1f dB\n", t100, t1k, back);
        CHECK (t100 < -20.0, "la escucha deja pasar 100 Hz (%.1f dB)", t100);
        CHECK (std::abs (t1k) < 1.5, "la escucha no deja pasar el centro (%.1f dB)", t1k);
        CHECK (std::abs (back) < 0.3, "al quitar el solo no vuelve la señal (%.1f dB)", back);
        resetAll (p);
    }


    // 10) EQ por referencia: la referencia tiene +6 dB a 2 kHz y -4 dB de agudos frente a la pista
    {
        std::printf ("[10] EQ por referencia\n");
        const int n = (int) (fs * 20);
        juce::Random rng (7);
        std::vector<float> track ((size_t) n);
        for (auto& x : track) x = 0.2f * (rng.nextFloat() * 2 - 1);
        BandSettings bb; bb.type = BandType::Bell; bb.freqHz = 2000; bb.gainDb = 6; bb.q = 1.0;
        BandSettings hs; hs.type = BandType::HighShelf; hs.freqHz = 7500; hs.gainDb = -4; hs.q = 0.7;
        juce::AudioBuffer<float> ref (1, n);
        {
            auto d1 = designBand (bb, fs), d2 = designBand (hs, fs);
            std::vector<double> z (40, 0.0);
            auto run = [&] (const BandDesign& d, std::vector<float>& x)
            {
                for (int k = 0; k < d.numSections; ++k)
                {
                    const auto& c = d.sections[(size_t) k]; double z1 = 0, z2 = 0;
                    for (auto& v : x) { const double y = c.b0 * v + z1; z1 = c.b1 * v - c.a1 * y + z2; z2 = c.b2 * v - c.a2 * y; v = (float) y; }
                }
            };
            std::vector<float> r2 = track; run (d1, r2); run (d2, r2);
            for (int i = 0; i < n; ++i) ref.setSample (0, i, r2[(size_t) i]);
        }
        auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("hs_ref.wav");
        wav.deleteFile();
        {
            juce::WavAudioFormat fmt;
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), fs, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (ref, 0, n);
        }
        std::array<double, refmatch::kPoints> refC {}; juce::String err;
        const bool ok = refmatch::analyseFile (wav, refC, err);
        CHECK (ok, "no se pudo analizar la referencia");
        refmatch::Ltas lt; for (int pos = 0; pos + refmatch::Ltas::size <= n; pos += refmatch::Ltas::size / 2) lt.addFrame (track.data() + pos);
        const auto diff = refmatch::difference (refC, lt.curve (fs));
        const auto prop = refmatch::propose (diff, fs);
        // la propuesta, aplicada, debe acercar la pista a la referencia (error medio en dB, 100 Hz - 12 kHz)
        double errBefore = 0, errAfter = 0; int cnt = 0;
        for (int i = 0; i < refmatch::kPoints; ++i)
        {
            const double f = refmatch::pointFreq (i); if (f < 100 || f > 12000) continue;
            double eq = 0; for (auto& b : prop) eq += 20 * std::log10 (bandMagnitude (designBand (b, fs), 2 * kPi * f / fs));
            errBefore += std::abs (diff[(size_t) i]); errAfter += std::abs (diff[(size_t) i] - eq / 0.7); ++cnt;
        }
        errBefore /= cnt; errAfter /= cnt;
        bool bellNear2k = false; for (auto& b : prop) if (b.type == BandType::Bell && b.freqHz > 1300 && b.freqHz < 3000 && b.gainDb > 2.5) bellNear2k = true;
        std::printf ("    %d bandas propuestas; diferencia media %.2f dB -> %.2f dB (con la propuesta al 100 %%)\n", (int) prop.size(), errBefore, errAfter);
        for (auto& b : prop) std::printf ("      tipo %d  %.0f Hz  %+.1f dB  Q %.2f\n", (int) b.type, b.freqHz, b.gainDb, b.q);
        CHECK (bellNear2k, "no propone la campana de 2 kHz");
        CHECK (errAfter < errBefore * 0.5, "la propuesta no acerca a la referencia");
    }

    std::printf (failures == 0 ? "\nTODAS LAS PRUEBAS SUPERADAS\n" : "\n%d FALLOS\n", failures);
    return failures == 0 ? 0 : 1;
}
