#include "PluginEditor.h"
#include "PulsoMode.h"
#include "LancasterMode.h"

using namespace heq;

// ============================================================================
void BandTab::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (3.0f);
    const auto col = theme::bandColour (band);
    const bool on = proc.isBandOn (band);

    if (selected)
    {
        g.setColour (theme::fg());
        g.drawEllipse (r.expanded (2.0f), 1.0f);
    }

    g.setColour (on ? col : theme::bg());
    g.fillEllipse (r.reduced (2.0f));
    g.setColour (on ? col.darker (0.35f) : theme::fg().withAlpha (0.45f));
    g.drawEllipse (r.reduced (2.0f), 1.2f);

    g.setColour (on ? (col.getPerceivedBrightness() > 0.6f ? theme::ink : theme::white) : theme::fg().withAlpha (0.7f));
    g.setFont (theme::font (12.0f, 700));
    g.drawText (juce::String (band + 1), r, juce::Justification::centred);
}

// ============================================================================
TheEQAudioProcessorEditor::TheEQAudioProcessorEditor (TheEQAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p)
{
    setLookAndFeel (&lnf);
    logo = theme::logoBadge (false);

    presetBar = std::make_unique<hs::PresetBar> (p.apvts, *p.presets, p.output, *this);
    presetBar->setQualityVisible (true);
    presetBar->setLiveVisible (true);
    addAndMakeVisible (*presetBar);

    addAndMakeVisible (display);
    display.onBandSelected = [this] (int b) { selectBand (b); };

    // --- Controles globales ---------------------------------------------------
    phaseBox.addItemList (phaseModeNames(), 1);
    resBox.addItemList (resolutionNames(), 1);
    charBox.addItemList (characterNames(), 1);
    for (auto* c : { &phaseBox, &resBox, &charBox }) addAndMakeVisible (*c);

    setupKnob (xoverKnob);
    setupKnob (outKnob);
    xoverKnob.setColour (juce::Slider::rotarySliderFillColourId, theme::neutral());
    outKnob.setColour (juce::Slider::rotarySliderFillColourId, theme::neutral());
    addAndMakeVisible (xoverKnob);
    addAndMakeVisible (outKnob);
    // Los mandos pequenos de la cabecera muestran su valor al tocarlos
    xoverKnob.setPopupDisplayEnabled (true, true, this);
    outKnob.setPopupDisplayEnabled (true, true, this);

    analogQButton.setColour (juce::ToggleButton::tickColourId, theme::fg());
    analogQButton.setTooltip (T ("Las campanas se estrechan al subir la ganancia, como en muchas consolas analógicas"));
    addAndMakeVisible (analogQButton);

    addLabel (phaseLabel, T ("FASE"));
    addLabel (resLabel, T ("RESOLUCIÓN"));
    addLabel (charLabel, T ("CARÁCTER"));
    addLabel (xoverLabel, T ("CRUCE"));
    addLabel (outLabel, T ("SALIDA"));
    addAndMakeVisible (latencyLabel);
    latencyLabel.setFont (theme::font (10.5f, 600, 0.05f));
    latencyLabel.setJustificationType (juce::Justification::centredRight);
    latencyLabel.setColour (juce::Label::textColourId, theme::fg().withAlpha (0.7f));

    auto& s = proc.apvts;
    phaseAtt   = std::make_unique<ComboAttachment>  (s, ids::phaseMode, phaseBox);
    resAtt     = std::make_unique<ComboAttachment>  (s, ids::resolution, resBox);
    charAtt    = std::make_unique<ComboAttachment>  (s, ids::character, charBox);
    xoverAtt   = std::make_unique<SliderAttachment> (s, ids::crossover, xoverKnob);
    outAtt     = std::make_unique<SliderAttachment> (s, ids::outputGain, outKnob);
    analogQAtt = std::make_unique<ButtonAttachment> (s, ids::analogQ, analogQButton);

    phaseBox.setTooltip (T ("Cero latencia: IIR. Fase lineal: FIR sin desfase (añade latencia). Mixta: graves en IIR, agudos en fase lineal"));
    xoverKnob.setTooltip (T ("Modo mixto: las bandas por debajo de esta frecuencia van en cero latencia"));

    // --- Banda ------------------------------------------------------------------
    for (int b = 0; b < kNumBands; ++b)
    {
        auto* t = tabs.add (new BandTab (proc, b));
        t->onClick = [this] (int band) { selectBand (band); };
        t->setTooltip (T ("Banda ") + juce::String (b + 1));
        addAndMakeVisible (t);
    }

    typeBox.addItemList (bandTypeNames(), 1);
    slopeBox.addItemList (slopeNames(), 1);
    placeBox.addItemList (placementNames(), 1);
    for (auto* c : { &typeBox, &slopeBox, &placeBox }) addAndMakeVisible (*c);
    addAndMakeVisible (onButton);
    addAndMakeVisible (dynButton);
    addAndMakeVisible (soloButton);
    soloButton.setTooltip (T ("Escucha solo la zona de esta banda (paso banda en su frecuencia y anchura). También: clic derecho mantenido sobre el nodo"));
    soloButton.onClick = [this] { proc.soloBand.store (soloButton.getToggleState() ? currentBand : -1); };

    for (auto* k : { &freqKnob, &gainKnob, &qKnob, &thrKnob, &rangeKnob, &ratioKnob, &attKnob, &relKnob })
    {
        setupKnob (*k);
        k->getProperties().set ("hsKnob", "carta");   // mandos de la banda: rosa de compas de la carta
        addAndMakeVisible (*k);
    }

    addLabel (typeLabel, T ("TIPO"));
    addLabel (placeLabel, T ("CANAL"));
    addLabel (slopeLabel, T ("PENDIENTE"));
    addLabel (freqLabel, T ("FRECUENCIA"));
    addLabel (gainLabel, T ("GANANCIA"));
    addLabel (qLabel, "Q");
    addLabel (thrLabel, T ("UMBRAL"));
    addLabel (rangeLabel, T ("RANGO"));
    addLabel (ratioLabel, T ("RATIO"));
    addLabel (attLabel, T ("ATAQUE"));
    addLabel (relLabel, T ("RELEASE"));
    for (auto* l : { &typeLabel, &placeLabel, &slopeLabel })
        l->setJustificationType (juce::Justification::centredLeft);

    rangeKnob.setTooltip (T ("Negativo: recorta cuando la señal supera el umbral. Positivo: realza"));

    selectBand (0);

    // --- Pestañas de modo ---------------------------------------------------------
    const char* modeTips[] = { "Paramétrica de 8 bandas con dinámica y fase lineal",
                               "EQ pasiva de válvulas (Pultec EQP-1A + MEQ-5)",
                               "EQ de consola británica (1073, 1084 y 1081)" };
    const auto names = eqModeNames();
    for (int m = 0; m < names.size(); ++m)
    {
        auto* b = modeTabs.add (new juce::ToggleButton (names[m].toUpperCase()));
        b->setRadioGroupId (4242);
        b->setClickingTogglesState (true);
        b->setColour (juce::ToggleButton::tickColourId, theme::fg());
        b->setTooltip (T (modeTips[m]));
        b->onClick = [this, m]
        {
            if (auto* prm = proc.apvts.getParameter (ids::eqMode))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) m));
                prm->endChangeGesture();
            }
            showMode (m);
        };
        addAndMakeVisible (b);
    }

    setResizable (true, true);
    setResizeLimits (980, 680, 1800, 1180);
    setSize (1060, 760);
    showMode (proc.getEqMode());
    startTimerHz (15);
}

