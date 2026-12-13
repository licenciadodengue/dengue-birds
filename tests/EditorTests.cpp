#include "BirdsEditor.h"
#include "BirdsLanguages.h"
#include "BirdNames.h"
#include "SceneVoiceTests.h"
#include <iostream>
#include <stdexcept>

namespace {
void expect(bool value, const char* failure) {
    if (!value)
        throw std::runtime_error(failure);
}

template <typename T>
T& childOfType(juce::Component& parent) {
    for (auto* child : parent.getChildren())
        if (auto* typed = dynamic_cast<T*>(child))
            return *typed;
    throw std::runtime_error("Expected control is missing");
}

template <typename T>
T& control(juce::Component& parent, const juce::String& id) {
    if (auto* item = dynamic_cast<T*>(parent.findChildWithID(id)))
        return *item;
    throw std::runtime_error("Missing or wrong type of control: " + id.toStdString());
}

void saveEditor(juce::AudioProcessorEditor& editor, const juce::File& file) {
    auto rendered = editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f);
    expect(rendered.getWidth() == editor.getWidth() && rendered.getHeight() == editor.getHeight(),
           "Snapshot size mismatch");
    juce::FileOutputStream output(file);
    expect(output.openedOk() && output.setPosition(0), "Cannot write editor snapshot");
    expect(output.truncate().wasOk(), "Cannot replace previous snapshot");
    juce::PNGImageFormat png;
    expect(png.writeImageToStream(rendered, output), "PNG encoder failed");
}

// Mimic a drag outside the view; note, parameter and pointer capture must settle on release.
juce::MouseEvent pointerEvent(juce::Component& pad, juce::Point<float> point, bool dragged,
                              int button = juce::ModifierKeys::leftButtonModifier) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(), point,
            juce::ModifierKeys(button), 0.9f, 0, 0, 0, 0,
            &pad, &pad, now, {0, 0}, now, 1, dragged};
}

struct GestureLog final : juce::AudioProcessorParameter::Listener {
    int starts = 0, ends = 0;
    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int, bool starting) override {
        if (starting) ++starts;
        else ++ends;
    }
};

struct CancelOnGesture final : juce::AudioProcessorParameter::Listener {
    explicit CancelOnGesture(juce::Component& component) : pad(component) {}
    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int, bool starting) override {
        if (starting) pad.focusLost(juce::Component::focusChangedDirectly);
    }
    juce::Component& pad;
};

int differentPixels(juce::Image a, juce::Image b) {
    int count = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt(x, y) != b.getPixelAt(x, y)) ++count;
    return count;
}

void checkHeaderImages(juce::Component& editor) {
    auto& studio = control<juce::ImageComponent>(editor, "brand-studio");
    auto& artist = control<juce::ImageComponent>(editor, "brand-licenciado");
    auto& title = control<juce::Component>(editor, "product-title");
    const auto assets = juce::File::getCurrentWorkingDirectory().getChildFile("assets/brand");
    auto reference = [&](const char* file) {
        auto image = juce::ImageFileFormat::loadFrom(assets.getChildFile(file));
        expect(image.isValid(), "Missing source brand image");
        return image;
    };
    auto originalStudio = reference("studio.png");
    auto originalArtist = reference("brand.png");
    auto canonical = [](juce::Image image) {
        return image.rescaled(48, 48, juce::Graphics::highResamplingQuality);
    };
    expect(differentPixels(canonical(originalStudio), canonical(originalArtist)) > 150,
           "The two reference brand images look identical");
    expect(!studio.getBounds().intersects(artist.getBounds()) && studio.getRight() <= title.getX()
           && artist.getRight() <= title.getX(), "Brand marks overlap or are not left of the masthead");
    auto checkMark = [&](juce::ImageComponent& mark, const juce::Image& source) {
        const auto image = mark.getImage();
        expect(mark.isVisible() && image.isValid() && mark.getWidth() >= 16 && mark.getHeight() >= 16
                   && editor.getLocalBounds().contains(mark.getBounds()), "Brand mark is hidden or clipped");
        expect(image.getWidth() == source.getWidth() && image.getHeight() == source.getHeight()
                   && differentPixels(canonical(source), canonical(image)) == 0,
               "Embedded brand does not match its official image");
        auto shown = editor.createComponentSnapshot(mark.getBounds());
        mark.setVisible(false);
        auto hidden = editor.createComponentSnapshot(mark.getBounds());
        mark.setVisible(true);
        expect(differentPixels(shown, hidden) > mark.getWidth() * mark.getHeight() / 15,
               "Brand component exists but its image is not visible in the actual header");
    };
    checkMark(studio, originalStudio);
    checkMark(artist, originalArtist);
}

