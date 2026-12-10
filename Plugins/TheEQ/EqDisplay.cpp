#include "EqDisplay.h"

using namespace heq;

namespace
{
constexpr double kMinFreq = 20.0, kMaxFreq = 20000.0;
constexpr double kDbRange = 24.0;                 // visor de EQ: +-24 dB
constexpr double kSpecTop = 6.0, kSpecBottom = -90.0;
constexpr double kSpecTilt = 4.5;                 // dB/octava, como en los EQ profesionales
}

EqDisplay::EqDisplay (TheEQAudioProcessor& p) : proc (p)
{
    histPre.assign ((size_t) fftSize, 0.0f);
    histPost.assign ((size_t) fftSize, 0.0f);
    fftData.assign ((size_t) fftSize * 2, 0.0f);
    specPre.assign ((size_t) fftSize / 2 + 1, -120.0f);
    specPost.assign ((size_t) fftSize / 2 + 1, -120.0f);
    scratch.assign ((size_t) AnalyzerFifo::size, 0.0f);
    planeImage = theme::plane();

    setOpaque (true);
    startTimerHz (30);

    for (auto* b : { &refButton, &applyButton })
    {
        b->setColour (juce::TextButton::buttonColourId, theme::navyDeep);
        b->setColour (juce::TextButton::textColourOffId, theme::paper);
        addAndMakeVisible (*b);
    }
    listenButton.setColour (juce::ToggleButton::tickColourId, theme::bandColour (6));
    addAndMakeVisible (listenButton);
    refButton.setTooltip (heq::T ("Carga un tema de referencia (wav, aiff, flac, mp3): su espectro medio se compara con el de tu pista"));
    listenButton.setTooltip (heq::T ("Mientras está encendido, escucha la pista (la entrada de la EQ) para conocer su espectro medio. Deja sonar al menos 20 segundos"));
    applyButton.setTooltip (heq::T ("Pone en las bandas libres una propuesta suave (al 70 %) para acercarte a la referencia. Se deshace con el botón de deshacer"));
    refButton.onClick = [this] { loadReference(); };
    listenButton.onClick = [this] { if (listenButton.getToggleState()) { trackLtas.reset(); ltasSinceFrame = 0; } };
    applyButton.onClick = [this] { applyProposal(); };
    applyButton.setEnabled (false);
}

void EqDisplay::loadReference()
{
    refChooser = std::make_unique<juce::FileChooser> (heq::T ("Tema de referencia"), juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a");
    refChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        juce::String err;
        if (heq::refmatch::analyseFile (f, refCurve, err)) { hasRef = true; refName = f.getFileNameWithoutExtension(); updateMatch(); }
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, heq::T ("Referencia"), err);
    });
}

void EqDisplay::updateMatch()
{
    hasDiff = false; proposal.clear();
    if (hasRef && trackLtas.seconds (proc.getSampleRateSafe()) > 3.0)
    {
        diffCurve = heq::refmatch::difference (refCurve, trackLtas.curve (proc.getSampleRateSafe()));
        proposal = heq::refmatch::propose (diffCurve, proc.getSampleRateSafe());
        hasDiff = true;
    }
    applyButton.setEnabled (hasDiff && ! proposal.empty());
    applyButton.setButtonText (proposal.empty() ? heq::T ("APLICAR") : heq::T ("APLICAR ") + juce::String ((int) proposal.size()) + heq::T (" BANDAS"));
}

void EqDisplay::applyProposal()
{
    if (proposal.empty()) return;
    proc.presets->history.beginBatch();   // un solo paso de deshacer
    size_t k = 0;
    for (int b = 0; b < kNumBands && k < proposal.size(); ++b)
    {
        if (param (b, heq::ids::on)->getValue() > 0.5f) continue;   // solo bandas libres
        const auto& s = proposal[k++];
        setParam (b, heq::ids::type, (float) (int) s.type);
        setParam (b, heq::ids::freq, (float) s.freqHz);
        setParam (b, heq::ids::gain, (float) s.gainDb);
        setParam (b, heq::ids::q, (float) s.q);
        setParam (b, heq::ids::on, 1.0f);
    }
    proc.presets->history.endBatch();
}

EqDisplay::~EqDisplay() { stopTimer(); }

void EqDisplay::resized()
{
    auto r = plotArea().toNearestInt().reduced (10, 8);
    auto row = r.removeFromBottom (26).withTrimmedBottom (2);
    refButton.setBounds (row.removeFromLeft (110)); row.removeFromLeft (6);
    listenButton.setBounds (row.removeFromLeft (130)); row.removeFromLeft (6);
    applyButton.setBounds (row.removeFromLeft (150));
}

// ----------------------------------------------------------------------------
juce::Rectangle<float> EqDisplay::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (12).withTrimmedRight (40).withTrimmedTop (14).withTrimmedBottom (26);
}

float EqDisplay::freqToX (double f) const
{
    auto r = plotArea();
    return r.getX() + (float) (std::log (f / kMinFreq) / std::log (kMaxFreq / kMinFreq)) * r.getWidth();
}

double EqDisplay::xToFreq (float x) const
{
    auto r = plotArea();
    return kMinFreq * std::pow (kMaxFreq / kMinFreq, (double) ((x - r.getX()) / r.getWidth()));
}

float EqDisplay::dbToY (double db) const
{
    auto r = plotArea();
    return r.getCentreY() - (float) (db / kDbRange) * r.getHeight() * 0.5f;
}

