#pragma once

// ============================================================================
//  PresetBar: barra comun de todos los plugins de Hankins Studio.
//  [<][>] [ Preset actual  v ] [GUARDAR]   [?] [AUTO-GAIN] [DELTA] [BYPASS]  IN ▮ OUT ▮
// ============================================================================

#include "HSCommon.h"
#include "Theme.h"

namespace hs
{
namespace theme = heq::theme;

// Boton de skin: redondo, con media luna/sol, distinto del resto de botones
class SkinButton : public juce::Button
{
public:
    SkinButton() : juce::Button ("skin") { setTooltip (T ("Cambiar el aspecto: claro (crema) u oscuro. Se aplica a todos los plugins")); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const bool dark = theme::isDark();
        const auto gold = theme::bandColour (1);
        g.setColour (dark ? juce::Colour (0xff222b36) : juce::Colour (0xfffbf7ee));
        g.fillEllipse (r);
        g.setColour (gold.withAlpha (over ? 1.0f : 0.8f));
        g.drawEllipse (r, 1.6f);
        auto icon = r.reduced (r.getWidth() * 0.26f);
        if (dark)   // sol: volver a claro
        {
            g.setColour (gold); g.fillEllipse (icon.reduced (icon.getWidth() * 0.22f));
            for (int i = 0; i < 8; ++i)
            {
                const float a = i * juce::MathConstants<float>::twoPi / 8, rr = icon.getWidth() * 0.5f;
                g.drawLine (icon.getCentreX() + std::cos (a) * rr * 0.72f, icon.getCentreY() + std::sin (a) * rr * 0.72f,
                            icon.getCentreX() + std::cos (a) * rr, icon.getCentreY() + std::sin (a) * rr, 1.3f);
            }
        }
        else        // luna: pasar a oscuro
        {
            juce::Path moon; moon.addEllipse (icon);
            juce::Path cut; cut.addEllipse (icon.translated (icon.getWidth() * 0.36f, -icon.getHeight() * 0.2f));
            moon.setUsingNonZeroWinding (false); moon.addPath (cut);
            g.setColour (theme::navy); g.fillPath (moon);
        }
    }
};

// Botones de icono dibujado (la tipografia no tiene las flechas de deshacer)
class IconButton : public juce::Button
{
public:
    enum Kind { Undo, Redo, Copy };
    explicit IconButton (Kind k) : juce::Button ("icon"), kind (k) {}
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (down ? theme::bg().darker (0.15f) : theme::bg());
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        const auto col = theme::fg().withAlpha (isEnabled() ? (over ? 1.0f : 0.85f) : 0.3f);
        g.setColour (theme::fg().withAlpha (isEnabled() ? (over ? 0.8f : 0.5f) : 0.25f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        g.setColour (col);
        const auto c = r.getCentre(); const float u = juce::jmin (r.getWidth(), r.getHeight()) * 0.24f;
        if (kind == Copy)
        {
            g.drawRoundedRectangle (juce::Rectangle<float> (u * 1.5f, u * 1.7f).withCentre (c + juce::Point<float> (-u * 0.35f, -u * 0.35f)), 1.5f, 1.3f);
            g.fillRoundedRectangle (juce::Rectangle<float> (u * 1.5f, u * 1.7f).withCentre (c + juce::Point<float> (u * 0.4f, u * 0.4f)), 1.5f);
            return;
        }
        // flecha curva: un arco y su punta
        const float dir = kind == Undo ? -1.0f : 1.0f;
        juce::Path arc;
        arc.addCentredArc (c.x, c.y + u * 0.25f, u, u * 0.85f, 0.0f, -dir * 1.7f, dir * 1.2f, true);
        g.strokePath (arc, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const auto tip = arc.getPointAlongPath (0.0f);
        juce::Path head;
        head.addTriangle (tip.x - dir * u * 0.55f, tip.y - u * 0.05f, tip.x + dir * u * 0.15f, tip.y - u * 0.6f, tip.x + dir * u * 0.3f, tip.y + u * 0.35f);
        g.fillPath (head);
    }
private:
    Kind kind;
};

class PresetBar : public juce::Component, private juce::Timer
{
public:
    PresetBar (juce::AudioProcessorValueTreeState& s, PresetManager& pm, OutputStage& out, juce::Component& editorRoot)
        : state (s), presets (pm), stage (out), root (editorRoot)
    {
        for (auto* b : { &prevButton, &nextButton, &saveButton })
        {
            b->setColour (juce::TextButton::buttonColourId, theme::paper);
            b->setColour (juce::TextButton::textColourOffId, theme::fg());
            addAndMakeVisible (*b);
        }
        for (auto* b : { &undoButton, &redoButton, &copyButton }) addAndMakeVisible (*b);
        undoButton.setTooltip (T ("Deshacer el último cambio"));
        redoButton.setTooltip (T ("Rehacer"));
        copyButton.setTooltip (T ("Copiar el ajuste actual en la otra memoria (A o B)"));
        undoButton.onClick = [this] { presets.history.undo(); };
        redoButton.onClick = [this] { presets.history.redo(); };
        copyButton.onClick = [this] { presets.history.copyToOther(); };
        for (int i = 0; i < 2; ++i)
        {
            auto& b = abButtons[i];
            b.setButtonText (i == 0 ? "A" : "B");
            b.setClickingTogglesState (false);
            b.setColour (juce::ToggleButton::tickColourId, theme::navy);
            b.setTooltip (T ("Dos memorias para comparar ajustes: pulsa A o B para cambiar"));
            b.onClick = [this, i] { presets.history.switchTo (i); refreshHistory(); };
            addAndMakeVisible (b);
        }
        presets.history.onChange = [sp = juce::Component::SafePointer<PresetBar> (this)] { juce::MessageManager::callAsync ([sp] { if (sp) sp->refreshHistory(); }); };
        refreshHistory();
        prevButton.onClick = [this] { step (-1); };
        nextButton.onClick = [this] { step (+1); };
        saveButton.onClick = [this] { askSave(); };

        nameButton.setColour (juce::TextButton::buttonColourId, theme::fg());
        nameButton.setColour (juce::TextButton::textColourOffId, theme::paper);
        nameButton.onClick = [this] { showMenu(); };
        addAndMakeVisible (nameButton);

        // tema: el guardado para todos los plugins (salvo que HS_THEME lo fuerce)
        if (theme::themeMode().load() < 0) theme::themeMode() = globalSettings().getIntValue (theme::themePref().key, theme::themePref().fallback);
        seenTheme = theme::themeMode().load();
        skinButton.onClick = [this]
        {
            theme::themeMode() = theme::isDark() ? 0 : 1;
            globalSettings().setValue (theme::themePref().key, theme::themeMode().load());
            globalSettings().saveIfNeeded();
            applyTheme();
        };
        root.addAndMakeVisible (skinButton);

        liveButton.setColour (juce::ToggleButton::tickColourId, theme::bandColour (0));
        liveButton.setTooltip (T ("Directo: quita la latencia para grabar con el plugin puesto (sin lookahead ni fase lineal). Apágalo para mezclar"));
        liveAtt = std::make_unique<BA> (state, cid::live, liveButton);
        root.addChildComponent (liveButton);

        scaleButton.setColour (juce::TextButton::buttonColourId, theme::paper);
        scaleButton.setColour (juce::TextButton::textColourOffId, theme::navy);
        scaleButton.setTooltip (T ("Tamaño de la ventana (se recuerda para todos los plugins)"));
        scaleButton.onClick = [this]
        {
            juce::PopupMenu m;
            const float cur = (float) globalSettings().getDoubleValue ("escala", 1.0);
            for (int pct : { 75, 100, 125, 150, 175 }) m.addItem (pct, juce::String (pct) + " %", true, std::abs (cur * 100.0f - (float) pct) < 1.0f);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&scaleButton), [this] (int r)
            {
                if (r <= 0) return;
                globalSettings().setValue ("escala", r / 100.0); globalSettings().saveIfNeeded();
                applyScale();
            });
        };
        root.addAndMakeVisible (scaleButton);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PresetBar> (this)] { if (sp) sp->applyScale(); });
        root.addAndMakeVisible (helpButton);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PresetBar> (this)] { if (sp) sp->applyTheme(); });

        channelBox.addItemList ({ T ("Estéreo"), "Mid", "Side", T ("Izq."), "Der." }, 1);
        channelBox.setTooltip (T ("Qué parte de la señal se procesa: todo, solo el centro (Mid), solo los lados (Side), o un canal. El resto pasa intacto"));
        channelAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, cid::channel, channelBox);
        addAndMakeVisible (channelBox);
        qualityButton.setColour (juce::ToggleButton::tickColourId, theme::bandColour (3));
        qualityButton.setTooltip (T ("Alta calidad: más sobremuestreo en la saturación (menos aliasing, algo más de CPU). Apagado: modo Eco, para mezclar"));
        qualityAtt = std::make_unique<BA> (state, cid::quality, qualityButton);
        addChildComponent (qualityButton);

        phaseButton.setColour (juce::ToggleButton::tickColourId, theme::bandColour (6));
        phaseButton.setTooltip (T ("Invierte la polaridad de la señal procesada (sin clics)"));
        phaseAtt = std::make_unique<BA> (state, cid::phase, phaseButton);
        addAndMakeVisible (phaseButton);

        helpButton.setColour (juce::ToggleButton::tickColourId, theme::fg());
        root.addAndMakeVisible (helpButton);   // en la cabecera, junto al skin
        for (auto* t : { &autoGainButton, &deltaButton, &bypassButton })
        {
            t->setColour (juce::ToggleButton::tickColourId, theme::fg());
            addAndMakeVisible (*t);
        }
        bypassButton.setColour (juce::ToggleButton::tickColourId, theme::bandColour (0));
        deltaButton.setColour (juce::ToggleButton::tickColourId, theme::bandColour (1));

        autoGainAtt = std::make_unique<BA> (state, cid::autoGain, autoGainButton);
        deltaAtt    = std::make_unique<BA> (state, cid::delta, deltaButton);
        bypassAtt   = std::make_unique<BA> (state, cid::bypass, bypassButton);

        helpButton.setToggleState (globalSettings().getBoolValue ("tooltips", true), juce::dontSendNotification);
        helpButton.onClick = [this]
        {
            globalSettings().setValue ("tooltips", helpButton.getToggleState());
            globalSettings().saveIfNeeded();
            updateTooltips();
        };
        updateTooltips();

        prevButton.setTooltip (T ("Preset anterior"));
        nextButton.setTooltip (T ("Preset siguiente"));
        nameButton.setTooltip (T ("Abrir la lista de presets: Instrumento, Estilo, Tarea y Mis presets"));
        saveButton.setTooltip (T ("Guardar los ajustes actuales como preset propio"));
        helpButton.setTooltip (T ("Mostrar u ocultar estas ayudas"));
        autoGainButton.setTooltip (T ("Iguala el volumen de salida con el de entrada para comparar sin que el volumen engañe al oído"));
        deltaButton.setTooltip (T ("Escucha solo la diferencia: lo que el plugin añade o quita"));
        bypassButton.setTooltip (T ("Desactiva el procesado con un fundido sin clics (también desde el bypass del DAW)"));

        presets.onChange = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PresetBar> (this)] { if (sp) sp->refreshName(); }); };
        refreshName();
        startTimerHz (30);
    }

    ~PresetBar() override { stopTimer(); presets.onChange = nullptr; presets.history.onChange = nullptr; root.removeChildComponent (&skinButton); root.removeChildComponent (&helpButton); root.removeChildComponent (&liveButton); root.removeChildComponent (&scaleButton); }

    void refreshHistory()
    {
        undoButton.setEnabled (presets.history.canUndo());
        redoButton.setEnabled (presets.history.canRedo());
        for (int i = 0; i < 2; ++i) abButtons[i].setToggleState (presets.history.abSlot() == i, juce::dontSendNotification);
    }

    // Aplica el tema en uso a toda la ventana (colores del LookAndFeel y repintado)
    void applyTheme()
    {
        seenTheme = theme::themeMode().load();
        if (auto* lf = dynamic_cast<theme::LookAndFeel*> (&root.getLookAndFeel())) lf->applyTheme();
        root.sendLookAndFeelChange();
        root.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg2());
        g.setColour (theme::fg().withAlpha (0.35f));
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

        auto meter = [&] (juce::Rectangle<int> r, float level, const juce::String& label)
        {
            g.setColour (theme::fg().withAlpha (0.7f));
            g.setFont (theme::font (9.0f, 700, 0.15f));
            g.drawText (label, r.removeFromLeft (26), juce::Justification::centredLeft);
            auto bar = r.toFloat().reduced (0, 6);
            g.setColour (theme::fg().withAlpha (0.12f));
            g.fillRoundedRectangle (bar, 3.0f);
            const float db = juce::Decibels::gainToDecibels (level, -60.0f);
            const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            const auto col = db > -0.1f ? theme::bandColour (0) : db > -6.0f ? theme::bandColour (1) : theme::bandColour (3);
            g.setColour (col);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * frac), 3.0f);
            if (heldClip[label == "IN" ? 0 : 1])
            {
                g.setColour (theme::bandColour (0));
                g.fillEllipse (bar.getRight() + 3, bar.getCentreY() - 3, 6, 6);
            }
        };
        meter (inMeter, levelIn, "IN");
        meter (outMeter, levelOut, "OUT");
    }

    void setLiveVisible (bool v) { liveButton.setVisible (v); resized(); }
    // Para editores con la cabecera llena (Vuelo EQ): directo, tamano y ayuda van en otra fila
    void setSecondaryRowY (int y) { secondaryRowY = y; }
    int secondaryRowY = -1;
    void applyScale()
    {
        if (auto* ed = dynamic_cast<juce::AudioProcessorEditor*> (&root))
            {
                const float sc = (float) juce::jlimit (0.75, 1.75, globalSettings().getDoubleValue ("escala", 1.0));
                heq::theme::smallTextBoost() = sc < 0.99f ? 1.15f : 1.0f;
                ed->setScaleFactor (sc);
                ed->repaint();
            }
    }

    // Solo en los plugins donde la calidad cambia algo
    void setQualityVisible (bool v) { qualityButton.setVisible (v); resized(); }

    // Para medidores: oculta auto-ganancia y delta, que no tienen sentido
    void setProcessingButtonsVisible (bool v)
    {
        autoGainButton.setVisible (v);
        deltaButton.setVisible (v);
        phaseButton.setVisible (v);
        channelBox.setVisible (v);
        processingVisible = v;
        resized();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 5);
        prevButton.setBounds (r.removeFromLeft (28));
        r.removeFromLeft (4);
        nextButton.setBounds (r.removeFromLeft (28));
        r.removeFromLeft (8);
        undoButton.setBounds (r.removeFromLeft (30));
        r.removeFromLeft (3);
        redoButton.setBounds (r.removeFromLeft (30));
        r.removeFromLeft (8);
        const int meterW = getWidth() > 1150 ? 120 : getWidth() > 1060 ? 70 : 48;   // en ventanas estrechas, mas sitio para el nombre del preset
        outMeter = r.removeFromRight (meterW);
        r.removeFromRight (8);
        inMeter = r.removeFromRight (meterW);
        r.removeFromRight (14);
        bypassButton.setBounds (r.removeFromRight (86));
        r.removeFromRight (6);
        if (processingVisible)
        {
            deltaButton.setBounds (r.removeFromRight (72));
            r.removeFromRight (6);
            autoGainButton.setBounds (r.removeFromRight (118));
            r.removeFromRight (6);
            phaseButton.setBounds (r.removeFromRight (40));
            r.removeFromRight (6);
            if (qualityButton.isVisible()) { qualityButton.setBounds (r.removeFromRight (40)); r.removeFromRight (6); }
            channelBox.setBounds (r.removeFromRight (getWidth() > 1060 ? 86 : 78).reduced (0, 1));
            r.removeFromRight (6);
        }
        skinButton.setBounds (root.getWidth() - 50, 18, 34, 34);
        const int rowY = secondaryRowY >= 0 ? secondaryRowY : 22, right = secondaryRowY >= 0 ? root.getWidth() - 16 : root.getWidth() - 58;
        helpButton.setBounds (right - 36, rowY, 36, 26);
        scaleButton.setBounds (right - 36 - 46, rowY, 40, 26);
        liveButton.setBounds (right - 36 - 46 - 96, rowY, 88, 26);
        copyButton.setBounds (r.removeFromRight (34));
        r.removeFromRight (3);
        abButtons[1].setBounds (r.removeFromRight (28));
        r.removeFromRight (3);
        abButtons[0].setBounds (r.removeFromRight (28));
        r.removeFromRight (8);
        // ayudas y guardar suben a la cabecera, junto al boton de skin
        saveButton.setVisible (false);
        nameButton.setBounds (r.removeFromLeft (juce::jlimit (120, 320, r.getWidth())));
    }