void checkLanguages(BirdsProcessor& processor, juce::AudioProcessorEditor& editor, const juce::File& qa) {
    const auto& corpus = BirdsLanguages::get();
    auto& selector = control<juce::ComboBox>(editor, "language");
    auto& species = control<juce::ComboBox>(editor, "species");
    auto& speciesLabel = control<juce::Label>(editor, "species-label");
    auto& langLabel = control<juce::Label>(editor, "language-label");
    auto& preview = control<juce::TextButton>(editor, "preview");
    auto& pad = control<juce::Component>(editor, "xy");
    auto& piano = control<juce::MidiKeyboardComponent>(editor, "midi-keyboard");
    auto& scene = childOfType<BirdScene>(editor);
    const int savedSpecies = species.getSelectedItemIndex();
    const auto originalLanguage = selector.getSelectedItemIndex();
    expect(corpus.count() == 176 && selector.getNumItems() == corpus.count(), "Incomplete language selector");
    juce::StringArray routes;
    auto& speciesParameter = *processor.parameters.getParameter("species");
    const auto initialSpeciesValue = speciesParameter.getValue();
    // A performer can open the language menu while holding a MIDI note.
    processor.keyboard.noteOn(1, 67, .8f);

    for (int i = 0; i < corpus.count(); ++i) {
        auto& lang = corpus.at(i);
        auto checkLocale = [&](bool valid, const char* reason) {
            if (!valid) throw std::runtime_error(lang.route.toStdString() + ": " + reason);
        };
        checkLocale(lang.route.isNotEmpty() && !routes.contains(lang.route)
                   && selector.getItemText(i).contains(lang.nativeName), "Unreachable or duplicated language");
        routes.add(lang.route);
        selector.setSelectedItemIndex(i, juce::sendNotificationSync);
        checkLocale(selector.getSelectedItemIndex() == i && species.getSelectedItemIndex() == savedSpecies,
               "Changing the UI language changed the instrument selection");
        checkLocale(processor.keyboard.isNoteOn(1, 67) && speciesParameter.getValue() == initialSpeciesValue,
               "Language change interrupted a held note or sent species automation");
        checkLocale(speciesLabel.getText() == corpus.text(i, "species") && speciesLabel.getText().isNotEmpty()
                   && preview.getButtonText() == corpus.text(i, "preview"),
               "Live labels do not match the selected language");
        checkLocale(pad.getDescription() == corpus.text(i, "padHelp") && pad.getDescription().isNotEmpty()
                   && piano.getTitle() == corpus.text(i, "keyboard"),
               "Assistive text or keyboard name did not switch language");
        for (const char* id : {"tone", "vowel", "voice", "glide", "vibrato", "attack", "release",
                               "drive", "echo", "time", "feedback", "space", "gain"}) {
            const auto& fader = control<BirdFader>(editor, id);
            checkLocale(fader.getTitle() == corpus.text(i, id) && fader.getTitle().isNotEmpty()
                       && fader.getDescription() == corpus.text(i, "faderHelp")
                       && fader.getDescription().isNotEmpty(), "Fader assistive text did not switch language");
        }
        checkLocale(preview.getDescription() == corpus.text(i, "previewHelp") && preview.getDescription().isNotEmpty(),
               "Preview instructions did not switch language");
    }

    processor.keyboard.noteOff(1, 67, 0.f);
    expect(!processor.keyboard.isNoteOn(1, 67), "Held note could not be released after relocalization");

    // These literals are independent of lookup through the embedded catalogue.
    // They catch a catalogue that fills the rare routes by falling back to English.
    struct Sample { const char* route; const char* word; bool rtl; };
    const Sample samples[] {
        {"en", "Language", false}, {"es", "Idioma", false}, {"ja", u8"言語", false},
        {"ar", u8"اللغة", true}, {"he", u8"שפה", true}
    };
    auto choose = [&](const char* route) {
        const int index = corpus.indexFor(route);
        expect(index >= 0, "Representative route missing");
        selector.setSelectedItemIndex(index, juce::sendNotificationSync);
        return index;
    };
    struct SpeciesText { const char* route; const char* scientific; const char* display; };
    const SpeciesText menuExamples[] {
        {"gn", "Rhea americana", u8"Ñandu guasu"},
        {"en", "Spheniscus magellanicus", "Magellanic Penguin"},
        {"haw", "Pterodroma sandwichensis", u8"ʻuaʻu"},
        {"ceb", "Theristicus melanopis", "Theristicus melanopis"}
    };
    for (const auto& specimen : menuExamples) {
        choose(specimen.route);
        int index = 0;
        while (index < species.getNumItems() && processor.speciesScientific(index) != specimen.scientific)
            ++index;
        expect(index < species.getNumItems() && species.getItemText(index) == juce::String::fromUTF8(specimen.display),
               "Species selector lost an attested local name or the scientific-name fallback");
    }

    for (auto sample : samples) {
        const auto index = choose(sample.route);
        expect(langLabel.getText() == juce::String::fromUTF8(sample.word), "Native language caption is wrong");
        expect(corpus.at(index).rtl == sample.rtl, "Wrong text direction");
        for (auto size : {juce::Point<int>(620, 520), juce::Point<int>(936, 640)}) {
            editor.setSize(size.x, size.y);
            expect((scene.getBounds().getCentreX() > pad.getBounds().getCentreX()) == sample.rtl,
                   "Scene and pad did not adapt to reading direction");
            checkHeaderImages(editor);
            if (juce::String(sample.route) == "ar" || juce::String(sample.route) == "en")
                saveEditor(editor, qa.getChildFile("birds-ui-" + juce::String(sample.route)
                                                 + "-" + juce::String(size.x) + ".png"));
        }
    }

    choose("ja");
    juce::MemoryBlock saved;
    processor.getStateInformation(saved);
    choose("en");
    processor.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    juce::Thread::sleep(60);
    juce::Timer::callPendingTimersSynchronously();
    expect(selector.getSelectedItemIndex() == corpus.indexFor("ja")
           && langLabel.getText() == juce::String::fromUTF8(u8"言語"), "Open editor did not follow restored state");
    BirdsProcessor reloaded{juce::File{}};
    reloaded.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    std::unique_ptr<juce::AudioProcessorEditor> reopened(reloaded.createEditor());
    expect(control<juce::ComboBox>(*reopened, "language").getSelectedItemIndex() == corpus.indexFor("ja"),
           "A newly opened editor forgot the saved language");
    selector.setSelectedItemIndex(originalLanguage, juce::sendNotificationSync);
}