double EqDisplay::yToDb (float y) const
{
    auto r = plotArea();
    return (double) (r.getCentreY() - y) / (r.getHeight() * 0.5) * kDbRange;
}

float EqDisplay::specDbToY (double db) const
{
    auto r = plotArea();
    const double n = (db - kSpecBottom) / (kSpecTop - kSpecBottom);
    return r.getBottom() - (float) juce::jlimit (0.0, 1.05, n) * r.getHeight();
}

// ----------------------------------------------------------------------------
juce::RangedAudioParameter* EqDisplay::param (int band, const char* name) const
{
    return proc.apvts.getParameter (ids::band (band, name));
}

void EqDisplay::setParam (int band, const char* name, float value)
{
    if (auto* p = param (band, name))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void EqDisplay::setSelectedBand (int b)
{
    selected = juce::jlimit (0, kNumBands - 1, b);
    repaint();
}

juce::Point<float> EqDisplay::nodePosition (int b) const
{
    const auto s = proc.readBandSettings (b);
    const double db = typeHasGain (s.type) ? s.gainDb : 0.0;
    return { freqToX (juce::jlimit (kMinFreq, kMaxFreq, s.freqHz)), dbToY (db) };
}

int EqDisplay::hitTestNode (juce::Point<float> pos) const
{
    int best = -1;
    float bestDist = 12.0f;
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! proc.isBandOn (b))
            continue;
        const float d = nodePosition (b).getDistanceFrom (pos);
        if (d < bestDist) { bestDist = d; best = b; }
    }
    return best;
}

// ----------------------------------------------------------------------------
//  Analizador
// ----------------------------------------------------------------------------
void EqDisplay::pullAnalyzer (AnalyzerFifo& fifo, std::vector<float>& history, int& writePos, std::vector<float>& spectrumDb)
{
    const int got = fifo.pull (scratch.data(), (int) scratch.size());
    const bool learn = (&fifo == &proc.analyzerPre) && listenButton.getToggleState();
    for (int i = 0; i < got; ++i)
    {
        history[(size_t) writePos] = scratch[(size_t) i];
        writePos = (writePos + 1) % fftSize;
        if (learn)
        {
            constexpr int L = heq::refmatch::Ltas::size;
            ltasRing[(size_t) ltasPos] = scratch[(size_t) i]; ltasPos = (ltasPos + 1) % L;
            if (++ltasSinceFrame >= L / 2)
            {
                ltasSinceFrame = 0;
                std::vector<float> frame ((size_t) L);
                for (int k = 0; k < L; ++k) frame[(size_t) k] = ltasRing[(size_t) ((ltasPos + k) % L)];
                trackLtas.addFrame (frame.data());
                if (trackLtas.numFrames() % 8 == 0) updateMatch();
            }
        }
    }

    if (got == 0)
    {
        for (auto& v : spectrumDb) v = juce::jmax (-120.0f, v - 1.5f);
        return;
    }

    std::fill (fftData.begin(), fftData.end(), 0.0f);
    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = history[(size_t) ((writePos + i) % fftSize)];

    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float norm = 4.0f / (float) fftSize;   // ventana de Hann: ganancia coherente 0.5
    for (size_t k = 0; k < spectrumDb.size(); ++k)
    {
        const float db = juce::Decibels::gainToDecibels (fftData[k] * norm, -120.0f);
        auto& s = spectrumDb[k];
        s = db > s ? 0.5f * s + 0.5f * db : juce::jmax (db, s - 1.2f);
    }
}

void EqDisplay::timerCallback()
{
    pullAnalyzer (proc.analyzerPre, histPre, posPre, specPre);
    pullAnalyzer (proc.analyzerPost, histPost, posPost, specPost);
    if (rightHeld >= 0 && proc.listenBand.load() != rightHeld && juce::Time::getMillisecondCounter() - rightDownMs > 180)
        proc.listenBand.store (rightHeld);
    repaint();
}

