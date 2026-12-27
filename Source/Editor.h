#pragma once
#include "Processor.h"

namespace led
{
class LedScreen : public juce::Component                   // the panel, LED by LED
{
public:
    void show (const Frame& f) { if (! (f == frame)) { frame = f; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    Frame frame, drawn;
    juce::Image picture;                                   // only the LEDs that changed are drawn again
    std::vector<int> dot;                                  // shape of one LED, 0 to 32
    int cell = 0;
};

class Look : public juce::LookAndFeel_V4                   // one shape for every control
{
public:
    Look();
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (19.0f); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (19.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::FontOptions (18.0f, juce::Font::bold); }
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
};

class Gear : public juce::Button
{
public:
    Gear() : juce::Button ("Settings") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool, bool) override;
};

class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override { arrange(); }
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragEnter (const juce::StringArray&, int, int) override { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    enum class Bar { controls, choosePanel, files, listening, ready, failed, savePreset, deleteAi, deleted };
    void open (Bar);                                       // one of the last three, or controls
    juce::PopupMenu presetMenu();

private:
    using State = juce::AudioProcessorValueTreeState;
    template <typename Body> struct Cell { juce::Label title; Body body; };   // a small label above a control
    struct Choice : Cell<juce::ComboBox> { std::unique_ptr<State::ComboBoxAttachment> link; };
    struct Knob : Cell<juce::Slider> { std::unique_ptr<State::SliderAttachment> link; };
    struct Push : Cell<juce::TextButton> { std::unique_ptr<State::ButtonAttachment> link; };
    using Field = Cell<juce::TextEditor>;
    struct Item { juce::Label* title; juce::Component* body; int width; bool operator== (const Item&) const = default; };
    using Row = std::vector<Item>;

    void timerCallback() override;
    void label (juce::Label&, const juce::String&);
    void setup (Choice&, const char* id, const juce::String& title, const juce::StringArray& items);
    void setup (Knob&, const char* id, const juce::String& title, const juce::String& unit);
    void setup (Push&, const juce::String& title, const juce::String& text, std::function<void()> click);
    void setup (Push&, const char* id, const juce::String& title, const juce::String& text);
    void setup (Field&, const juce::String& title, int length);
    int choiceOf (const char* id) const { return (int) p.params.getRawParameterValue (id)->load(); }
    void choose (const char* id, int index);
    bool isSplit() const { return choiceOf ("split") == 1; }
    bool shows (View) const;
    void refreshLanguage();
    void refreshViews();
    void refreshTargets (bool force = false);
    void refreshStatus();
    void refreshBar();
    std::vector<Row> wantedRows();
    void learnMenu();
    void presetChosen (int id);
    void sharePreset (bool save);
    void openFiles (bool folder);
    void linkAi (bool codex);
    void linkAi (bool codex, const juce::File& bridge);
    void refreshAi();
    void arrange();

    Processor& p;
    Look look;
    LedScreen screen;
    Gear gear;
    juce::Label status, hint, version, author;
    juce::TextButton connect, preset;
    Choice viewA, viewB, genre, speed, textColour, textMove, lufs, forecast, sign, vuRef, tint, motion, language, found;
    Knob bright, gain, textSpeed;
    Push split, learn, turned, resetNumbers, timerGo, timerReset, countGo, countReset, clip, airAuto, dark, forget, disconnect, cityGo, coffee, aiOn, printerGo, stay, aiAlert, claudeLink, codexLink, ok, add, cancel;
    Field text, countText, name, city, printerIp, presetName, aiName;
    juce::HyperlinkButton source { "Open-Meteo.com", juce::URL ("https://open-meteo.com/") };   // their licence asks for it
    Cell<juce::Label> note, phaseAll, phaseLow, peaks;
    std::vector<Row> rows;
    std::vector<std::function<void()>> words;              // writes every fixed text again in the chosen language
    std::vector<PanelLink::Device> listed;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String suggested, complaint;
    Bar bar = Bar::controls, own = Bar::controls;
    juce::StringArray menuNames;                           // presets by menu id, from 1
    std::vector<Preset> gone;                              // for Undo
    double goneUntil = 0;
    int listedViews = -1, shownLanguage = 0;
    bool dragging = false, claudeLinked = false, codexLinked = false;
};
} // namespace led