void checkFaders(juce::Component& editor, BirdsProcessor& processor) {
    const char* ids[]{"tone", "vowel", "voice", "glide", "vibrato", "attack", "release",
                      "drive", "echo", "time", "feedback", "space", "gain"};
    for (const char* id : ids) {
        auto* fader = dynamic_cast<BirdFader*>(editor.findChildWithID(id));
        auto* parameter = processor.parameters.getParameter(id);
        expect(fader && parameter, "Missing bird control or parameter attachment");
        expect(fader->isVisible() && fader->getSliderStyle() == juce::Slider::LinearVertical
                   && fader->getWantsKeyboardFocus() && fader->getTitle().isNotEmpty(),
               "Fader lacks vertical travel or an accessible name");
        const auto centre = fader->getBounds().getCentre();
        expect(editor.getComponentAt(centre) == fader && fader->getHeight() >= 100,
               "Fader is clipped or overlaps a neighbour");

        const auto original = parameter->getValue();
        parameter->setValueNotifyingHost(.5f);
        expect(std::abs(parameter->convertTo0to1(float(fader->getValue())) - .5f) < .002f,
               "Fader did not follow host automation");
        GestureLog log;
        parameter->addListener(&log);
        // Use the slider's painted travel endpoints, not top/bottom caption pixels.
        const auto x = .5f * fader->getWidth();
        auto start = pointerEvent(*fader, {x, fader->getPositionOfValue(fader->getMinimum())}, false);
        auto drag = pointerEvent(*fader, {x, fader->getPositionOfValue(fader->getMaximum())}, true);
        fader->mouseDown(start);
        expect(parameter->getValue() < .002f, "Click at the foot of the rail missed the minimum");
        fader->mouseDrag(drag);
        expect(parameter->getValue() > .998f, "Dragging up did not reach the maximum");
        // Hold at the same value: only pose, never thumb height, may change between the two renders.
        fader->advance(juce::MathConstants<double>::halfPi / .031);
        auto up = fader->createComponentSnapshot(fader->getLocalBounds());
        fader->advance(3. * juce::MathConstants<double>::halfPi / .031);
        auto down = fader->createComponentSnapshot(fader->getLocalBounds());
        expect(differentPixels(up, down) > 18, "A held fader bird never flaps");
        fader->mouseUp(drag);
        expect(log.starts == 1 && log.ends == 1, "Fader drag did not produce a balanced host gesture");
        fader->keyPressed(juce::KeyPress(juce::KeyPress::homeKey));
        const auto low = parameter->getValue();
        fader->keyPressed(juce::KeyPress(juce::KeyPress::upKey));
        expect(low < .002f && parameter->getValue() > low, "Keyboard failed to move bird fader");
        const auto fine = parameter->getValue();
        fader->keyPressed({juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0});
        expect(parameter->getValue() > fine + .06f, "Shift did not increase the fader step");
        fader->keyPressed(juce::KeyPress(juce::KeyPress::leftKey));
        fader->keyPressed(juce::KeyPress(juce::KeyPress::downKey));
        fader->keyPressed(juce::KeyPress(juce::KeyPress::endKey));
        expect(parameter->getValue() > .998f && !fader->keyPressed(juce::KeyPress('q')),
               "End or an unrelated key produced an incorrect fader action");
        expect(log.starts == 7 && log.ends == 7, "Keyboard fader gestures unbalanced");
        parameter->removeListener(&log);
        parameter->setValueNotifyingHost(original);
    }
    auto& percentage = control<BirdFader>(editor, "tone");
    auto& duration = control<BirdFader>(editor, "time");
    expect(std::abs(percentage.getValueFromText("25%") - .25) < .001
               && std::abs(duration.getValueFromText("233 ms") - .233) < .001
               && std::abs(duration.getValueFromText("1,25 s") - 1.25) < .001,
           "Locale-aware value parsing or unit conversion failed");
    BirdFader plain;
    plain.configure("blank", juce::Colours::tan);
    plain.setCopy("", "", false, "");
    plain.setSize(32, 120);
    expect(plain.createComponentSnapshot(plain.getLocalBounds()).isValid(), "An unnamed fader cannot render");
    plain.setRange(0., 1.);
    plain.setValue(.5, juce::sendNotificationSync);
    const auto now = juce::Time::getMillisecondCounterHiRes();
    plain.advance(now);
    const auto animated = plain.createComponentSnapshot(plain.getLocalBounds());
    plain.advance(now);
    expect(differentPixels(animated, plain.createComponentSnapshot(plain.getLocalBounds())) == 0,
           "Repeating a frame changed the fader at the same instant");
    plain.advance(now + 481.);
    plain.advance(now + 482.);
    plain.settle();
    expect(differentPixels(animated, plain.createComponentSnapshot(plain.getLocalBounds())) > 0,
           "Fader motion never left the idle pose");
}