// ----------------------------------------------------------------------------
//  Dibujo
// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------
//  Piel "carta de navegacion" (VFR): papel de carta, rejilla de meridianos,
//  relieve para el espectro, ruta en magenta y bandas como radiofaros (VOR).
//  De noche (tema oscuro), la misma carta en version nocturna.
// ----------------------------------------------------------------------------
namespace chart
{
struct Palette { juce::Colour land, landEdge, grid, gridMajor, ink, inkSoft, route, casing, terrain, terrainLine, contour; };
inline Palette palette()
{
    if (heq::theme::isDark())
        return { juce::Colour (0xff142238), juce::Colour (0xff0e1a2c), juce::Colour (0xff2a3d58), juce::Colour (0xff3d5677),
                 juce::Colour (0xffe8eef8), juce::Colour (0xff9fb3cc), juce::Colour (0xffd36fc3), juce::Colour (0xff142238),
                 juce::Colour (0xff3b4a5c), juce::Colour (0xff8c7a55), juce::Colour (0xff5b7190) };
    return { juce::Colour (0xffe7eedc), juce::Colour (0xffd6e0c6), juce::Colour (0xffc7d4b4), juce::Colour (0xffa3b58c),
             juce::Colour (0xff1f3b63), juce::Colour (0xff4a5d78), juce::Colour (0xff9a3b8a), juce::Colour (0xfff7f4ea),
             juce::Colour (0xffd8c9a0), juce::Colour (0xffa08c5b), juce::Colour (0xff7f9a6a) };
}

inline void dashedLine (juce::Graphics& g, juce::Line<float> l, float w, float on, float off)
{
    juce::Path p; p.startNewSubPath (l.getStart()); p.lineTo (l.getEnd());
    const float dash[] { on, off }; juce::Path d; juce::PathStrokeType (w).createDashedStroke (d, p, dash, 2); g.fillPath (d);
}

// Rosa de los vientos tenue, como la de los VOR de la carta
inline void compassRose (juce::Graphics& g, juce::Point<float> c, float R, juce::Colour col)
{
    g.setColour (col);
    g.drawEllipse (juce::Rectangle<float> (R * 2, R * 2).withCentre (c), 1.0f);
    for (int k = 0; k < 72; ++k)
    {
        const float a = (float) k * juce::MathConstants<float>::twoPi / 72.0f;
        const float len = k % 18 == 0 ? R * 0.16f : (k % 2 == 0 ? R * 0.07f : R * 0.04f);
        g.drawLine (c.x + std::sin (a) * R, c.y - std::cos (a) * R, c.x + std::sin (a) * (R - len), c.y - std::cos (a) * (R - len), 1.0f);
    }
    g.setFont (heq::theme::font (R * 0.12f, 700, 0.1f));
    const char* card[] { "N", "E", "S", "W" };
    for (int k = 0; k < 4; ++k)
    {
        const float a = (float) k * juce::MathConstants<float>::halfPi;
        g.drawText (card[k], juce::Rectangle<float> (R * 0.3f, R * 0.18f).withCentre ({ c.x + std::sin (a) * R * 0.72f, c.y - std::cos (a) * R * 0.72f }), juce::Justification::centred);
    }
}

// Radiofaro VOR: hexagono con punto central (y aro de rosa si esta seleccionado)
inline void vor (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour ink, juce::Colour band, juce::Colour paperCol, bool selected)
{
    juce::Path hex;
    for (int k = 0; k < 6; ++k)
    {
        const float a = juce::MathConstants<float>::pi / 6.0f + (float) k * juce::MathConstants<float>::pi / 3.0f;
        const juce::Point<float> pt (c.x + std::cos (a) * r, c.y + std::sin (a) * r);
        if (k == 0) hex.startNewSubPath (pt); else hex.lineTo (pt);
    }
    hex.closeSubPath();
    if (selected)
    {
        g.setColour (ink.withAlpha (0.85f));
        g.drawEllipse (juce::Rectangle<float> (r * 3.4f, r * 3.4f).withCentre (c), 1.2f);
        for (int k = 0; k < 36; ++k)
        {
            const float a = (float) k * juce::MathConstants<float>::twoPi / 36.0f, R = r * 1.7f, len = k % 9 == 0 ? 5.0f : 2.5f;
            g.drawLine (c.x + std::sin (a) * R, c.y - std::cos (a) * R, c.x + std::sin (a) * (R + len), c.y - std::cos (a) * (R + len), 1.0f);
        }
    }
    g.setColour (paperCol); g.fillPath (hex);
    g.setColour (ink); g.strokePath (hex, juce::PathStrokeType (1.6f));
    g.setColour (band); g.fillEllipse (juce::Rectangle<float> (r * 0.9f, r * 0.9f).withCentre (c));
}
} // namespace chart

// ----------------------------------------------------------------------------
//  Picos del espectro
// ----------------------------------------------------------------------------
EqDisplay::Peak EqDisplay::peakNear (const std::vector<float>& spec, double hz, double octaves) const
{
    const double binHz = proc.getSampleRateSafe() / fftSize;
    const int n = (int) spec.size();
    const int k0 = juce::jlimit (1, n - 2, (int) (hz * std::pow (2.0, -octaves) / binHz));
    const int k1 = juce::jlimit (1, n - 2, (int) std::ceil (hz * std::pow (2.0, octaves) / binHz));
    int best = k0; double bestV = -1e9;
    for (int k = k0; k <= k1; ++k)
    {
        const double v = spec[(size_t) k] + kSpecTilt * std::log2 (std::max (1.0, k * binHz) / 1000.0);   // el pico que se ve
        if (v > bestV) { bestV = v; best = k; }
    }
    // interpolacion parabolica: frecuencia mas fina que un bin
    const double a = spec[(size_t) best - 1], b = spec[(size_t) best], c = spec[(size_t) best + 1];
    const double den = a - 2.0 * b + c;
    const double off = std::abs (den) > 1e-9 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0;
    Peak p;
    p.hz = juce::jmax (1.0, (best + off) * binHz);
    p.db = (float) (b - 0.25 * (a - c) * off);
    p.dispDb = (float) (p.db + kSpecTilt * std::log2 (p.hz / 1000.0));
    return p;
}

