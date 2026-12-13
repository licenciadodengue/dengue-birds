#pragma once
#include "DengueUpdates.h"

#include "BirdsProcessor.h"
#include "BirdScene.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <memory>

class BirdFader final : public juce::Slider {
public:
    void configure(const char* id, juce::Colour colour);
    void setCopy(const juce::String& name, const juce::String& help, bool isRtl, const juce::String& compact);
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void advance(double now);
    void settle();

private:
    void startedDragging() override;
    void stoppedDragging() override;
    void valueChanged() override;
    void flutter();
    void fitCaption();
    juce::String caption, compactCaption;
    juce::TextLayout captionLayout;
    bool captionFits = false;
    bool rtl = false;
    juce::Colour plumage;
    double lastMotion = -1000.0;
    float wing = 0.f;
    bool held = false, hovering = false;
};

class BirdsEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    using KeyState = bool (*)(int);
    explicit BirdsEditor(BirdsProcessor&, KeyState = juce::KeyPress::isKeyCurrentlyDown,
                         const dengueUpdates::Location& = dengueUpdates::Location::installed("birds"));
    ~BirdsEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class Look final : public juce::LookAndFeel_V4 {
    public:
        juce::Slider::SliderLayout getSliderLayout(juce::Slider&) override;
        void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
        void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
        juce::Font getPopupMenuFont() override;
        juce::PopupMenu::Options getOptionsForComboBoxPopupMenu(juce::ComboBox&, juce::Label&) override;
        void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool, bool,
                               const juce::String&, const juce::String&, const juce::Drawable*, const juce::Colour*) override;
        bool rtl = false;
    };

    class ProductTitle final : public juce::Component {
    public:
        void paint(juce::Graphics&) override;
    };

    class ScenePad final : public juce::Component, public juce::SettableTooltipClient {
    public:
        ScenePad(BirdsProcessor&, KeyState);
        ~ScenePad() override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        bool keyPressed(const juce::KeyPress&) override;
        bool keyStateChanged(bool) override;
        void focusLost(FocusChangeType) override;
        void focusGained(FocusChangeType) override;
        void visibilityChanged() override;
        void paint(juce::Graphics&) override;
        void release();
        void syncTone();
        void setCopy(int languageIndex);

    private:
        juce::Rectangle<float> field() const;
        void begin();
        void playAt(juce::Point<float>);
        void updatePitch();
        BirdsProcessor& instrument;
        KeyState keyIsDown;
        int note = 60, soundingNote = -1;
        float timbre = .5f;
        bool playing = false, fromKeyboard = false, rtl = false;
        juce::String panelTitle, noteAxis, toneAxis;
    };

    class MidiKeys final : public juce::MidiKeyboardComponent, public juce::SettableTooltipClient {
    public:
        using juce::MidiKeyboardComponent::MidiKeyboardComponent;
    };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    void applyLanguage(int index);
    void timerCallback() override;
    void refreshSpecies();

    BirdsProcessor& instrument;
    Look look;
    dengueUpdates::Panel updates;
    BirdScene scene;
    ScenePad pad;
    std::array<juce::ImageComponent, 2> brandMarks;
    ProductTitle productTitle;
    juce::ComboBox species, languageSelector;
    juce::Label speciesLabel, languageLabel, scientific;
    juce::TextButton audition;
    MidiKeys keyboard;
    std::array<BirdFader, 13> sliders;
    std::array<std::unique_ptr<SliderAttachment>, 13> sliderAttachments;
    std::unique_ptr<juce::ParameterAttachment> speciesAttachment;
    int localeIndex = -1;
    std::array<juce::String, 4> sectionNames;
    juce::TooltipWindow tooltips {this, 650};
    juce::StringArray names;
    int displayedSpecies = -2;
    bool auditionHeld = false;
    juce::Rectangle<int> rack;
    std::array<juce::Rectangle<int>, 4> sections;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BirdsEditor)
};