TheEQAudioProcessorEditor::~TheEQAudioProcessorEditor()
{
    stopTimer();
    proc.soloBand.store (-1);   // al cerrar la ventana no queda ningun solo escondido
    proc.listenBand.store (-1);
    setLookAndFeel (nullptr);
}

void TheEQAudioProcessorEditor::setupKnob (juce::Slider& k)
{
    k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 16);
    k.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    k.setVelocityBasedMode (false);
    k.setMouseDragSensitivity (220);
}

void TheEQAudioProcessorEditor::addLabel (juce::Label& l, const juce::String& text)
{
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setFont (theme::font (10.0f, 700, 0.14f));
    l.setColour (juce::Label::textColourId, theme::fg().withAlpha (0.75f));
    l.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (l);
}

// ----------------------------------------------------------------------------
void TheEQAudioProcessorEditor::selectBand (int b)
{
    currentBand = juce::jlimit (0, kNumBands - 1, b);
    display.setSelectedBand (currentBand);
    for (int i = 0; i < tabs.size(); ++i)
    {
        tabs[i]->selected = (i == currentBand);
        tabs[i]->repaint();
    }

    // Primero se destruyen los enlaces anteriores
    onAtt.reset(); dynAtt.reset(); typeAtt.reset(); slopeAtt.reset(); placeAtt.reset();
    freqAtt.reset(); gainAtt.reset(); qAtt.reset(); thrAtt.reset(); rangeAtt.reset();
    ratioAtt.reset(); attAtt.reset(); relAtt.reset();

    auto& s = proc.apvts;
    auto id = [b = currentBand] (const char* n) { return ids::band (b, n); };
    onAtt    = std::make_unique<ButtonAttachment> (s, id (ids::on), onButton);
    dynAtt   = std::make_unique<ButtonAttachment> (s, id (ids::dynOn), dynButton);
    typeAtt  = std::make_unique<ComboAttachment>  (s, id (ids::type), typeBox);
    slopeAtt = std::make_unique<ComboAttachment>  (s, id (ids::slope), slopeBox);
    placeAtt = std::make_unique<ComboAttachment>  (s, id (ids::placement), placeBox);
    freqAtt  = std::make_unique<SliderAttachment> (s, id (ids::freq), freqKnob);
    gainAtt  = std::make_unique<SliderAttachment> (s, id (ids::gain), gainKnob);
    qAtt     = std::make_unique<SliderAttachment> (s, id (ids::q), qKnob);
    thrAtt   = std::make_unique<SliderAttachment> (s, id (ids::threshold), thrKnob);
    rangeAtt = std::make_unique<SliderAttachment> (s, id (ids::range), rangeKnob);
    ratioAtt = std::make_unique<SliderAttachment> (s, id (ids::ratio), ratioKnob);
    attAtt   = std::make_unique<SliderAttachment> (s, id (ids::attack), attKnob);
    relAtt   = std::make_unique<SliderAttachment> (s, id (ids::release), relKnob);

    // Color de la banda en mandos y botones
    const auto col = theme::bandColour (currentBand);
    for (auto* k : { &freqKnob, &gainKnob, &qKnob, &thrKnob, &rangeKnob, &ratioKnob, &attKnob, &relKnob })
    {
        k->setColour (juce::Slider::rotarySliderFillColourId, col);
        k->repaint();
    }
    onButton.setColour (juce::ToggleButton::tickColourId, col);
    soloButton.setColour (juce::ToggleButton::tickColourId, col);
    if (soloButton.getToggleState()) proc.soloBand.store (currentBand);   // el solo sigue a la banda elegida
    dynButton.setColour (juce::ToggleButton::tickColourId, col);

    updateEnablement();
    repaint();
}