std::vector<EqDisplay::Peak> EqDisplay::findPeaks (const std::vector<float>& spec, int maxPeaks) const
{
    // maximos locales que sobresalen al menos 6 dB de su entorno (un tercio de octava a cada lado)
    std::vector<Peak> out;
    const double binHz = proc.getSampleRateSafe() / fftSize;
    for (double f = 25.0; f < std::min (20000.0, 0.45 * proc.getSampleRateSafe()); f *= std::pow (2.0, 1.0 / 24.0))
    {
        const auto p = peakNear (spec, f, 1.0 / 48.0);
        if (p.db < -90.0f) continue;
        const int k = (int) std::round (p.hz / binHz);
        double floorL = 1e9, floorR = 1e9;
        for (int j = (int) (k / std::pow (2.0, 1.0 / 3.0)); j < k; ++j) floorL = std::min (floorL, (double) spec[(size_t) juce::jmax (0, j)]);
        for (int j = k + 1; j <= (int) (k * std::pow (2.0, 1.0 / 3.0)) && j < (int) spec.size(); ++j) floorR = std::min (floorR, (double) spec[(size_t) j]);
        if (p.db - std::max (floorL, floorR) < 9.0) continue;   // solo lo que de verdad sobresale
        if (! out.empty() && std::abs (std::log2 (out.back().hz / p.hz)) < 1.0 / 6.0)
        { if (p.db > out.back().db) out.back() = p; continue; }
        out.push_back (p);
    }
    std::sort (out.begin(), out.end(), [] (const Peak& a, const Peak& b) { return a.db > b.db; });
    if ((int) out.size() > maxPeaks) out.resize ((size_t) maxPeaks);
    std::sort (out.begin(), out.end(), [] (const Peak& a, const Peak& b) { return a.hz < b.hz; });
    return out;
}

