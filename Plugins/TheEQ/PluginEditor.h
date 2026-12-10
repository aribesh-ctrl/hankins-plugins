#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "EqDisplay.h"
#include "Theme.h"
#include "PresetBar.h"
#include "VintageEQ.h"

// Pestana circular de banda (estilo sello)
class BandTab : public juce::Component, public juce::SettableTooltipClient
{
public:
    BandTab (TheEQAudioProcessor& p, int b) : proc (p), band (b) {}
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick (band); }
    std::function<void (int)> onClick;
    bool selected = false;
private:
    TheEQAudioProcessor& proc;
    int band;
};

class TheEQAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TheEQAudioProcessorEditor (TheEQAudioProcessor&);
    ~TheEQAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void showMode (int mode);
    std::vector<juce::Component*> flightComponents();
    void selectBand (int b);
    void updateEnablement();

    static void setupKnob (juce::Slider&);
    void addLabel (juce::Label&, const juce::String&);

    TheEQAudioProcessor& proc;
    heq::theme::LookAndFeel lnf;

    EqDisplay display;
    std::unique_ptr<hs::PresetBar> presetBar;

    // Globales
    juce::ComboBox phaseBox, resBox, charBox;
    juce::Slider xoverKnob, outKnob;
    juce::ToggleButton analogQButton { heq::T ("Q ANALÓGICA") };
    juce::Label phaseLabel, resLabel, charLabel, xoverLabel, outLabel, latencyLabel;
    std::unique_ptr<ComboAttachment> phaseAtt, resAtt, charAtt;
    std::unique_ptr<SliderAttachment> xoverAtt, outAtt;
    std::unique_ptr<ButtonAttachment> analogQAtt;

    // Banda seleccionada
    juce::OwnedArray<BandTab> tabs;
    int currentBand = 0;
    juce::ToggleButton onButton { heq::T ("ACTIVA") }, dynButton { heq::T ("DINÁMICA") }, soloButton { heq::T ("SOLO") };
    juce::ComboBox typeBox, slopeBox, placeBox;
    juce::Slider freqKnob, gainKnob, qKnob, thrKnob, rangeKnob, ratioKnob, attKnob, relKnob;
    juce::Label typeLabel, slopeLabel, placeLabel, freqLabel, gainLabel, qLabel,
                thrLabel, rangeLabel, ratioLabel, attLabel, relLabel;

    std::unique_ptr<ButtonAttachment> onAtt, dynAtt;
    std::unique_ptr<ComboAttachment> typeAtt, slopeAtt, placeAtt;
    std::unique_ptr<SliderAttachment> freqAtt, gainAtt, qAtt, thrAtt, rangeAtt, ratioAtt, attAtt, relAtt;

    // Selector de modo (Vuelo / Pulso / Lancaster) y vista de los modos vintage
    juce::OwnedArray<juce::ToggleButton> modeTabs;
    std::unique_ptr<vintage::CurveView> vintageDisplay;
    std::unique_ptr<juce::Component> vintagePanel;
    int shownMode = -1;
    juce::Rectangle<int> modeRow;

    juce::Image logo;
    juce::Rectangle<int> headerArea, panelArea, filterGroup, dynGroup;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheEQAudioProcessorEditor)
};