private:
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    bool processingVisible = true;

    void timerCallback() override
    {
        if (theme::themeMode().load() != seenTheme) applyTheme();   // otra ventana ha cambiado el tema
        const float in = stage.peakIn.exchange (0.0f), out = stage.peakOut.exchange (0.0f);
        levelIn  = std::max (in,  levelIn * 0.85f);
        levelOut = std::max (out, levelOut * 0.85f);
        if (in >= 1.0f) heldClip[0] = true;
        if (out >= 1.0f) heldClip[1] = true;
        repaint (inMeter.getUnion (outMeter).expanded (10));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (inMeter.getUnion (outMeter).expanded (10).contains (e.getPosition()))
            heldClip[0] = heldClip[1] = false;   // clic en los medidores: borra el aviso de clip
    }

    void updateTooltips()
    {
        if (helpButton.getToggleState()) { if (tips == nullptr) tips = std::make_unique<juce::TooltipWindow> (&root, 600); }
        else tips.reset();
    }

    void refreshName()
    {
        nameButton.setButtonText (presets.getCurrentName() + "  v");
        nameButton.setTooltip (presets.getCurrentName() + "\n" + T ("Abrir la lista de presets: Instrumento, Estilo, Tarea y Mis presets"));   // el nombre completo, aunque no quepa
    }

    void step (int d)
    {
        const int n = presets.getNumPrograms();
        presets.loadProgram ((presets.getCurrentProgram() + d + n) % n);
    }

    void showMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, T ("En blanco"));
        menu.addSeparator();

        // seccion (modo) -> grupo -> subcategoria -> menu
        std::map<juce::String, std::map<juce::String, std::map<juce::String, juce::PopupMenu>>> tree;
        juce::StringArray sections;
        const auto& f = presets.getFactory();
        for (size_t i = 0; i < f.size(); ++i)
        {
            const auto group = f[i].category.upToFirstOccurrenceOf ("/", false, false);
            const auto sub   = f[i].category.fromFirstOccurrenceOf ("/", false, false);
            sections.addIfNotAlreadyThere (f[i].section);
            tree[f[i].section][group][sub].addItem ((int) i + 2, f[i].name, true, presets.getCurrentProgram() == (int) i + 1);
        }
        auto groupsMenu = [&] (const juce::String& section, juce::PopupMenu& into)
        {
            juce::StringArray order { "Instrumento", "Estilo", "Tarea" };
            for (auto& [g, subs] : tree[section]) order.addIfNotAlreadyThere (g);
            for (auto& group : order)
            {
                if (tree[section].count (group) == 0) continue;
                juce::PopupMenu gm;
                for (auto& [sub, m] : tree[section][group]) gm.addSubMenu (sub, m);
                into.addSubMenu (group, gm);
            }
        };
        if (sections.size() == 1 && sections[0].isEmpty())
            groupsMenu ({}, menu);
        else
            for (auto& sec : sections)
            {
                juce::PopupMenu sm;
                groupsMenu (sec, sm);
                menu.addSubMenu (sec.isEmpty() ? T ("General") : sec, sm);
            }

        juce::PopupMenu user;
        userFiles = presets.userPresets();
        for (int i = 0; i < userFiles.size(); ++i) user.addItem (10000 + i, userFiles[i].getFileNameWithoutExtension());
        if (userFiles.isEmpty()) user.addItem (-1, T ("(todavía no hay presets propios)"), false);
        user.addSeparator();
        user.addItem (9000, T ("Abrir la carpeta de presets"));
        menu.addSeparator();
        menu.addSubMenu (T ("Mis presets"), user);
        menu.addItem (9001, T ("Guardar como preset propio..."));

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&nameButton),
            [this] (int r)
            {
                if (r == 1) presets.loadProgram (0);
                else if (r >= 2 && r < 9000) presets.loadProgram (r - 1);
                else if (r == 9001) askSave();
                else if (r == 9000) { presets.userFolder().createDirectory(); presets.userFolder().revealToUser(); }
                else if (r >= 10000 && r - 10000 < userFiles.size()) presets.loadUser (userFiles[r - 10000]);
            });
    }

    void askSave()
    {
        auto* w = new juce::AlertWindow (T ("Guardar preset"), T ("Nombre del preset:"), juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", presets.getCurrentName() == T ("En blanco") ? juce::String() : presets.getCurrentName());
        w->addButton (T ("Guardar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
        {
            const auto name = w->getTextEditorContents ("name").trim();
            if (r == 1 && name.isNotEmpty()) presets.saveUser (name);
        }), true);
    }

    juce::AudioProcessorValueTreeState& state;
    PresetManager& presets;
    OutputStage& stage;
    juce::Component& root;

    juce::TextButton prevButton { "<" }, nextButton { ">" }, saveButton { T ("GUARDAR") }, nameButton;
    IconButton undoButton { IconButton::Undo }, redoButton { IconButton::Redo }, copyButton { IconButton::Copy };
    juce::ToggleButton abButtons[2];
    SkinButton skinButton;
    int seenTheme = 0;
    juce::ToggleButton liveButton { "DIRECTO" };
    juce::TextButton scaleButton { "%" };
    juce::ComboBox channelBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> channelAtt;
    juce::ToggleButton qualityButton { "HQ" };
    juce::ToggleButton phaseButton { juce::String::fromUTF8 ("\xc3\x98") },
                       helpButton { "?" }, autoGainButton { T ("AUTO-GANANCIA") }, deltaButton { "DELTA" }, bypassButton { "BYPASS" };
    std::unique_ptr<BA> autoGainAtt, deltaAtt, bypassAtt, phaseAtt, qualityAtt, liveAtt;
    std::unique_ptr<juce::TooltipWindow> tips;
    juce::Array<juce::File> userFiles;

    juce::Rectangle<int> inMeter, outMeter;
    float levelIn = 0.0f, levelOut = 0.0f;
    bool heldClip[2] { false, false };
};

} // namespace hs
