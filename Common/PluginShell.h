#pragma once

// ============================================================================
//  Esqueleto comun de los plugins: procesador con presets, estado, bypass,
//  auto-ganancia, delta, latencia variable, y editor con cabecera, barra de
//  presets, pantalla y panel de mandos.
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>
#include "BrandUI.h"
#include "HSCommon.h"
#include "PresetBar.h"

namespace hs
{
class PluginBase : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    PluginBase (juce::AudioProcessorValueTreeState::ParameterLayout layout, const juce::String& stateName,
                std::vector<Preset> factory, const juce::String& presetFolder)
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, juce::Identifier (stateName), std::move (layout))
    {
        presets = std::make_unique<PresetManager> (*this, std::move (factory), presetFolder);
        presets->onLoaded = [this] { resetPending = true; };
    }

    ~PluginBase() override { cancelPendingUpdate(); }

    float v (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    int iv (const juce::String& id) const { return juce::roundToInt (v (id)); }
    bool bv (const juce::String& id) const { return v (id) > 0.5f; }

    // --- Para las clases hijas ---
    virtual void prepare (double sampleRate, int maxBlock, int numChannels) = 0;
    virtual void processInner (juce::AudioBuffer<float>& buffer, int numChannels) = 0;
    virtual int currentLatency() const { return 0; }
    virtual void resetState() {}
    // Mandos que cambian el camino de la senal: se cambian con un fundido (ver OutputStage)
    virtual void requestStructure() {}
    virtual bool supportsQuality() const { return false; }   // muestra el selector de calidad
    virtual bool supportsLive() const { return false; }      // muestra el boton DIRECTO (quitar la latencia para grabar)

    void prepareToPlay (double sr, int bs) override
    {
        fs = sr;
        const int nCh = juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels()));
        prepare (sr, juce::jmax (bs, 512), nCh);
        output.prepare (sr, juce::jmax (bs, 512), nCh);
        requestStructure();
        output.snapStructure();
        reported = currentLatency();
        setLatencySamples (reported.load());
    }

    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto& o = l.getMainOutputChannelSet();
        return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && l.getMainInputChannelSet() == o;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int nCh = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
        for (int c = nCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());
        if (nCh == 0) return;
        if (resetPending.exchange (false)) resetState();
        requestStructure();   // primero: la latencia depende de los modos en uso
        const int lat = currentLatency();
        if (lat != reported.load()) { reported = lat; triggerAsyncUpdate(); }
        output.setLatency (lat);
        output.process (buffer, nCh, bv (cid::bypass), bv (cid::autoGain), bv (cid::delta),
                        [&] (juce::AudioBuffer<float>& b) { processInner (b, nCh); }, bv (cid::phase), iv (cid::channel));
    }

    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return presets->getNumPrograms(); }
    int getCurrentProgram() override { return presets->getCurrentProgram(); }
    void setCurrentProgram (int i) override { if (i != presets->getCurrentProgram()) presets->loadProgram (i); }
    const juce::String getProgramName (int i) override { return presets->getProgramName (i); }
    void changeProgramName (int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (cid::bypass); }

    void getStateInformation (juce::MemoryBlock& d) override { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size))
            if (x->hasTagName (apvts.state.getType())) hs::replaceStateExact (apvts, juce::ValueTree::fromXml (*x));
        resetPending = true;
    }

    juce::AudioProcessorValueTreeState apvts;
    OutputStage output;
    std::unique_ptr<PresetManager> presets;
    double fs = 48000.0;

private:
    void handleAsyncUpdate() override { setLatencySamples (reported.load()); }
    std::atomic<int> reported { 0 };
    std::atomic<bool> resetPending { false };
};

// Anillo sin bloqueos para mandar datos del audio a la pantalla
template <typename T, int N>
struct ScopeRing
{
    std::array<T, N> data {};
    std::atomic<int> write { 0 };
    void push (const T& x)
    {
        const int w = write.load (std::memory_order_relaxed);
        data[(size_t) w] = x;
        write.store ((w + 1) % N, std::memory_order_release);
    }
    const T& ago (int i) const { const int w = write.load (std::memory_order_acquire); return data[(size_t) ((w - 1 - i + 2 * N) % N)]; }
};

// Editor comun
class ShellEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    ShellEditor (PluginBase& p, const juce::String& titleUpper, std::function<juce::String()> subtitleFn,
                 std::unique_ptr<juce::Component> displayComp, std::unique_ptr<juce::Component> panelComp,
                 int w, int h, int panelHeight, bool processingButtons = true)
        : AudioProcessorEditor (&p), proc (p), title (titleUpper), subtitle (std::move (subtitleFn)),
          display (std::move (displayComp)), panel (std::move (panelComp)), panelH (panelHeight)
    {
        setLookAndFeel (&lnf);
        presetBar = std::make_unique<PresetBar> (p.apvts, *p.presets, p.output, *this);
        presetBar->setProcessingButtonsVisible (processingButtons);
        presetBar->setQualityVisible (p.supportsQuality());
        presetBar->setLiveVisible (p.supportsLive());
        addAndMakeVisible (*presetBar);
        addAndMakeVisible (*display);
        addAndMakeVisible (*panel);
        setResizable (true, true);
        setResizeLimits (w - 100, h - 60, w + 700, h + 420);
        setSize (w, h);
        sendLookAndFeelChange();
        startTimerHz (4);
    }
    ~ShellEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (heq::theme::bg());
        hb::ui::paintHeader (g, header, title);
        g.setColour (heq::theme::fg().withAlpha (0.7f));
        g.setFont (heq::theme::font (10.5f, 600, 0.1f));
        if (subtitle) g.drawText (subtitle(), header.reduced (20, 0).withTrimmedRight (250).withTrimmedBottom (8), juce::Justification::centredRight);
        g.setColour (heq::theme::fg());
        g.fillRect (0, panelArea.getY(), getWidth(), 2);
        g.setColour (heq::theme::fg().withAlpha (0.5f));
        g.fillRect (0, panelArea.getY() + 4, getWidth(), 1);
        hb::ui::paintFooter (g, getLocalBounds());
    }

    void resized() override
    {
        auto a = getLocalBounds();
        header = a.removeFromTop (70);
        presetBar->setBounds (a.removeFromTop (40));
        panelArea = a.removeFromBottom (panelH);
        display->setBounds (a);
        panel->setBounds (panelArea.reduced (14, 0).withTrimmedTop (12).withTrimmedBottom (26));
    }

private:
    void timerCallback() override { repaint (header); }

    PluginBase& proc;
    juce::String title;
    std::function<juce::String()> subtitle;
    heq::theme::LookAndFeel lnf;
    std::unique_ptr<PresetBar> presetBar;
    std::unique_ptr<juce::Component> display, panel;
    int panelH;
    juce::Rectangle<int> header, panelArea;
};

// Fondo azul de las pantallas con el avion de marca de agua
inline void paintDarkBackground (juce::Graphics& g, juce::Rectangle<float> r, const juce::Image& plane, float planeX = 0.4f)
{
    juce::ColourGradient bg (heq::theme::displayTop(), 0, 0, heq::theme::displayBottom(), 0, r.getHeight(), false);
    g.setGradientFill (bg);
    g.fillRect (r);
    if (plane.isValid())
    {
        const float s = r.getHeight() * 0.8f;
        g.setOpacity (heq::theme::kSceneOpacity);
        g.drawImage (plane, juce::Rectangle<float> (s * 1.4f, s).withCentre ({ r.getWidth() * planeX, r.getCentreY() }), juce::RectanglePlacement::centred);
        g.setOpacity (1.0f);
    }
}
} // namespace hs