void checkMenuDrawing(juce::AudioProcessorEditor& editor, BirdsProcessor& processor) {
    auto& menu = control<juce::ComboBox>(editor, "language");
    auto& species = control<juce::ComboBox>(editor, "species");
    auto& caption = childOfType<juce::Label>(menu);
    auto& look = menu.getLookAndFeel();
    auto select = [&](const char* locale) {
        menu.setSelectedItemIndex(BirdsLanguages::get().indexFor(locale), juce::sendNotificationSync);
    };
    select("en");
    menu.setSelectedId(0, juce::sendNotificationSync);
    expect(processor.language() == "en", "Clearing the menu changed the saved language");
    auto& parameter = *processor.parameters.getParameter("species");
    const auto value = parameter.getValue();
    const int selected = species.getSelectedId();
    species.setSelectedId(0, juce::sendNotificationSync);
    expect(parameter.getValue() == value && !editor.findChildWithID("xy")->isEnabled(),
           "An empty selection changed the instrument or left the pad enabled");
    species.setSelectedId(selected, juce::sendNotificationSync);

    juce::Slider normal;
    normal.setSize(120, 30);
    expect(!look.getSliderLayout(normal).sliderBounds.isEmpty()
               && look.getPopupMenuFont().getHeight() >= 14.f
               && look.getOptionsForComboBoxPopupMenu(menu, caption).getMinimumWidth() >= 220,
           "Menu options or generic slider fallback lost usable sizing");
    const auto bounds = juce::Rectangle<int>(250, 25);
    auto box = [&](bool pressed) {
        juce::Image frame(juce::Image::RGB, bounds.getWidth(), bounds.getHeight(), true);
        juce::Graphics graphics(frame);
        look.drawComboBox(graphics, bounds.getWidth(), bounds.getHeight(), pressed, 0, 0, 0, 0, menu);
        return frame;
    };
    expect(differentPixels(box(false), box(true)) > 200, "Pressed combo box is indistinguishable");
    auto item = [&](bool divider, bool enabled, bool highlight, bool tick, bool submenu,
                    const juce::Drawable* icon, const char* shortcut) {
        juce::Image frame(juce::Image::RGB, bounds.getWidth(), bounds.getHeight(), true);
        juce::Graphics graphics(frame);
        look.drawPopupMenuItem(graphics, bounds, divider, enabled, highlight, tick, submenu,
                              u8"العربية", shortcut, icon, nullptr);
        return frame;
    };
    const auto ltr = item(false, true, false, false, false, nullptr, "");
    select("ar");
    const auto rtl = item(false, true, false, false, false, nullptr, "");
    expect(differentPixels(ltr, rtl) > 30, "RTL menu item retained left-to-right alignment");
    expect(differentPixels(rtl, item(false, false, false, false, false, nullptr, "")) > 20
               && differentPixels(rtl, item(false, true, true, true, false, nullptr, "")) > 200
               && differentPixels(rtl, item(false, true, false, true, false, nullptr, "")) > 4,
           "RTL highlights, disabled rows or selection marks are indistinguishable");
    juce::DrawableRectangle icon;
    icon.setRectangle(juce::Rectangle<float>(0.f, 0.f, 8.f, 8.f));
    icon.setFill(juce::Colours::aqua);
    for (const auto& fallback : {
            item(true, true, false, false, false, nullptr, ""),
            item(false, true, false, false, true, nullptr, ""),
            item(false, true, false, false, false, &icon, ""),
            item(false, true, false, false, false, nullptr, "Ctrl+O")})
        expect(differentPixels(rtl, fallback) > 20, "Special rows failed to use the standard layout");
    select("es");
}