void TheEQAudioProcessorEditor::updateEnablement()
{
    const auto t = (BandType) (int) proc.apvts.getRawParameterValue (ids::band (currentBand, ids::type))->load();
    const bool dynOn = proc.apvts.getRawParameterValue (ids::band (currentBand, ids::dynOn))->load() > 0.5f;
    const bool canDyn = typeSupportsDynamics (t);

    gainKnob.setEnabled (typeHasGain (t));
    slopeBox.setEnabled (typeUsesSlope (t));
    placeBox.setEnabled (proc.getTotalNumOutputChannels() > 1);
    dynButton.setEnabled (canDyn);
    for (auto* k : { &thrKnob, &rangeKnob, &ratioKnob, &attKnob, &relKnob })
        k->setEnabled (canDyn && dynOn);

    const auto mode = (PhaseMode) (int) proc.apvts.getRawParameterValue (ids::phaseMode)->load();
    resBox.setEnabled (mode != PhaseMode::ZeroLatency);
    xoverKnob.setEnabled (mode == PhaseMode::Mixed);
}

std::vector<juce::Component*> TheEQAudioProcessorEditor::flightComponents()
{
    std::vector<juce::Component*> v { &display, &phaseBox, &resBox, &charBox, &xoverKnob, &outKnob, &analogQButton,
                                      &phaseLabel, &resLabel, &charLabel, &xoverLabel, &outLabel, &latencyLabel,
                                      &onButton, &soloButton, &dynButton, &typeBox, &slopeBox, &placeBox,
                                      &freqKnob, &gainKnob, &qKnob, &thrKnob, &rangeKnob, &ratioKnob, &attKnob, &relKnob,
                                      &typeLabel, &slopeLabel, &placeLabel, &freqLabel, &gainLabel, &qLabel,
                                      &thrLabel, &rangeLabel, &ratioLabel, &attLabel, &relLabel };
    for (auto* t : tabs) v.push_back (t);
    return v;
}