juce::String EqDisplay::peakLabel (const Peak& p) const
{
    static const char* names[] { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    const int midi = (int) std::round (69.0 + 12.0 * std::log2 (p.hz / 440.0));
    const int cents = (int) std::round (100.0 * (69.0 + 12.0 * std::log2 (p.hz / 440.0) - midi));
    juce::String t = p.hz >= 1000.0 ? heq::theme::num (p.hz / 1000.0, 2) + " kHz" : heq::theme::num (p.hz, 0) + " Hz";
    if (midi >= 12 && midi < 132)
        t << "  ·  " << juce::String::fromUTF8 (names[midi % 12]) << juce::String (midi / 12 - 1)
          << (cents == 0 ? juce::String() : juce::String (" ") + (cents > 0 ? "+" : "") + juce::String (cents) + " c");
    t << "  ·  " << heq::theme::num (p.db, 1) << " dB";
    return t;
}

void EqDisplay::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto r = plotArea();
    const double fs = proc.getSampleRateSafe();

    const auto C = chart::palette();
    // Papel de la carta
    g.setColour (C.landEdge); g.fillAll();
    g.setColour (C.land); g.fillRect (r);
    juce::ignoreUnused (bounds);

    // Marca de agua: rosa de los vientos
    chart::compassRose (g, r.getCentre(), r.getHeight() * 0.36f, C.ink.withAlpha (0.08f));

    // Rejilla
    g.setFont (theme::font (10.0f, 600, 0.05f));
    for (double f : { 20.0, 30.0, 40.0, 50.0, 60.0, 80.0, 100.0, 200.0, 300.0, 400.0, 500.0, 600.0, 800.0,
                      1000.0, 2000.0, 3000.0, 4000.0, 5000.0, 6000.0, 8000.0, 10000.0, 20000.0 })
    {
        const float x = freqToX (f);
        const bool major = juce::approximatelyEqual (f, 100.0) || juce::approximatelyEqual (f, 1000.0) || juce::approximatelyEqual (f, 10000.0);
        g.setColour (major ? C.gridMajor : C.grid);
        if (major) g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        else chart::dashedLine (g, { x, r.getY(), x, r.getBottom() }, 1.0f, 2.0f, 4.0f);
    }

    for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = freqToX (f);
        const auto txt = f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f);
        g.setColour (C.inkSoft);
        g.drawText (txt, juce::Rectangle<float> (x - 20, r.getBottom() + 8, 40, 14), juce::Justification::centred);
    }

    for (int db = -24; db <= 24; db += 6)
    {
        const float y = dbToY (db);
        g.setColour (db == 0 ? C.gridMajor : C.grid);
        if (db == 0) g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        else chart::dashedLine (g, { r.getX(), y, r.getRight(), y }, 1.0f, 2.0f, 4.0f);
        g.setColour (db == 0 ? C.ink : C.inkSoft);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (r.getRight() + 9, y - 7, 30, 14),
                    juce::Justification::centredLeft);
    }

    // Espectros (entrada: linea tenue; salida: relleno)
    auto spectrumPath = [&] (const std::vector<float>& spec, bool closed)
    {
        juce::Path p;
        const double binHz = fs / fftSize;
        bool started = false;
        for (float x = r.getX(); x <= r.getRight(); x += 2.0f)
        {
            const double f0 = xToFreq (x), f1 = xToFreq (x + 2.0f);
            const double b0 = f0 / binHz, b1 = f1 / binHz;
            double db;
            if ((int) b1 > (int) b0 + 1)
            {
                db = -200.0;
                for (int k = (int) b0; k <= (int) b1 && k < (int) spec.size(); ++k)
                    db = std::max (db, (double) spec[(size_t) k]);
            }
            else
            {
                const int k = juce::jlimit (0, (int) spec.size() - 2, (int) b0);
                const double t = b0 - k;
                db = spec[(size_t) k] * (1.0 - t) + spec[(size_t) k + 1] * t;
            }
            db += kSpecTilt * std::log2 (f0 / 1000.0);
            const float y = specDbToY (db);
            if (! started) { p.startNewSubPath (x, closed ? r.getBottom() : y); if (closed) p.lineTo (x, y); started = true; }
            else p.lineTo (x, y);
        }
        if (closed) { p.lineTo (r.getRight(), r.getBottom()); p.closeSubPath(); }
        return p;
    };

    {
        const auto& shownPost = grabbing ? frozen : specPost;
        auto post = spectrumPath (shownPost, true);
        // el espectro de salida es el relieve; la entrada, una curva de nivel
        g.setColour (C.terrain.withAlpha (0.55f));
        g.fillPath (post);
        g.setColour (C.terrainLine.withAlpha (0.8f));
        g.strokePath (spectrumPath (shownPost, false), juce::PathStrokeType (1.0f));

        g.setColour (C.contour.withAlpha (0.6f));
        g.strokePath (spectrumPath (specPre, false), juce::PathStrokeType (0.9f));

        // Lo que la EQ suma (calido) y resta (frio) a la senal real, entre entrada y salida
        auto dbAtX = [&] (const std::vector<float>& spec, float x)
        {
            const double binHz = fs / fftSize;
            const double f0 = xToFreq (x), b0 = f0 / binHz, b1 = xToFreq (x + 2.0f) / binHz;
            double db = -200.0;
            if ((int) b1 > (int) b0 + 1)
                for (int k = (int) b0; k <= (int) b1 && k < (int) spec.size(); ++k) db = std::max (db, (double) spec[(size_t) k]);
            else
            {
                const int k = juce::jlimit (0, (int) spec.size() - 2, (int) b0);
                const double t = juce::jlimit (0.0, 1.0, b0 - k);
                db = spec[(size_t) k] * (1.0 - t) + spec[(size_t) k + 1] * t;
            }
            return db + kSpecTilt * std::log2 (f0 / 1000.0);
        };
        if (! grabbing)
        {
            g.saveState();
            g.reduceClipRegion (r.toNearestInt());
            hs::paintSpectrumDiff (g, r, [&] (float x) { return dbAtX (specPre, x); }, [&] (float x) { return dbAtX (specPost, x); },
                                   [&] (double db) { return specDbToY (db); }, -96.0, 0.5f);
            g.restoreState();
            hs::paintDiffLegend (g, juce::Rectangle<float> (r.getX() + 12.0f, r.getY() + 10.0f, 160.0f, 14.0f), C.ink.withAlpha (0.75f));
        }
    }

    // Curvas de EQ
    std::array<BandDesign, kNumBands> staticD, dynD;
    std::array<bool, kNumBands> on {};
    bool anyDyn = false;
    for (int b = 0; b < kNumBands; ++b)
    {
        on[(size_t) b] = proc.isBandOn (b);
        if (! on[(size_t) b]) continue;
        auto s = proc.readBandSettings (b);
        staticD[(size_t) b] = designBand (s, fs);
        const float dg = proc.dynGainDb[(size_t) b].load();
        if (std::abs (dg) > 0.05f)
        {
            anyDyn = true;
            s.gainDb += dg;
        }
        dynD[(size_t) b] = designBand (s, fs);
    }

    juce::Path total, totalDyn, selectedFill;
    const bool selOn = on[(size_t) selected];
    bool firstPoint = true;
    for (float x = r.getX(); x <= r.getRight() + 0.5f; x += 1.5f)
    {
        const double f = xToFreq (x);
        const double w = 2.0 * kPi * f / fs;
        double sum = 0.0, sumDyn = 0.0, sel = 0.0;
        if (f < 0.5 * fs)
        {
            for (int b = 0; b < kNumBands; ++b)
            {
                if (! on[(size_t) b]) continue;
                const double m = gainToDb (bandMagnitude (staticD[(size_t) b], w));
                sum += m;
                sumDyn += gainToDb (bandMagnitude (dynD[(size_t) b], w));
                if (b == selected) sel = m;
            }
        }
        const float y = dbToY (juce::jlimit (-60.0, 60.0, sum));
        const float yd = dbToY (juce::jlimit (-60.0, 60.0, sumDyn));
        const float ys = dbToY (juce::jlimit (-60.0, 60.0, sel));
        if (firstPoint) { total.startNewSubPath (x, y); totalDyn.startNewSubPath (x, yd); selectedFill.startNewSubPath (x, dbToY (0)); firstPoint = false; }
        total.lineTo (x, y);
        totalDyn.lineTo (x, yd);
        selectedFill.lineTo (x, ys);
    }
    selectedFill.lineTo (r.getRight(), dbToY (0));
    selectedFill.closeSubPath();

    g.saveState();
    g.reduceClipRegion (r.toNearestInt());

    if (selOn)
    {
        g.setColour (C.route.withAlpha (0.10f));
        g.fillPath (selectedFill);
    }

    // La ruta: linea magenta con borde claro, como las rutas de la carta
    auto route = [&] (const juce::Path& p, float w, float alpha)
    {
        g.setColour (C.casing.withAlpha (0.9f * alpha)); g.strokePath (p, juce::PathStrokeType (w + 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (C.route.withAlpha (alpha));          g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    if (anyDyn)
    {
        const float dash[] { 5.0f, 4.0f }; juce::Path d; juce::PathStrokeType (1.4f).createDashedStroke (d, total, dash, 2);
        g.setColour (C.route.withAlpha (0.55f)); g.fillPath (d);
        route (totalDyn, 2.6f, 1.0f);
    }
    else route (total, 2.6f, 1.0f);
    g.restoreState();

    // EQ por referencia: lo que le falta (o le sobra) a la pista frente a la referencia
    if (hasDiff)
    {
        juce::Path dp;
        for (int i = 0; i < heq::refmatch::kPoints; ++i)
        {
            const float x = freqToX (heq::refmatch::pointFreq (i)), y = dbToY (diffCurve[(size_t) i]);
            if (i == 0) dp.startNewSubPath (x, y); else dp.lineTo (x, y);
        }
        const float dash[] { 6.0f, 4.0f };
        juce::Path dashed; juce::PathStrokeType (1.6f).createDashedStroke (dashed, dp, dash, 2);
        g.setColour (theme::bandColour (6).withAlpha (0.9f)); g.fillPath (dashed);
    }
    if (hasRef || listenButton.getToggleState())
    {
        auto lr = plotArea().reduced (12, 0).removeFromBottom (58).removeFromTop (18);
        g.setColour (theme::bandColour (6)); g.setFont (theme::font (9.5f, 700, 0.12f));
        juce::String st = hasRef ? heq::T ("REFERENCIA: ") + refName.toUpperCase() : heq::T ("SIN REFERENCIA");
        st << heq::T ("  ·  PISTA ESCUCHADA ") << juce::String ((int) trackLtas.seconds (proc.getSampleRateSafe())) << " s";
        if (hasDiff) st << heq::T ("  ·  - - DIFERENCIA");
        g.drawText (st, lr.toFloat(), juce::Justification::centredLeft);
    }

    // Picos del espectro: el mas cercano al raton, o todos mientras se mantiene pulsado
    {
        const bool overNode = hitTestNode (mousePos) >= 0;
        std::vector<Peak> marks;
        if (grabbing) marks = grabPeaks;
        else if (dragging < 0 && ! overNode && r.contains (mousePos))
            marks.push_back (peakNear (specPost, xToFreq (mousePos.x), 1.0 / 6.0));
        g.setFont (theme::font (10.5f, 600, 0.03f));
        juce::Array<juce::Rectangle<float>> placed;
        for (const auto& pk : marks)
        {
            if (pk.db < -100.0f) continue;
            const float x = freqToX (pk.hz), y = juce::jlimit (r.getY() + 4.0f, r.getBottom(), specDbToY (pk.dispDb));
            g.setColour (C.ink.withAlpha (0.55f));
            chart::dashedLine (g, { x, y + 6.0f, x, r.getBottom() }, 1.0f, 3.0f, 3.0f);
            juce::Path tri; tri.addTriangle (x - 5.0f, y - 9.0f, x + 5.0f, y - 9.0f, x, y - 1.0f);
            g.setColour (C.ink); g.fillPath (tri);
            {
                const auto txt = peakLabel (pk);
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 14.0f;
                auto box = juce::Rectangle<float> (w, 18.0f).withCentre ({ x, y - 20.0f }).constrainedWithin (r);
                for (int tries = 0; tries < 8; ++tries)   // que las etiquetas no se pisen
                {
                    bool clash = false;
                    for (auto& o : placed) if (o.expanded (2.0f).intersects (box)) { clash = true; break; }
                    if (! clash) break;
                    box = box.translated (0, box.getY() - 22.0f < r.getY() ? 22.0f * (tries + 2) : -22.0f).constrainedWithin (r);
                }
                placed.add (box);
                g.setColour (C.land); g.fillRect (box);
                g.setColour (C.ink);  g.drawRect (box, 1.0f); g.drawText (txt, box, juce::Justification::centred);
            }
        }
        if (grabbing)
        {
            g.setColour (C.ink); g.setFont (theme::font (9.5f, 700, 0.12f));
            g.drawText (heq::T ("ESPECTRO CONGELADO  ·  ARRASTRA UN PICO PARA CREAR UNA BANDA"),
                        r.reduced (12.0f, 8.0f).removeFromTop (14.0f), juce::Justification::centredLeft);
        }
    }

    // Nodos
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! on[(size_t) b]) continue;
        const auto pos = nodePosition (b);
        const auto col = theme::bandColour (b);
        const float rad = (b == hovered || b == dragging) ? 8.5f : 7.5f;

        // Indicador de ganancia dinamica
        const float dg = proc.dynGainDb[(size_t) b].load();
        if (std::abs (dg) > 0.05f)
        {
            const auto dynPos = juce::Point<float> (pos.x, dbToY (proc.readBandSettings (b).gainDb + dg));
            g.setColour (col.withAlpha (0.8f));
            g.drawLine ({ pos, dynPos }, 2.0f);
            g.drawEllipse (juce::Rectangle<float> (9, 9).withCentre (dynPos), 1.5f);
        }

        chart::vor (g, pos, rad + 1.5f, C.ink, col, C.land, b == selected);
        // indicativo del radiofaro, en su recuadro, como en la carta
        g.setFont (theme::font (9.5f, 700, 0.06f));
        auto tag = juce::Rectangle<float> (18, 14).withPosition (pos.x + rad + 4.0f, pos.y - rad - 14.0f);
        if (tag.getRight() > r.getRight()) tag.setX (pos.x - rad - 22.0f);
        if (tag.getY() < r.getY()) tag.setY (pos.y + rad + 2.0f);
        g.setColour (C.ink); g.fillRect (tag);
        g.setColour (C.land); g.drawText (juce::String (b + 1), tag, juce::Justification::centred);
    }

    // Escucha de banda: zona resaltada y aviso
    if (const int lb = proc.auditionedBand(); lb >= 0 && lb < kNumBands && on[(size_t) lb] && proc.getEqMode() == 0)
    {
        const auto s = proc.readBandSettings (lb);
        const double q = juce::jlimit (0.5, 12.0, s.q) * 1.3;
        const double bw = 2.0 * std::asinh (1.0 / (2.0 * q)) / std::log (2.0);
        const float x0 = freqToX (s.freqHz / std::pow (2.0, 0.5 * bw)), x1 = freqToX (s.freqHz * std::pow (2.0, 0.5 * bw));
        g.setColour (theme::bandColour (lb).withAlpha (0.16f));
        g.fillRect (juce::Rectangle<float> (x0, r.getY(), x1 - x0, r.getHeight()).getIntersection (r));
        g.setColour (C.ink); g.setFont (theme::font (10.0f, 700, 0.12f));
        g.drawText (heq::T ("ESCUCHANDO BANDA ") + juce::String (lb + 1), r.reduced (12.0f, 8.0f).removeFromTop (14.0f), juce::Justification::centredRight);
    }

    // Lectura del nodo activo
    const int info = dragging >= 0 ? dragging : hovered;
    if (info >= 0 && on[(size_t) info])
    {
        const auto s = proc.readBandSettings (info);
        juce::String txt = (s.freqHz >= 1000.0 ? heq::theme::num (s.freqHz / 1000.0, 2) + " kHz" : heq::theme::num (s.freqHz, 0) + " Hz");
        if (typeHasGain (s.type)) txt << "   " << (s.gainDb > 0 ? "+" : "") << heq::theme::num (s.gainDb, 1) << " dB";
        if (! typeUsesSlope (s.type)) txt << "   Q " << heq::theme::num (s.q, 2);

        const auto pos = nodePosition (info);
        g.setFont (theme::font (11.0f, 600, 0.04f));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 18.0f;
        auto box = juce::Rectangle<float> (w, 22).withCentre (pos.translated (0, pos.y > r.getCentreY() ? -26.0f : 26.0f));
        box = box.constrainedWithin (r);
        g.setColour (C.land);
        g.fillRect (box);
        g.setColour (C.ink);
        g.drawRect (box, 1.2f);
        g.drawText (txt, box, juce::Justification::centred);
    }

    // Marco de la carta: escala de minutos en blanco y negro, como el borde de una carta VFR
    {
        const auto fr = r.expanded (5.0f);
        g.setColour (C.ink); g.drawRect (fr, 1.0f); g.drawRect (r, 1.0f);
        const float step = 18.0f;
        for (float x = fr.getX(); x < fr.getRight(); x += step * 2)
        {
            g.fillRect (juce::Rectangle<float> (x, fr.getY(), juce::jmin (step, fr.getRight() - x), 5.0f));
        }
        for (float y = fr.getY(); y < fr.getBottom(); y += step * 2)
        {
            g.fillRect (juce::Rectangle<float> (fr.getX(), y, 5.0f, juce::jmin (step, fr.getBottom() - y)));
            g.fillRect (juce::Rectangle<float> (fr.getRight() - 5.0f, y, 5.0f, juce::jmin (step, fr.getBottom() - y)));
        }
    }
}