bool spaceHeld = false;
bool readKeyState(int key) {
    expect(key == juce::KeyPress::spaceKey, "Pad checked the wrong held key");
    return spaceHeld;
}

void checkNativeFocus() {
    BirdsProcessor p{juce::File{}};
    BirdsEditor host(p, readKeyState);
    auto& menu = control<juce::ComboBox>(host, "language");
    auto& fader = control<BirdFader>(host, "gain");
    auto& pad = control<juce::Component>(host, "xy");
    auto image = [](juce::Component& item) { return item.createComponentSnapshot(item.getLocalBounds()); };
    host.setSize(680, 550);
    host.addToDesktop(juce::ComponentPeer::windowIsTemporary);
    host.setVisible(true);
    host.toFront(true);
    auto* peer = host.getPeer();
    expect(peer != nullptr, "Unable to attach the plugin editor to a host window");
    peer->handleFocusGain();
    auto focus = [&](juce::Component& item) {
        item.grabKeyboardFocus();
        expect(item.hasKeyboardFocus(true), "Host window could not focus a control");
    };
    focus(menu);
    const auto focusedMenu = image(menu);
    focus(pad);
    const auto focusedPad = image(pad);
    const auto normalFader = image(fader);
    expect(differentPixels(focusedMenu, image(menu)) > 10, "Combo focus indicator missing");
    const auto point = fader.getLocalBounds().getCentre().toFloat();
    fader.mouseEnter(pointerEvent(fader, point, false, 0));
    expect(differentPixels(normalFader, image(fader)) > 5,
           "Hover on the native fader did not give visual feedback");
    fader.mouseExit(pointerEvent(fader, point, false, 0));
    focus(fader);
    expect(differentPixels(focusedPad, image(pad)) > 10 && differentPixels(normalFader, image(fader)) > 10,
           "Moving keyboard focus did not update the pad or fader outline");
    focus(pad);
    const auto& key = juce::KeyPress(juce::KeyPress::spaceKey);
    spaceHeld = true;
    expect(pad.keyPressed(key) && p.keyboard.isNoteOn(1, 60), "Space did not start a focused audition");
    expect(!pad.keyStateChanged(false) && p.keyboard.isNoteOn(1, 60),
           "Releasing a different key ended the held space bar audition");
    p.prepareToPlay(48000., 256);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(2, 67, .8f), 0);
    p.processBlock(buffer, midi);
    for (int attempt = 0; attempt < 6 && !p.keyboard.isNoteOn(15, 67); ++attempt) {
        juce::Thread::sleep(55);
        juce::Timer::callPendingTimersSynchronously();
    }
    expect(p.keyboard.isNoteOn(15, 67), "The timer did not update the editor while the pad was held");
    expect(differentPixels(focusedPad, image(pad)) > 8, "Active pad omitted the visual note state");
    spaceHeld = false;
    expect(pad.keyStateChanged(false) && !p.keyboard.isNoteOn(1, 60), "A released space bar left a stuck note");
    pad.setVisible(false);
    pad.setVisible(true);
    auto& tone = *p.parameters.getParameter("tone");
    CancelOnGesture cancel(pad);
    tone.addListener(&cancel);
    pad.mouseDown(pointerEvent(pad, {10.f, 40.f}, false));
    tone.removeListener(&cancel);
    for (int note = 36; note <= 84; ++note)
        expect(!p.keyboard.isNoteOn(1, note), "Host cancellation left a note before audition began");
    host.setVisible(false);
}