void TheEQAudioProcessorEditor::showMode (int mode)
{
    mode = juce::jlimit (0, 2, mode);
    for (int m = 0; m < modeTabs.size(); ++m)
        modeTabs[m]->setToggleState (m == mode, juce::dontSendNotification);
    if (mode == shownMode)
        return;
    shownMode = mode;

    vintageDisplay.reset();
    vintagePanel.reset();
    for (auto* c : flightComponents()) c->setVisible (mode == 0);

    auto& s = proc.apvts;
    if (mode == 1)
    {
        vintageDisplay = std::make_unique<vintage::CurveView> ([&s] { return vintage::pulso::design (s, 48000.0); }, vintage::pulso::parts());
        vintagePanel = std::make_unique<vintage::pulso::Panel> (s);
    }
    else if (mode == 2)
    {
        vintageDisplay = std::make_unique<vintage::CurveView> ([&s] { return vintage::lancaster::design (s, 48000.0); }, vintage::lancaster::parts());
        vintagePanel = std::make_unique<vintage::lancaster::Panel> (s);
    }
    if (vintagePanel != nullptr)
    {
        vintageDisplay->setAnalyzers (&proc.analyzerPre, &proc.analyzerPost, [this] { return proc.getSampleRateSafe(); });
        addAndMakeVisible (*vintageDisplay);
        addAndMakeVisible (*vintagePanel);
        vintagePanel->sendLookAndFeelChange();
    }
    resized();
    repaint();
}

void TheEQAudioProcessorEditor::timerCallback()
{
    if (proc.getEqMode() != shownMode)
        showMode (proc.getEqMode());
    if (shownMode != 0)
        return;

    updateEnablement();
    for (auto* t : tabs) t->repaint();

    const double fs = proc.getSampleRateSafe();
    const int lat = proc.getReportedLatency();
    latencyLabel.setText (T ("LATENCIA ") + heq::theme::num (1000.0 * lat / fs, 1) + " ms", juce::dontSendNotification);
}