// ----------------------------------------------------------------------------
//  Raton
// ----------------------------------------------------------------------------
void EqDisplay::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitTestNode (e.position);
    mousePos = e.position;
    if (h != hovered) hovered = h;
    repaint();
    setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void EqDisplay::mouseExit (const juce::MouseEvent&) { hovered = -1; mousePos = { -1.0f, -1.0f }; repaint(); }

void EqDisplay::showBandMenu (int h)
{
    juce::PopupMenu m, types, places;
    const auto s = proc.readBandSettings (h);
    const auto typeNames = bandTypeNames();
    for (int i = 0; i < typeNames.size(); ++i)
        types.addItem (100 + i, typeNames[i], true, (int) s.type == i);
    const auto placeNames = placementNames();
    const int curPlace = (int) proc.apvts.getRawParameterValue (ids::band (h, ids::placement))->load();
    for (int i = 0; i < placeNames.size(); ++i)
        places.addItem (200 + i, placeNames[i], true, curPlace == i);

    const bool dyn = proc.apvts.getRawParameterValue (ids::band (h, ids::dynOn))->load() > 0.5f;
    m.addSubMenu (T ("Tipo"), types);
    m.addSubMenu (T ("Canal"), places);
    m.addItem (1, T ("Dinámica"), typeSupportsDynamics (s.type), dyn);
    m.addSeparator();
    m.addItem (2, T ("Apagar banda"));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                     [this, h, dyn] (int r)
                     {
                         if (r >= 200)      setParam (h, ids::placement, (float) (r - 200));
                         else if (r >= 100) setParam (h, ids::type, (float) (r - 100));
                         else if (r == 1)   setParam (h, ids::dynOn, dyn ? 0.0f : 1.0f);
                         else if (r == 2)   setParam (h, ids::on, 0.0f);
                     });
}