void checkSceneAndNames() {
    const auto empty = BirdNames(juce::var{});
    expect(empty.localized("Not registered", "es") == "Not registered", "Unknown species label changed");
    const auto names = BirdNames(juce::JSON::parse(R"({"taxa":[{"scientific":"No labels"},{"scientific":"Rhea americana","labels":{"es":"Name ES","pt":"Name PT","zh":"Name ZH","pa":"Name PA"}}]})"));
    expect(names.localized("No labels", "es") == "No labels"
               && names.localized("Rhea americana", "es_AR") == "Name ES"
               && names.localized("Rhea americana", "pt-BR") == "Name PT"
               && names.localized("Rhea americana", "zh-Hans") == "Name ZH"
               && names.localized("Rhea americana", "pa-Guru") == "Name PA",
           "Missing labels or regional species names lost their fallback");

    BirdScene scene;
    juce::Image pixels(juce::Image::ARGB, 32, 32, true);
    juce::Graphics graphics(pixels);
    scene.setSize(1, 32);
    scene.paint(graphics);
    scene.setSize(32, 1);
    scene.paint(graphics);
    expect(pixels.getPixelAt(0, 0).isTransparent(), "Invalid scene size painted pixels");
    scene.setSize(280, 210);
    scene.setActivity(.8f, 1);
    scene.setActivity(.8f, 2);
    const auto background = scene.createComponentSnapshot(scene.getLocalBounds());
    expect(background.getPixelAt(20, 20).isOpaque(), "Missing species erased the landscape");
    scene.setSpecies("Troglodytes aedon", "");
    const auto withBird = scene.createComponentSnapshot(scene.getLocalBounds());
    expect(differentPixels(background, withBird) > 200, "A bird was not composed over the landscape");
    scene.setSize(280, 217);
    expect(scene.createComponentSnapshot(scene.getLocalBounds()).getHeight() == 217,
           "Scene did not rebuild its image when only height changed");
}
}