// ----------------------------------------------------------------------------
void TheEQAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg());

    // --- Cabecera: sello + nombre --------------------------------------------
    {
        auto h = headerArea;
        const int logoSize = h.getHeight() - 14;
        auto logoRect = juce::Rectangle<int> (16, h.getY() + 7, logoSize, logoSize);
        if (theme::isDark()) { g.setColour (theme::fg()); g.drawImage (logo, logoRect.toFloat(), juce::RectanglePlacement::centred, true); }
        else g.drawImage (logo, logoRect.toFloat(), juce::RectanglePlacement::centred);

        const int tx = logoRect.getRight() + 14;
        g.setColour (theme::fg());
        g.setFont (theme::font (28.0f, 700, 0.16f));
        g.drawText ("VUELO EQ", tx, h.getY() + 10, 220, 32, juce::Justification::bottomLeft);

        g.setFont (theme::font (9.5f, 600, 0.32f));
        g.setColour (theme::fg().withAlpha (0.8f));
        g.drawText ("BY ALEX HANKINS", tx + 2, h.getY() + 44, 220, 14, juce::Justification::centredLeft);

        // Doble filete inferior (eco del doble aro del sello)
        g.setColour (theme::fg());
        g.fillRect (0, h.getBottom() - 3, getWidth(), 2);
        g.setColour (theme::fg().withAlpha (0.5f));
        g.fillRect (0, h.getBottom() - 6, getWidth(), 1);
    }

    // --- Fila de modos -----------------------------------------------------------
    {
        g.setColour (theme::fg().withAlpha (0.75f));
        g.setFont (theme::font (10.0f, 700, 0.28f));
        g.drawText (T ("MODO"), modeRow.withWidth (70).withTrimmedLeft (16), juce::Justification::centredLeft);
        if (shownMode > 0)
        {
            g.setFont (theme::font (10.5f, 600, 0.12f));
            g.drawText (shownMode == 1 ? T ("Pasiva de válvulas · Pultec EQP-1A + MEQ-5")
                                       : T ("Consola británica · 1073 / 1084 / 1081"),
                        modeRow.reduced (16, 0).withTrimmedRight (200), juce::Justification::centredRight);
        }
    }

    // --- Panel inferior ----------------------------------------------------------
    {
        if (shownMode == 1) theme::paintMachinePanel (g, panelArea.withTrimmedTop (5), theme::Machine::Pultec);
        if (shownMode == 2) theme::paintMachinePanel (g, panelArea.withTrimmedTop (5), theme::Machine::Neve);
        g.setColour (theme::fg());
        g.fillRect (0, panelArea.getY(), getWidth(), 2);
        g.setColour (theme::fg().withAlpha (0.5f));
        g.fillRect (0, panelArea.getY() + 4, getWidth(), 1);
    }
    if (shownMode == 0)
    {

        auto groupTitle = [&] (juce::Rectangle<int> r, const juce::String& title)
        {
            g.setColour (theme::fg().withAlpha (0.18f));
            g.drawRoundedRectangle (r.toFloat(), 10.0f, 1.0f);
            g.setFont (theme::font (10.0f, 700, 0.28f));
            const int tw = juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title)) + 30;
            auto tr = juce::Rectangle<int> (r.getX() + 16, r.getY() - 8, tw, 16);
            g.setColour (theme::bg());
            g.fillRect (tr);
            g.setColour (theme::fg());
            g.fillPath (theme::star ({ (float) tr.getX() + 7.0f, (float) tr.getCentreY() }, 4.5f));
            g.drawText (title, tr.withTrimmedLeft (16), juce::Justification::centredLeft);
        };

        groupTitle (filterGroup, T ("FILTRO"));
        groupTitle (dynGroup, T ("DINÁMICA"));

        // Banda actual
        g.setColour (theme::fg());
        g.setFont (theme::font (11.0f, 700, 0.25f));
        auto t0 = tabs.getFirst()->getBounds();
        g.drawText (T ("BANDA"), juce::Rectangle<int> (16, t0.getY(), 70, t0.getHeight()), juce::Justification::centredLeft);

    }

    // Pie con la firma del estudio
    g.setFont (theme::font (9.0f, 600, 0.3f));
    g.setColour (theme::fg().withAlpha (0.55f));
    auto foot = juce::Rectangle<int> (getWidth() - 300, getHeight() - 20, 284, 14);
    g.drawText (T ("HANKINS STUDIO  ·  SINCE 2012"), foot, juce::Justification::centredRight);
    const float sw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), T ("HANKINS STUDIO  ·  SINCE 2012"));
    g.fillPath (theme::star ({ (float) foot.getRight() - sw - 12.0f, (float) foot.getCentreY() }, 4.5f));
}

void TheEQAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    headerArea = area.removeFromTop (70);
    modeRow = area.removeFromTop (36);
    {
        auto r = modeRow.reduced (16, 5).withTrimmedLeft (54);
        for (auto* b : modeTabs) { b->setBounds (r.removeFromLeft (122)); r.removeFromLeft (8); }
    }
    presetBar->setSecondaryRowY (modeRow.getY() + 5);
    presetBar->setBounds (area.removeFromTop (40));
    panelArea = area.removeFromBottom (shownMode > 0 ? 290 : 210);
    display.setBounds (area.reduced (0, 0));
    if (vintageDisplay != nullptr) vintageDisplay->setBounds (area);
    if (vintagePanel != nullptr) vintagePanel->setBounds (panelArea.reduced (14, 0).withTrimmedTop (12).withTrimmedBottom (26));

    // --- Cabecera (derecha) -------------------------------------------------------
    {
        auto h = headerArea.reduced (16, 0).withTrimmedBottom (8);
        auto placeCombo = [&] (juce::Component& c, juce::Label& l, int w)
        {
            auto col = h.removeFromRight (w);
            h.removeFromRight (12);
            l.setBounds (col.getX(), col.getY() + 8, col.getWidth(), 14);
            c.setBounds (col.getX(), col.getY() + 26, col.getWidth(), 26);
        };
        auto placeKnob = [&] (juce::Slider& k, juce::Label& l)
        {
            auto col = h.removeFromRight (64);
            h.removeFromRight (8);
            l.setBounds (col.getX() - 8, col.getY() + 8, col.getWidth() + 16, 14);
            k.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            k.setBounds (col.getX() + 16, col.getY() + 22, 32, 32);
        };
        h.removeFromRight (44);   // boton de skin (directo, tamano y ayuda van en la fila de modos)
        placeKnob (outKnob, outLabel);
        analogQButton.setBounds (h.removeFromRight (112).withTrimmedTop (26).withHeight (26));
        h.removeFromRight (12);
        placeCombo (charBox, charLabel, 110);
        placeKnob (xoverKnob, xoverLabel);
        placeCombo (resBox, resLabel, 100);
        placeCombo (phaseBox, phaseLabel, 130);
        latencyLabel.setBounds (h.removeFromRight (130).withTrimmedTop (26).withHeight (26));
    }

    // --- Panel inferior -------------------------------------------------------------
    {
        auto p = panelArea.reduced (16, 0).withTrimmedTop (14).withTrimmedBottom (24);

        auto tabsRow = p.removeFromTop (34);
        tabsRow.removeFromLeft (70);
        for (auto* t : tabs)
        {
            t->setBounds (tabsRow.removeFromLeft (34));
            tabsRow.removeFromLeft (6);
        }
        tabsRow.removeFromLeft (18);
        onButton.setBounds (tabsRow.removeFromLeft (100).withSizeKeepingCentre (100, 26));
        tabsRow.removeFromLeft (6);
        soloButton.setBounds (tabsRow.removeFromLeft (80).withSizeKeepingCentre (80, 26));
        p.removeFromTop (14);

        const int knobW = 76;
        filterGroup = p.removeFromLeft (190 + 3 * knobW + 24);
        p.removeFromLeft (16);
        dynGroup = p.removeFromLeft (juce::jmin (p.getWidth(), 120 + 5 * knobW + 24));

        auto f = filterGroup.reduced (12, 12);
        auto left = f.removeFromLeft (190);
        auto row = [&] (juce::Component& c, juce::Label* l)
        {
            auto r = left.removeFromTop (26);
            left.removeFromTop (4);
            if (l != nullptr) l->setBounds (r.removeFromLeft (74));
            c.setBounds (r);
        };
        left.removeFromTop (4);
        row (typeBox, &typeLabel);
        row (placeBox, &placeLabel);
        row (slopeBox, &slopeLabel);

        auto knob = [&] (juce::Rectangle<int>& from, juce::Slider& k, juce::Label& l)
        {
            auto col = from.removeFromLeft (knobW);
            l.setBounds (col.removeFromTop (14));
            k.setBounds (col.withSizeKeepingCentre (knobW, juce::jmin (col.getHeight(), 86)));
        };
        f.removeFromLeft (12);
        knob (f, freqKnob, freqLabel);
        knob (f, gainKnob, gainLabel);
        knob (f, qKnob, qLabel);

        auto d = dynGroup.reduced (12, 12);
        auto dl = d.removeFromLeft (110);
        dl.removeFromTop (4);
        dynButton.setBounds (dl.removeFromTop (26).withWidth (110));
        d.removeFromLeft (10);
        knob (d, thrKnob, thrLabel);
        knob (d, rangeKnob, rangeLabel);
        knob (d, ratioKnob, ratioLabel);
        knob (d, attKnob, attLabel);
        knob (d, relKnob, relLabel);
    }
}