void EqDisplay::mouseDown (const juce::MouseEvent& e)
{
    const int h = hitTestNode (e.position);
    mousePos = e.position;
    if (h < 0)
    {
        // Pulsar en el espectro: se congela y se marcan sus picos
        if (! e.mods.isPopupMenu() && plotArea().contains (e.position))
        {
            frozen = specPost;
            grabPeaks = findPeaks (frozen, 6);
            grabbing = true;
            repaint();
        }
        return;
    }

    setSelectedBand (h);
    if (onBandSelected) onBandSelected (h);

    if (e.mods.isPopupMenu())
    {
        // Mantener el boton derecho = escuchar la banda; un clic corto abre el menu al soltar
        rightHeld = h;
        rightDownMs = juce::Time::getMillisecondCounter();   // la escucha empieza a los 180 ms (ver timerCallback)
        dragging = h;
        dragStartPos = e.position;
        const auto s0 = proc.readBandSettings (h);
        dragStartFreq = s0.freqHz;
        dragStartGain = s0.gainDb;
        if (auto* p = param (h, ids::freq)) p->beginChangeGesture();
        if (auto* p = param (h, ids::gain)) p->beginChangeGesture();
        repaint();
        return;
    }

    dragging = h;
    dragStartPos = e.position;
    const auto s = proc.readBandSettings (h);
    dragStartFreq = s.freqHz;
    dragStartGain = s.gainDb;
    if (auto* p = param (h, ids::freq)) p->beginChangeGesture();
    if (auto* p = param (h, ids::gain)) p->beginChangeGesture();
}