int runEditorChecks() {
    BirdsProcessor processor{juce::File{}};
    auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor.createEditor());
    expect(editor != nullptr, "createEditor failed");
    editor->setVisible(true);
    auto& chooser = control<juce::ComboBox>(*editor, "species");
    control<juce::ComboBox>(*editor, "language").setSelectedItemIndex(BirdsLanguages::get().indexFor("es"), juce::sendNotificationSync);
    for (auto* child : editor->getChildren())
        expect(dynamic_cast<juce::TextEditor*>(child) == nullptr, "Recording credits occupy the performance view");
    auto& audition = control<juce::TextButton>(*editor, "preview");
    auto& keys = control<juce::MidiKeyboardComponent>(*editor, "midi-keyboard");
    auto& scene = childOfType<BirdScene>(*editor);
    auto& pad = control<juce::Component>(*editor, "xy");
    const auto names = processor.speciesNames();
    expect(!names.isEmpty() && chooser.getNumItems() == names.size(), "Empty or incomplete selector");
    auto& species = *processor.parameters.getParameter("species");
    int selected = juce::jmin(1, names.size() - 1);
    species.setValueNotifyingHost(species.convertTo0to1(static_cast<float>(selected)));
    expect(chooser.getSelectedItemIndex() == selected, "Host species automation did not update editor");

    const auto qa = juce::File::getCurrentWorkingDirectory().getChildFile("work/qa");
    expect(qa.createDirectory().wasOk(), "Cannot create snapshot directory");
    int renders = 0;
    for (int i = 0; i < names.size(); ++i) {
        chooser.setSelectedItemIndex(i, juce::sendNotificationSync);
        expect(std::abs(species.convertFrom0to1(species.getValue()) - static_cast<float>(i)) < .01f,
               "Changing the selector did not update the host parameter");
        expect(processor.speciesCredit(i).isNotEmpty(), "Missing species attribution in the bank");
        const auto latin = processor.speciesScientific(i);
        bool labelMatches = false;
        for (auto* child : editor->getChildren())
            if (auto* label = dynamic_cast<juce::Label*>(child))
                labelMatches = labelMatches || label->getText() == latin;
        expect(labelMatches && scene.isVisible(), "Scientific name or scene failed to follow selection");
        juce::String id;
        if (latin.equalsIgnoreCase("Vanellus chilensis")) id = "tero";
        if (latin.startsWithIgnoreCase("Phoenicopterus ") || latin.startsWithIgnoreCase("Phoenicoparrus ")
            || latin.startsWithIgnoreCase("Phoeniconaias ")) id = "flamenco";
        if (latin.equalsIgnoreCase("Rhea americana")) id = "nandu";
        if (latin.startsWithIgnoreCase("Spheniscus ")) id = "pinguino";
        if (id.isNotEmpty()) {
            ++renders;
            if (id == "flamenco") {
                editor->setSize(936, 640);
                saveEditor(*editor, qa.getChildFile("birds-flamenco-es-936.png"));
            }
            editor->setSize((renders % 2) ? 936 : 620, (renders % 2) ? 640 : 520);
            saveEditor(*editor, qa.getChildFile("birds-" + id + "-" + juce::String(editor->getWidth()) + ".png"));
        }
    }
    if (renders == 0)
        saveEditor(*editor, qa.getChildFile("birds-selected.png"));

    for (auto size : {juce::Point<int>(620, 520), juce::Point<int>(936, 640)}) {
        editor->setSize(size.x, size.y);
        expect(!scene.getBounds().intersects(pad.getBounds()) && scene.getWidth() > 2 * pad.getWidth(),
               "Pad obscures or crowds the bird scene");
        expect(editor->getComponentAt(pad.getBounds().getCentre()) == &pad, "XY pad is inaccessible");
        if (size.x >= 900) {
            const juce::Point<float> rightEdge {static_cast<float>(keys.getWidth() - 2), static_cast<float>(keys.getHeight() - 5)};
            // Native pointer routing requires a desktop peer; snapshots deliberately have none.
            // Check both the rendered key and the actual child hit target at this coordinate.
            expect(keys.getRectangleForKey(96).contains(rightEdge)
                       && editor->getComponentAt(editor->getLocalPoint(&keys, rightEdge)) == &keys,
                   "Blank strip or overlay at the right of the keyboard");
        }
        expect(keys.getHeight() >= 50 && pad.getHeight() >= 100 && scene.getHeight() >= 180,
               "Unreadable compact layout");
        for (auto* child : editor->getChildren())
            expect(editor->getLocalBounds().contains(child->getBounds()), "Control extends outside the editor");
    }

    checkLanguages(processor, *editor, qa);
    checkFaders(*editor, processor);
    checkMenuDrawing(*editor, processor);
    checkSceneAndNames();
    checkNativeFocus();
    validateVoiceDrivenScene(processor, *editor);

    auto& tone = *processor.parameters.getParameter("tone");
    GestureLog gestures;
    tone.addListener(&gestures);
    auto press = pointerEvent(pad, {0.f, static_cast<float>(pad.getHeight())}, false);
    auto drag = pointerEvent(pad, {static_cast<float>(pad.getWidth()) + 25.f, -12.f}, true);
    pad.mouseDown(pointerEvent(pad, press.position, false, juce::ModifierKeys::rightButtonModifier));
    pad.mouseDrag(drag);
    expect(!processor.keyboard.isNoteOn(1, 84) && gestures.starts == 0, "Non-left pointer started an audition");
    pad.mouseDown(press);
    pad.mouseDrag(press);
    expect(processor.keyboard.isNoteOn(1, 36) && tone.getValue() == 0.f, "Pad down sent wrong note or timbre");
    pad.mouseDrag(drag);
    expect(!processor.keyboard.isNoteOn(1, 36) && processor.keyboard.isNoteOn(1, 84) && tone.getValue() == 1.f,
           "Pad drag did not retire the old note or clamp the axes");
    pad.mouseUp(drag);
    expect(!processor.keyboard.isNoteOn(1, 84) && gestures.starts == 1 && gestures.ends == 1,
           "Mouse up left an open gesture or hanging note");
    pad.mouseMove(press);
    expect(!processor.keyboard.isNoteOn(1, 36) && gestures.starts == 1, "Hover started a note or gesture");
    audition.setState(juce::Button::buttonDown);
    expect(processor.keyboard.isNoteOn(16, 60), "Audition button did not start playback");
    audition.setState(juce::Button::buttonNormal);
    expect(!processor.keyboard.isNoteOn(16, 60), "Audition button left a stuck note");
    audition.setState(juce::Button::buttonOver);
    expect(!processor.keyboard.isNoteOn(16, 60), "Hover sounded the audition button");
    expect(pad.keyPressed(juce::KeyPress(juce::KeyPress::leftKey)), "Pad ignored keyboard pitch");
    expect(pad.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)) && processor.keyboard.isNoteOn(1, 83),
           "Pad keyboard audition failed");
    pad.mouseDrag(press);
    pad.mouseUp(press);
    expect(pad.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)) && processor.keyboard.isNoteOn(1, 83)
               && !pad.keyStateChanged(true), "An unrelated pointer action or repeated key ended the held note");
    expect(pad.keyPressed(juce::KeyPress(juce::KeyPress::rightKey))
               && processor.keyboard.isNoteOn(1, 84) && pad.keyPressed(juce::KeyPress(juce::KeyPress::downKey)),
           "Keys did not adjust a held audition");
    expect(pad.keyStateChanged(false) && !processor.keyboard.isNoteOn(1, 84)
               && !pad.keyStateChanged(false), "Space release left an active audition");
    expect(pad.keyPressed(juce::KeyPress(juce::KeyPress::upKey)) && !pad.keyPressed(juce::KeyPress('q')),
           "Only mapped keys should perform an action");
    pad.focusGained(juce::Component::focusChangedDirectly);
    pad.focusLost(juce::Component::focusChangedDirectly);
    expect(!processor.keyboard.isNoteOn(1, 83), "Pad lost focus with a stuck note");
    pad.mouseDown(press);
    audition.setState(juce::Button::buttonDown);
    editor.reset();
    tone.removeListener(&gestures);
    expect(!processor.keyboard.isNoteOn(1, 36) && !processor.keyboard.isNoteOn(16, 60)
               && gestures.starts == 4 && gestures.ends == 4,
           "Closing a held editor left a hanging note or parameter gesture");
    std::cout << "13 accessible wing faders, two sizes, XY and MIDI audition passed for "
              << names.size() << " species. Native snapshots: " << qa.getFullPathName() << '\n';
    return 0;
}