void EqDisplay::mouseDrag (const juce::MouseEvent& e)
{
    mousePos = e.position;
    if (grabbing && dragging < 0)
    {
        // arrastrar un pico marcado crea una banda de campana en su frecuencia y la mueve
        const auto start = e.mouseDownPosition;
        for (const auto& pk : grabPeaks)
        {
            const float x = freqToX (pk.hz);
            if (std::abs (start.x - x) > 14.0f || e.getDistanceFromDragStart() < 4) continue;
            for (int b = 0; b < kNumBands; ++b)
            {
                if (proc.isBandOn (b)) continue;
                setParam (b, ids::type, (float) (int) BandType::Bell);
                setParam (b, ids::freq, (float) pk.hz);
                setParam (b, ids::gain, 0.0f);
                setParam (b, ids::q, 4.0f);
                setParam (b, ids::on, 1.0f);
                setSelectedBand (b);
                if (onBandSelected) onBandSelected (b);
                dragging = b;
                dragStartPos = { x, dbToY (0.0) };
                dragStartFreq = pk.hz; dragStartGain = 0.0;
                if (auto* p = param (b, ids::freq)) p->beginChangeGesture();
                if (auto* p = param (b, ids::gain)) p->beginChangeGesture();
                dragStartPos = e.position;   // a partir de aqui, el raton mueve la banda
                break;
            }
            break;
        }
        repaint();
        return;
    }
    if (dragging < 0)
        return;

    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const auto delta = (e.position - dragStartPos) * fine;
    const double newFreq = juce::jlimit (10.0, 30000.0, xToFreq (freqToX (dragStartFreq) + delta.x));
    setParam (dragging, ids::freq, (float) newFreq);

    if (typeHasGain (proc.readBandSettings (dragging).type))
    {
        const double newGain = juce::jlimit (-24.0, 24.0, yToDb (dbToY (dragStartGain) + delta.y));
        setParam (dragging, ids::gain, (float) newGain);
    }
}

void EqDisplay::mouseUp (const juce::MouseEvent& e)
{
    if (rightHeld >= 0)
    {
        const int h = rightHeld;
        rightHeld = -1;
        proc.listenBand.store (-1);
        const bool shortClick = juce::Time::getMillisecondCounter() - rightDownMs < 350 && e.getDistanceFromDragStart() < 4;
        if (auto* p = param (h, ids::freq)) p->endChangeGesture();
        if (auto* p = param (h, ids::gain)) p->endChangeGesture();
        dragging = -1;
        repaint();
        if (shortClick) showBandMenu (h);
        return;
    }
    if (grabbing) { grabbing = false; grabPeaks.clear(); repaint(); }
    if (dragging >= 0)
    {
        if (auto* p = param (dragging, ids::freq)) p->endChangeGesture();
        if (auto* p = param (dragging, ids::gain)) p->endChangeGesture();
    }
    dragging = -1;
}

void EqDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = hitTestNode (e.position);
    if (h >= 0)
    {
        setParam (h, ids::on, 0.0f);
        return;
    }

    // Crear banda en la primera ranura libre
    for (int b = 0; b < kNumBands; ++b)
    {
        if (proc.isBandOn (b))
            continue;

        const double f = juce::jlimit (10.0, 30000.0, xToFreq (e.position.x));
        const BandType t = f < 35.0 ? BandType::LowCut : f > 15000.0 ? BandType::HighCut : BandType::Bell;
        setParam (b, ids::type, (float) (int) t);
        setParam (b, ids::freq, (float) f);
        setParam (b, ids::gain, t == BandType::Bell ? (float) juce::jlimit (-24.0, 24.0, yToDb (e.position.y)) : 0.0f);
        setParam (b, ids::q, 1.0f);
        setParam (b, ids::on, 1.0f);
        setSelectedBand (b);
        if (onBandSelected) onBandSelected (b);
        return;
    }
}

void EqDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    int b = hitTestNode (e.position);
    if (b < 0) b = proc.isBandOn (selected) ? selected : -1;
    if (b < 0) return;

    const float q = (float) proc.readBandSettings (b).q;
    const float factor = std::pow (1.25f, w.deltaY * (w.isReversed ? -1.0f : 1.0f) * 4.0f);
    setParam (b, ids::q, juce::jlimit (0.025f, 40.0f, q * factor));
}
