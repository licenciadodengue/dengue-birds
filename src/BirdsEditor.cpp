#include "BirdsEditor.h"
#include "BirdsLanguages.h"
#include "BirdNames.h"
#include "BirdsData.h"
#include <cmath>

namespace {
const juce::Colour slate{0xff24272d}, deep{0xff1a1d22}, panel{0xff30343c},
    ink{0xfff8f0d9}, muted{0xffcac8c5}, rule{0xff626872}, accent{0xffe0ae91},
    silverBlue{0xffabc0ce}, lavender{0xffc4b0d0}, gold{0xffeac575};
const auto dot = juce::String::fromUTF8(u8" · ");
constexpr int middleCOctave = 3;
struct Control { const char* id; bool seconds = false; };
constexpr Control controls[] {
    {"tone"}, {"vowel"}, {"voice"}, {"glide", true}, {"vibrato"}, {"attack", true},
    {"release", true}, {"drive"}, {"echo"}, {"time", true}, {"feedback"}, {"space"}, {"gain"}
};
// The wide and accessible captions always come from the active language.
constexpr const char* compactSpanish[] {
    "", "", "", "Desliz.", "", "", "Suelta", "Satur.", "", "Tiempo", "Retorno", "Reverb", "Nivel"
};
constexpr const char* compactEnglish[] {
    "", "", "Voice", "Glide", "", "Atk.", "Rel.", "Drive", "", "Time", "Feedbk.", "Reverb", "Gain"
};
constexpr int sectionEnds[]{5, 7, 12, 13};
constexpr const char* sectionKeys[]{"sectionVoice", "sectionEnvelope", "sectionEffects", "sectionOutput"};
const std::array<juce::Colour, 4> sectionColours{accent, silverBlue, lavender, gold};

juce::Font sans(float height, bool heavy = false) {
    static const std::vector<juce::String> scriptFaces {"Segoe UI", "Nirmala UI", "Ebrima", "Leelawadee UI",
        "Microsoft YaHei UI", "Yu Gothic UI", "Malgun Gothic", "Gadugi", "Segoe UI Historic", "Segoe UI Symbol"};
    return juce::Font(juce::FontOptions(height, heavy ? juce::Font::bold : juce::Font::plain)
                          .withFallbacks(scriptFaces));
}
juce::Font caps(float height) { return sans(height, true).withExtraKerningFactor(.08f); }
void styleLabel(juce::Label& label, const juce::String& text, juce::Font font, juce::Colour colour) {
    label.setText(text, juce::dontSendNotification);
    label.setFont(font);
    label.setColour(juce::Label::textColourId, colour);
    label.setBorderSize({});
    label.setJustificationType(juce::Justification::centredLeft);
}

void paintTitle(juce::Graphics& g, juce::Rectangle<int> bounds) {
    auto box = bounds.toFloat();
    g.setColour(muted);
    g.setFont(caps(12.f));
    g.drawText("LICENCIADO DENGUE", box.removeFromTop(15), juce::Justification::centredLeft);
    const auto face = juce::Font::getDefaultSerifFontName();
    juce::GlyphArrangement brand, product;
    brand.addLineOfText(juce::Font(juce::FontOptions(face, 63.f, juce::Font::bold))
                           .withExtraKerningFactor(-.038f), "Dengue", 0, 0);
    const auto first = brand.getBoundingBox(0, brand.getNumGlyphs(), false);
    static const auto productFace = juce::Typeface::createSystemTypefaceFor(
        BirdsData::BarlowCondensedBlack_ttf, BirdsData::BarlowCondensedBlack_ttfSize);
    product.addLineOfText(juce::Font(juce::FontOptions(productFace).withHeight(65.f)),
                          "Birds", first.getRight() + 11.f, 0);
    const auto total = first.getUnion(product.getBoundingBox(0, product.getNumGlyphs(), false));
    const auto fit = juce::RectanglePlacement(juce::RectanglePlacement::xLeft
        | juce::RectanglePlacement::yMid | juce::RectanglePlacement::onlyReduceInSize)
        .getTransformToFit(total, box.reduced(0.f, 2.f));
    g.setColour(ink);
    brand.draw(g, fit);
    g.setColour(accent);
    product.draw(g, fit);
}

void paintChassis(juce::Graphics& g, juce::Rectangle<float> box) {
    juce::ColourGradient wash(juce::Colour(0xff3d414a), box.getTopLeft(), deep, box.getBottomRight(), false);
    wash.addColour(.54, slate);
    g.setGradientFill(wash);
    g.fillRect(box);
    // A feather engraving repeats across the chassis behind the solid panels.
    const auto period = 96.f;
    for (float x = -period; x < box.getWidth() + box.getHeight(); x += period) {
        const float tilt = box.getHeight() * .60f;
        g.setColour(muted.withAlpha(.082f));
        g.drawLine(x, 0.f, x - tilt, box.getBottom(), 1.f);
        g.setColour(muted.withAlpha(.041f));
        for (float y = -22.f; y < box.getBottom(); y += 13.f) {
            const auto spine = x - .60f * y;
            g.drawLine(spine, y, spine + 48.f, y - 33.f);
            g.drawLine(spine, y, spine - 22.f, y - 30.f);
        }
    }
}

// Draw an ink-edged field-guide bird in local coordinates around the pitch of its breast.
void paintFaderBird(juce::Graphics& g, float x, float y, float scale, float wing, juce::Colour plumage) {
    juce::Graphics::ScopedSaveState state(g);
    g.addTransform(juce::AffineTransform::scale(scale).translated(x, y));
    juce::Path body;
    body.startNewSubPath(-12.f, .4f);
    body.lineTo(-19.f, -4.8f);
    body.lineTo(-17.f, 1.1f);
    body.lineTo(-20.f, 2.5f);
    body.lineTo(-9.f, 4.2f);
    body.cubicTo(-3.f, 8.1f, 6.7f, 6.9f, 9.1f, 1.f);
    body.cubicTo(15.f, .4f, 14.7f, -6.6f, 9.3f, -7.8f);
    body.cubicTo(4.7f, -8.6f, 4.f, -4.7f, 2.5f, -3.f);
    body.quadraticTo(-4.f, -4.8f, -12.f, .4f);
    body.closeSubPath();
    g.setColour(deep);
    g.strokePath(body, juce::PathStrokeType(2.7f));
    g.setColour(ink);
    g.fillPath(body);
    g.setColour(plumage);
    g.fillEllipse(4.7f, -7.4f, 8.f, 5.f);
    juce::Path mask;
    mask.addTriangle(4.8f, -4.6f, 13.f, -5.f, 12.f, -1.5f);
    g.setColour(deep);
    g.fillPath(mask);
    g.setColour(ink);
    g.fillEllipse(9.4f, -4.6f, 1.55f, 1.55f);
    juce::Path beak;
    beak.addTriangle(12.8f, -4.1f, 18.f, -2.7f, 12.3f, -.8f);
    g.setColour(gold);
    g.fillPath(beak);
    const auto tip = -.6f - 12.f * wing;
    juce::Path feathers;
    feathers.startNewSubPath(4.1f, -2.f);
    feathers.quadraticTo(-2.f, -6.f - 3.f * wing, -14.5f, tip);
    feathers.lineTo(-10.4f, tip + 3.1f);
    feathers.lineTo(-12.2f, tip + 3.6f);
    feathers.quadraticTo(-1.f, 7.f + 3.f * (1.f - wing), 4.1f, -2.f);
    feathers.closeSubPath();
    g.setColour(deep);
    g.strokePath(feathers, juce::PathStrokeType(2.f));
    g.setColour(plumage);
    g.fillPath(feathers);
    g.setColour(deep.withAlpha(.64f));
    g.drawLine(-8.f, tip + 2.8f, -.5f, .4f, 1.f);
}
}

void BirdFader::configure(const char* id, juce::Colour colour) {
    setComponentID(id);
    plumage = colour;
    setSliderStyle(LinearVertical);
    setTextBoxStyle(NoTextBox, false, 0, 0);
    setSliderSnapsToMousePosition(true);
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(true);
}
void BirdFader::setCopy(const juce::String& name, const juce::String& help, bool isRtl, const juce::String& compact) {
    caption = name;
    compactCaption = compact;
    rtl = isRtl;
    fitCaption();
    setTitle(name);
    setDescription(help);
    setTooltip(name + "\n" + help);
    repaint();
}
void BirdFader::resized() {
    juce::Slider::resized();
    fitCaption();
}
void BirdFader::fitCaption() {
    const auto width = float(getWidth() - 7);
    captionFits = false;
    if (width < 5.f || caption.isEmpty()) return;

    const auto normal = sans(width < 48.f ? 11.8f : 13.5f, true);
    const auto naturalWidth = [&](const juce::String& line) {
        return juce::TextLayout::getStringWidth(normal, line);
    };
    auto display = caption;
    if (naturalWidth(display) > width && compactCaption.isNotEmpty())
        display = compactCaption;

    // Lay out complete lines before scaling. JUCE may discard the last glyphs of
    // an overwide word when shaping inside a fixed-width AttributedString.
    if (naturalWidth(display) > width) {
        float best = naturalWidth(display);
        juce::String wrapped;
        for (int split = 1; split < display.length() - 1; ++split) {
            if (!juce::CharacterFunctions::isWhitespace(display[split])) continue;
            auto first = display.substring(0, split).trimEnd();
            auto second = display.substring(split + 1).trimStart();
            const float longest = juce::jmax(naturalWidth(first), naturalWidth(second));
            if (longest < best) {
                best = longest;
                wrapped = first + "\n" + second;
            }
        }
        if (wrapped.isNotEmpty()) display = wrapped;
    }
    juce::AttributedString label(display);
    label.setFont(normal);
    label.setColour(ink);
    label.setJustification(juce::Justification::centred);
    label.setWordWrap(juce::AttributedString::none);
    captionLayout.createLayout(label, 8192.f);
    captionFits = captionLayout.getWidth() * .70f <= width;
}
void BirdFader::settle() { held = false; lastMotion = -1000.; wing = 0.f; }
void BirdFader::flutter() { lastMotion = juce::Time::getMillisecondCounterHiRes(); }
void BirdFader::valueChanged() { flutter(); }
void BirdFader::startedDragging() { held = true; flutter(); }
void BirdFader::stoppedDragging() { held = false; flutter(); }
void BirdFader::advance(double now) {
    const float envelope = held ? 1.f : juce::jlimit(0.f, 1.f, float(1. - (now - lastMotion) / 480.));
    const float next = envelope * (.12f + .88f * float(std::sin(now * .031)));
    if (envelope == 0.f ? wing != 0.f : std::abs(next - wing) > .002f) {
        wing = next;
        repaint();
    }
}
bool BirdFader::keyPressed(const juce::KeyPress& key) {
    const int code = key.getKeyCode();
    const bool up = code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey;
    const bool down = code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey;
    if (!up && !down && code != juce::KeyPress::homeKey && code != juce::KeyPress::endKey)
        return juce::Slider::keyPressed(key);
    const auto step = key.getModifiers().isShiftDown() ? .10 : .01;
    double proportion = valueToProportionOfLength(getValue()) + (up ? step : -step);
    if (code == juce::KeyPress::homeKey) proportion = 0.;
    if (code == juce::KeyPress::endKey) proportion = 1.;
    ScopedDragNotification gesture(*this);
    setValue(proportionOfLengthToValue(juce::jlimit(0., 1., proportion)), juce::sendNotificationSync);
    return true;
}
juce::Slider::SliderLayout BirdsEditor::Look::getSliderLayout(juce::Slider& slider) {
    auto layout = LookAndFeel_V4::getSliderLayout(slider);
    if (dynamic_cast<BirdFader*>(&slider))
        layout.sliderBounds = slider.getLocalBounds().withTrimmedTop(41).withTrimmedBottom(31);
    return layout;
}
void BirdsEditor::Look::drawComboBox(juce::Graphics& g, int w, int h, bool pressed, int, int, int, int,
                                   juce::ComboBox& combo) {
    const auto box = juce::Rectangle<float>(float(w), float(h)).reduced(.7f);
    g.setColour(pressed ? panel : deep);
    g.fillRoundedRectangle(box, 4.f);
    g.setColour(combo.hasKeyboardFocus(true) ? accent : rule);
    g.drawRoundedRectangle(box, 4.f, combo.hasKeyboardFocus(true) ? 2.f : 1.f);
    const float x = rtl ? 15.f : float(w) - 15.f, y = float(h) * .5f;
    g.setColour(accent);
    g.drawLine(x - 5.f, y - 2.f, x, y + 2.f, 1.7f);
    g.drawLine(x, y + 2.f, x + 5.f, y - 2.f, 1.7f);
}

void BirdsEditor::Look::positionComboBoxText(juce::ComboBox& combo, juce::Label& label) {
    label.setBounds(rtl ? 26 : 5, 1, juce::jmax(1, combo.getWidth() - 31), combo.getHeight() - 2);
    label.setJustificationType(rtl ? juce::Justification::centredRight : juce::Justification::centredLeft);
    label.setFont(sans(juce::jlimit(13.f, 16.f, float(combo.getHeight()) * .49f)));
    label.setBorderSize({});
}
juce::Font BirdsEditor::Look::getPopupMenuFont() { return sans(16.f); }
juce::PopupMenu::Options BirdsEditor::Look::getOptionsForComboBoxPopupMenu(juce::ComboBox& box, juce::Label& label) {
    return LookAndFeel_V4::getOptionsForComboBoxPopupMenu(box, label)
        .withMaximumNumColumns(1).withMinimumWidth(juce::jmax(220, box.getWidth())).withStandardItemHeight(25);
}
void BirdsEditor::Look::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool divider,
                                         bool active, bool highlight, bool tick, bool sub, const juce::String& text,
                                         const juce::String& shortcut, const juce::Drawable* icon, const juce::Colour* colour) {
    if (!rtl || divider || sub || icon != nullptr || shortcut.isNotEmpty()) {
        LookAndFeel_V4::drawPopupMenuItem(g, area, divider, active, highlight, tick, sub, text, shortcut, icon, colour);
        return;
    }
    if (highlight) {
        g.setColour(accent);
        g.fillRect(area);
    }
    g.setColour((highlight ? deep : ink).withAlpha(active ? 1.f : .5f));
    g.setFont(getPopupMenuFont());
    auto line = area.reduced(6, 0);
    const auto indicator = line.removeFromRight(15).getCentre().toFloat();
    if (tick) g.fillEllipse(indicator.x - 2.5f, indicator.y - 2.5f, 5.f, 5.f);
    g.drawFittedText(text, line, juce::Justification::centredRight, 1);
}
void BirdsEditor::ProductTitle::paint(juce::Graphics& g) { paintTitle(g, getLocalBounds()); }
void BirdFader::mouseEnter(const juce::MouseEvent& event) {
    juce::Slider::mouseEnter(event);
    hovering = true;
    repaint();
}
void BirdFader::mouseExit(const juce::MouseEvent& event) {
    juce::Slider::mouseExit(event);
    hovering = false;
    repaint();
}
void BirdFader::paint(juce::Graphics& g) {
    auto box = getLocalBounds().toFloat().reduced(.8f);
    g.setGradientFill({panel, box.getTopLeft(), deep, box.getBottomLeft(), false});
    g.fillRoundedRectangle(box, 4.f);
    g.setColour(hasKeyboardFocus(true) ? ink : rule.withAlpha(held || hovering ? .95f : .63f));
    g.drawRoundedRectangle(box, 4.f, hasKeyboardFocus(true) ? 2.f : 1.f);
    auto text = getLocalBounds().reduced(2, 2);
    const auto label = text.removeFromTop(27);
    if (captionFits) {
        juce::Graphics::ScopedSaveState state(g);
        const auto height = captionLayout.getHeight();
        const auto width = captionLayout.getWidth();
        const auto scaleY = juce::jmin(1.f, float(label.getHeight()) / juce::jmax(height, 1.f));
        const auto scaleX = juce::jmin(scaleY, float(getWidth() - 7) / juce::jmax(width, 1.f));
        g.addTransform(juce::AffineTransform::scale(scaleX, scaleY).translated(
            float(label.getX()) + (float(label.getWidth()) - width * scaleX) * .5f,
            float(label.getY()) + (float(label.getHeight()) - height * scaleY) * .5f));
        captionLayout.draw(g, {0.f, 0.f, width, height});
    } else {
        g.setColour(ink);
        g.setFont(sans(11.5f, true));
        g.drawFittedText(caption, label, juce::Justification::centred, 2, .8f);
    }
    g.setFont(sans(getWidth() < 50 ? 11.f : 13.f));
    g.setColour(plumage);
    g.drawFittedText(getTextFromValue(getValue()), text.removeFromBottom(17), juce::Justification::centred, 1);
    const float high = getPositionOfValue(getMaximum()), low = getPositionOfValue(getMinimum());
    const float at = getPositionOfValue(getValue());
    const float edge = box.getWidth() > 48.f ? 9.f : 6.f;
    const float rail = rtl ? box.getX() + edge : box.getRight() - edge;
    g.setColour(rule);
    g.drawLine(rail, high, rail, low, 1.f);
    for (int i = 0; i <= 8; ++i) {
        const auto y = juce::jmap(i / 8.f, low, high);
        const float tick = i % 2 ? 2.f : 4.f;
        g.drawLine(rail - (rtl ? 2.f : tick), y, rail + (rtl ? tick : 2.f), y);
    }
    g.setColour(plumage);
    g.drawLine(rail, at, rail, low, 2.f);
    g.fillEllipse(rail - 2.2f, at - 2.2f, 4.4f, 4.4f);
    const float left = rtl ? rail + 5.f : box.getX() + 1.f;
    const float right = rtl ? box.getRight() - 1.f : rail - 5.f;
    paintFaderBird(g, (left + right) * .5f, at, juce::jlimit(.58f, 1.2f, (right - left) / 40.f), wing, plumage);
}

BirdsEditor::ScenePad::ScenePad(BirdsProcessor& p, KeyState readKeyState)
    : instrument(p), keyIsDown(readKeyState) {
    setComponentID("xy");
    setWantsKeyboardFocus(true);
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
    syncTone();
}
void BirdsEditor::ScenePad::setCopy(int index) {
    const auto& languages = BirdsLanguages::get();
    rtl = languages.at(index).rtl;
    panelTitle = languages.text(index, "pad");
    const auto help = languages.text(index, "padHelp");
    setTitle(panelTitle);
    setDescription(help);
    setTooltip(help);
    noteAxis = "X" + dot + languages.text(index, "note");
    toneAxis = "Y" + dot + languages.text(index, "tone");
    repaint();
}
BirdsEditor::ScenePad::~ScenePad() { release(); }
juce::Rectangle<float> BirdsEditor::ScenePad::field() const {
    return getLocalBounds().toFloat().reduced(9.f, 3.f).withTrimmedTop(24.f).withTrimmedBottom(18.f);
}
void BirdsEditor::ScenePad::begin() {
    playing = true;
    instrument.parameters.getParameter("tone")->beginChangeGesture();
}
void BirdsEditor::ScenePad::mouseDown(const juce::MouseEvent& e) {
    if (!e.mods.isLeftButtonDown()) return;
    release();
    grabKeyboardFocus();
    begin();
    playAt(e.position);
}
void BirdsEditor::ScenePad::mouseDrag(const juce::MouseEvent& e) {
    if (playing && !fromKeyboard) playAt(e.position);
}
void BirdsEditor::ScenePad::playAt(juce::Point<float> point) {
    const auto area = field();
    const auto pos = area.getConstrainedPoint(point);
    note = 36 + juce::roundToInt(48.f * (pos.x - area.getX()) / juce::jmax(1.f, area.getWidth()));
    timbre = 1.f - (pos.y - area.getY()) / juce::jmax(1.f, area.getHeight());
    instrument.parameters.getParameter("tone")->setValueNotifyingHost(timbre);
    updatePitch();
    repaint();
}
void BirdsEditor::ScenePad::updatePitch() {
    if (!playing || note == soundingNote) return;
    if (soundingNote >= 0) instrument.keyboard.noteOff(1, soundingNote, 0.f);
    soundingNote = note;
    instrument.keyboard.noteOn(1, note, .86f);
}
void BirdsEditor::ScenePad::syncTone() {
    const auto value = instrument.parameters.getParameter("tone")->getValue();
    if (!playing && timbre != value) {
        timbre = value;
        repaint();
    }
}
bool BirdsEditor::ScenePad::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::spaceKey) {
        if (!playing) {
            begin();
            fromKeyboard = true;
            updatePitch();
            repaint();
        }
        return true;
    }
    const auto code = key.getKeyCode();
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) {
        note = juce::jlimit(36, 84, note + (code == juce::KeyPress::leftKey ? -1 : 1));
        updatePitch();
    } else if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) {
        timbre = juce::jlimit(0.f, 1.f, timbre + (code == juce::KeyPress::upKey ? .05f : -.05f));
        auto& param = *instrument.parameters.getParameter("tone");
        if (!playing) param.beginChangeGesture();
        param.setValueNotifyingHost(timbre);
        if (!playing) param.endChangeGesture();
    } else {
        return false;
    }
    repaint();
    return true;
}
bool BirdsEditor::ScenePad::keyStateChanged(bool isKeyDown) {
    if (fromKeyboard && !isKeyDown && !keyIsDown(juce::KeyPress::spaceKey)) {
        release();
        return true;
    }
    return false;
}
void BirdsEditor::ScenePad::release() {
    if (!playing) return;
    if (soundingNote >= 0) instrument.keyboard.noteOff(1, soundingNote, 0.f);
    soundingNote = -1;
    playing = fromKeyboard = false;
    instrument.parameters.getParameter("tone")->endChangeGesture();
    repaint();
}
void BirdsEditor::ScenePad::mouseUp(const juce::MouseEvent&) { if (!fromKeyboard) release(); }
void BirdsEditor::ScenePad::focusLost(FocusChangeType) { release(); repaint(); }
void BirdsEditor::ScenePad::focusGained(FocusChangeType) { repaint(); }
void BirdsEditor::ScenePad::visibilityChanged() { if (!isShowing()) release(); }

void BirdsEditor::ScenePad::paint(juce::Graphics& g) {
    const auto box = getLocalBounds().toFloat().reduced(.7f);
    const auto grid = field();
    g.setGradientFill({juce::Colour(0xff363a43), box.getTopLeft(), deep, box.getBottomRight(), false});
    g.fillRoundedRectangle(box, 5.f);
    g.setColour(hasKeyboardFocus(false) ? accent : rule);
    g.drawRoundedRectangle(box, 5.f, hasKeyboardFocus(false) ? 2.f : 1.f);
    auto labels = getLocalBounds().reduced(10, 2);
    auto top = labels.removeFromTop(24);
    g.setColour(ink);
    g.setFont(caps(13.f));
    const auto start = rtl ? juce::Justification::centredRight : juce::Justification::centredLeft;
    const auto end = rtl ? juce::Justification::centredLeft : juce::Justification::centredRight;
    auto heading = rtl ? top.removeFromRight(top.getWidth() / 2) : top.removeFromLeft(top.getWidth() / 2);
    g.drawFittedText(panelTitle, heading, start, 1, .80f);
    g.setColour(muted);
    g.setFont(sans(12.f));
    g.drawFittedText(toneAxis, top, end, 1, .8f);

    g.setColour(deep.withAlpha(.5f));
    g.fillRect(grid);
    const auto xPosition = juce::jmap((note - 36) / 48.f, grid.getX(), grid.getRight());
    const auto yPosition = juce::jmap(1.f - timbre, grid.getY(), grid.getBottom());
    {
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(grid.toNearestInt());
        // Contours recede behind the linear note and timbre graduations.
        for (int i = -4; i <= 10; ++i) {
            const auto y = grid.getY() + grid.getHeight() * .14f * float(i);
            juce::Path ridge;
            ridge.startNewSubPath(grid.getX(), y + grid.getHeight() * .32f);
            ridge.cubicTo(grid.getX() + .44f * grid.getWidth(), y + grid.getHeight() * .52f,
                          grid.getRight() - .38f * grid.getWidth(), y - grid.getHeight() * .46f,
                          grid.getRight() + 4.f, y - grid.getHeight() * .08f);
            g.setColour(silverBlue.withAlpha(.12f));
            g.strokePath(ridge, juce::PathStrokeType(1.f));
        }
        g.setColour(muted.withAlpha(.20f));
        for (int i = 0; i <= 8; ++i) {
            const auto x = grid.getX() + grid.getWidth() * i / 8.f;
            g.drawLine(x, grid.getY(), x, grid.getBottom());
        }
        for (int i = 0; i <= 4; ++i) {
            const auto y = grid.getY() + grid.getHeight() * i / 4.f;
            g.drawLine(grid.getX(), y, grid.getRight(), y);
        }
        g.setColour(accent.withAlpha(playing ? .70f : .34f));
        g.drawLine(xPosition, grid.getY(), xPosition, grid.getBottom());
        g.drawLine(grid.getX(), yPosition, grid.getRight(), yPosition);
    }
    g.setColour(accent);
    g.drawEllipse(xPosition - 6.f, yPosition - 6.f, 12.f, 12.f, 1.8f);
    g.fillEllipse(xPosition - 2.f, yPosition - 2.f, 4.f, 4.f);
    auto bottom = labels.removeFromBottom(17);
    g.setColour(muted);
    auto values = rtl ? bottom.removeFromLeft(68) : bottom.removeFromRight(68);
    g.drawFittedText(noteAxis, bottom, start, 1, .8f);
    g.setColour(accent);
    const auto pitch = juce::MidiMessage::getMidiNoteName(note, true, true, middleCOctave);
    g.drawText(pitch + "  /  " + juce::String(juce::roundToInt(timbre * 100.f)) + "%",
               values, end);
}

BirdsEditor::BirdsEditor(BirdsProcessor& p, KeyState readKeyState, const dengueUpdates::Location& location)
    : AudioProcessorEditor(p), instrument(p),
      updates("birds", JucePlugin_VersionString, "https://licenciadodengue.com/dengue-birds/", BirdsData::updatecopy_json, BirdsData::updatecopy_jsonSize, location),
      pad(p, readKeyState),
      keyboard(p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard), names(p.speciesNames()) {
    look.setColour(juce::ComboBox::backgroundColourId, deep);
    look.setColour(juce::ComboBox::textColourId, ink);
    look.setColour(juce::ComboBox::arrowColourId, accent);
    look.setColour(juce::ComboBox::outlineColourId, rule);
    look.setColour(juce::ComboBox::focusedOutlineColourId, accent);
    look.setColour(juce::PopupMenu::backgroundColourId, deep);
    look.setColour(juce::PopupMenu::textColourId, ink);
    look.setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);
    look.setColour(juce::PopupMenu::highlightedTextColourId, deep);
    setLookAndFeel(&look);
    setOpaque(true);
    if (updates.supported()) addAndMakeVisible(updates);

    const auto addBrand = [this](size_t slot, const char* id, const char* name, const char* data, int bytes) {
        auto& mark = brandMarks[slot];
        mark.setComponentID(id);
        mark.setTitle(name);
        mark.setTooltip(name);
        mark.setImage(juce::ImageCache::getFromMemory(data, bytes));
        mark.setImagePlacement(juce::RectanglePlacement::centred);
        addAndMakeVisible(mark);
    };
    addBrand(0, "brand-studio", "Smegmo Company", BirdsData::studio_png, BirdsData::studio_pngSize);
    addBrand(1, "brand-licenciado", "Licenciado Dengue", BirdsData::brand_png, BirdsData::brand_pngSize);
    productTitle.setComponentID("product-title");
    productTitle.setTitle("Dengue Birds");
    addAndMakeVisible(productTitle);

    speciesLabel.setComponentID("species-label");
    languageLabel.setComponentID("language-label");
    scientific.setComponentID("scientific");
    styleLabel(speciesLabel, {}, caps(11.5f), muted);
    styleLabel(languageLabel, {}, caps(11.5f), muted);
    styleLabel(scientific, {}, juce::Font(juce::FontOptions(juce::Font::getDefaultSerifFontName(), 16.f,
                                                          juce::Font::italic)), ink);
    addAndMakeVisible(speciesLabel);
    addAndMakeVisible(languageLabel);
    addAndMakeVisible(scientific);
    addAndMakeVisible(scene);
    addAndMakeVisible(pad);
    addAndMakeVisible(species);
    addAndMakeVisible(languageSelector);
    species.setComponentID("species");
    languageSelector.setComponentID("language");
    languageSelector.setExplicitFocusOrder(1);
    species.setExplicitFocusOrder(2);
    pad.setExplicitFocusOrder(3);

    const auto& languages = BirdsLanguages::get();
    for (int i = 0; i < languages.count(); ++i) languageSelector.addItem(languages.at(i).nativeName, i + 1);
    languageSelector.onChange = [this] {
        const int index = languageSelector.getSelectedId() - 1;
        const auto& catalog = BirdsLanguages::get();
        if (!juce::isPositiveAndBelow(index, catalog.count())) return;
        instrument.setLanguage(catalog.at(index).route);
        applyLanguage(instrument.languageSelection());
    };

    // The bank order is stable. Zero is reserved for "no selection" by ComboBox.
    for (int i = 0; i < names.size(); ++i)
        species.addItem(names[i], i + 1);
    species.setEnabled(!names.isEmpty());
    speciesAttachment = std::make_unique<juce::ParameterAttachment>(*p.parameters.getParameter("species"),
        [this](float value) {
            const int index = juce::roundToInt(value);
            const auto id = juce::isPositiveAndBelow(index, names.size()) ? index + 1 : 0;
            species.setSelectedId(id, juce::dontSendNotification);
            refreshSpecies();
        });
    species.onChange = [this] {
        const int index = species.getSelectedId() - 1;
        if (index >= 0) speciesAttachment->setValueAsCompleteGesture(float(index));
        refreshSpecies();
    };

    static_assert(std::size(controls) == std::tuple_size_v<decltype(sliders)>);
    size_t section = 0;
    for (size_t i = 0; i < sliders.size(); ++i) {
        if (int(i) == sectionEnds[section]) ++section;
        const auto& control = controls[i];
        auto& slider = sliders[i];
        slider.configure(control.id, sectionColours[section]);
        slider.setExplicitFocusOrder(5 + int(i));
        addAndMakeVisible(slider);
        sliderAttachments[i] = std::make_unique<SliderAttachment>(p.parameters, control.id, slider);
        slider.textFromValueFunction = [seconds = control.seconds](double value) {
            if (!seconds) return juce::String(juce::roundToInt(value * 100.)) + "%";
            if (value < 1.) return juce::String(juce::roundToInt(value * 1000.)) + " ms";
            return juce::String(value, 2) + " s";
        };
        slider.valueFromTextFunction = [seconds = control.seconds](const juce::String& text) {
            const auto value = text.replaceCharacter(',', '.').getDoubleValue();
            if (!seconds) return value / 100.;
            return text.containsIgnoreCase("ms") ? value / 1000. : value;
        };
        slider.settle();
    }

    audition.setComponentID("preview");
    audition.setExplicitFocusOrder(4);
    audition.setColour(juce::TextButton::buttonColourId, accent);
    audition.setColour(juce::TextButton::textColourOffId, deep);
    audition.onStateChange = [this] {
        const auto down = audition.isDown();
        if (down != auditionHeld) {
            auditionHeld = down;
            instrument.previewNote(down);
        }
    };
    addAndMakeVisible(audition);

    keyboard.setOctaveForMiddleC(middleCOctave);
    keyboard.setAvailableRange(36, 96);
    keyboard.setLowestVisibleKey(36);
    keyboard.setComponentID("midi-keyboard");
    keyboard.setExplicitFocusOrder(18);
    keyboard.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, ink);
    keyboard.setColour(juce::MidiKeyboardComponent::blackNoteColourId, deep);
    keyboard.setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, rule);
    keyboard.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, accent.withAlpha(.87f));
    keyboard.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, lavender.withAlpha(.4f));
    keyboard.setColour(juce::MidiKeyboardComponent::textLabelColourId, deep);
    addAndMakeVisible(keyboard);

    speciesAttachment->sendInitialUpdate();
    applyLanguage(instrument.languageSelection());
    scene.setActivity(instrument.voiceActivity(), instrument.noteGeneration());
    setResizable(true, true);
    const int updateHeight = updates.supported() ? 45 : 0;
    setResizeLimits(620, 520 + updateHeight, 1500, 1050);
    setSize(936, 620 + updateHeight);
    startTimerHz(30);
}

BirdsEditor::~BirdsEditor() {
    stopTimer();
    pad.release();
    if (auditionHeld) instrument.previewNote(false);
    audition.onStateChange = nullptr;
    species.onChange = nullptr;
    languageSelector.onChange = nullptr;
    setLookAndFeel(nullptr);
}
void BirdsEditor::applyLanguage(int index) {
    if (localeIndex == index) return;
    const auto& catalog = BirdsLanguages::get();
    localeIndex = index;
    const auto& lang = catalog.at(index);
    const auto t = [&catalog, index](const char* key) { return catalog.text(index, key); };
    look.rtl = lang.rtl;
    updates.localize(lang.route, lang.rtl);
    const auto align = lang.rtl ? juce::Justification::centredRight : juce::Justification::centredLeft;
    speciesLabel.setText(t("species"), juce::dontSendNotification);
    languageLabel.setText(t("language"), juce::dontSendNotification);
    for (auto* label : {&speciesLabel, &languageLabel, &scientific}) label->setJustificationType(align);

    languageSelector.setTitle(languageLabel.getText());
    languageSelector.setTooltip(languageLabel.getText() + dot + lang.nativeName);
    languageSelector.setSelectedId(index + 1, juce::dontSendNotification);
    species.setTitle(speciesLabel.getText());
    species.setTextWhenNoChoicesAvailable(t("emptyBank"));
    species.setTextWhenNothingSelected(t("emptyBank"));
    const int selected = species.getSelectedId();
    for (int i = 0; i < names.size(); ++i)
        species.changeItemText(i + 1, localizedSpeciesName(instrument.speciesScientific(i), lang.route));
    species.setSelectedId(selected, juce::dontSendNotification);
    for (auto* box : {&languageSelector, &species}) {
        box->setJustificationType(align);
        box->sendLookAndFeelChange();
    }
    for (size_t i = 0; i < sections.size(); ++i) sectionNames[i] = t(sectionKeys[i]);
    const bool spanish = lang.route == "es" || lang.route == "es-ES";
    for (size_t i = 0; i < sliders.size(); ++i)
        sliders[i].setCopy(t(controls[i].id), t("faderHelp"), lang.rtl, spanish ? compactSpanish[i] : lang.route == "en" ? compactEnglish[i] : "");
    pad.setCopy(index);
    audition.setButtonText(t("preview"));
    audition.setTitle(t("preview"));
    audition.setDescription(t("previewHelp"));
    audition.setTooltip(t("previewHelp"));
    keyboard.setTitle(t("keyboard"));
    keyboard.setTooltip(t("keyboard"));
    displayedSpecies = -2;
    refreshSpecies();
    resized();
    repaint();
}
void BirdsEditor::refreshSpecies() {
    const auto index = species.getSelectedId() - 1;
    if (displayedSpecies == index) return;
    displayedSpecies = index;
    const auto valid = juce::isPositiveAndBelow(index, names.size());
    const auto latin = valid ? instrument.speciesScientific(index) : juce::String();
    const auto common = species.getText();
    scientific.setText(latin, juce::dontSendNotification);
    scientific.setTooltip(latin);
    scientific.setTitle(latin);
    const auto speciesInfo = (!valid || common == latin) ? common : common + dot + latin;
    species.setDescription(speciesInfo);
    species.setTooltip(speciesInfo.isEmpty() ? species.getTitle() : speciesInfo);
    scene.setTitle(common);
    scene.setDescription(latin);
    scene.setVisible(valid);
    pad.setEnabled(valid);
    audition.setEnabled(valid);
    if (valid) scene.setSpecies(latin, names[index]);
}
void BirdsEditor::timerCallback() {
    applyLanguage(instrument.languageSelection());
    refreshSpecies();
    instrument.syncKeyboardDisplay();
    scene.setActivity(instrument.voiceActivity(), instrument.noteGeneration());
    pad.syncTone();
    const auto now = juce::Time::getMillisecondCounterHiRes();
    for (auto& slider : sliders) slider.advance(now);
}
void BirdsEditor::paint(juce::Graphics& g) {
    paintChassis(g, getLocalBounds().toFloat());
    g.setColour(deep);
    g.fillRoundedRectangle(scene.getBounds().toFloat().expanded(2.f), 2.f);
    g.setColour(rule);
    g.drawRect(scene.getBounds().expanded(1), 1);
    const auto tray = rack.toFloat();
    g.setGradientFill({panel, tray.getTopLeft(), deep, tray.getBottomLeft(), false});
    g.fillRoundedRectangle(tray, 5.f);
    const bool compact = getWidth() < 760;
    g.setFont(caps(compact ? 10.f : 11.5f));
    for (size_t i = 0; i < sections.size(); ++i) {
        auto tab = sections[i].reduced(2, 0);
        const auto top = tab.removeFromTop(20);
        g.setColour(sectionColours[i]);
        g.fillRect(look.rtl ? top.getRight() - 2 : top.getX(), top.getY() + 7, 2, 7);
        auto field = look.rtl ? top.withTrimmedRight(5) : top.withTrimmedLeft(5);
        g.drawFittedText(sectionNames[i], field, look.rtl ? juce::Justification::centredRight
                                                         : juce::Justification::centredLeft, 1, .76f);
    }
}
void BirdsEditor::resized() {
    const bool compact = getWidth() < 760;
    const int gap = compact ? 7 : 10;
    auto body = getLocalBounds().reduced(compact ? 10 : 16, compact ? 8 : 12);
    if (updates.supported()) {
        updates.setBounds(body.removeFromBottom(updates.heightFor(body.getWidth())));
        body.removeFromBottom(gap);
    }
    auto header = body.removeFromTop(compact ? 64 : 72);
    auto fields = header.removeFromRight(juce::jlimit(304, 565, body.getWidth() * (compact ? 55 : 50) / 100));
    const int languageWidth = juce::jlimit(133, 203, fields.getWidth() * 44 / 100);
    auto localeField = look.rtl ? fields.removeFromLeft(languageWidth) : fields.removeFromRight(languageWidth);
    auto birdField = look.rtl ? fields.withTrimmedLeft(gap) : fields.withTrimmedRight(gap);
    languageLabel.setBounds(localeField.removeFromTop(16));
    languageSelector.setBounds(localeField.removeFromTop(compact ? 29 : 32));
    speciesLabel.setBounds(birdField.removeFromTop(16));
    species.setBounds(birdField.removeFromTop(compact ? 29 : 32));
    scientific.setBounds(birdField);

    const int iconSize = compact ? 36 : juce::jlimit(45, 58, header.getWidth() / 8);
    for (auto& mark : brandMarks) {
        auto slot = header.removeFromLeft(iconSize);
        mark.setBounds(slot.withSizeKeepingCentre(iconSize, iconSize));
        header.removeFromLeft(compact ? 3 : 6);
    }
    productTitle.setBounds(header.withTrimmedRight(gap));
    body.removeFromTop(gap);

    const auto keys = body.removeFromBottom(juce::jlimit(50, 83, getHeight() / 10));
    keyboard.setKeyWidth(juce::jmax(19.f, float(keys.getWidth()) / 36.f));
    keyboard.setBounds(keys);
    body.removeFromBottom(gap);
    rack = body.removeFromBottom(juce::jlimit(137, 209, getHeight() / 4));
    auto wells = rack.reduced(compact ? 3 : 6, 2);
    // Divide using the original width so a resized host doesn't accumulate rounding error.
    const int groupGap = compact ? 3 : 7;
    const int slots = wells.getWidth() - int(sections.size() - 1) * groupGap;
    int first = 0;
    for (size_t group = 0; group < sections.size(); ++group) {
        const int end = sectionEnds[group];
        const int left = wells.getX() + slots * first / int(sliders.size()) + int(group) * groupGap;
        const int right = wells.getX() + slots * end / int(sliders.size()) + int(group) * groupGap;
        const auto rowX = [this, wells](int a, int b) {
            return look.rtl ? wells.getX() + wells.getRight() - b : a;
        };
        sections[group] = {rowX(left, right), wells.getY(), right - left, wells.getHeight()};
        for (int i = first; i < end; ++i) {
            const int x = wells.getX() + slots * i / int(sliders.size()) + int(group) * groupGap;
            const int next = wells.getX() + slots * (i + 1) / int(sliders.size()) + int(group) * groupGap;
            sliders[size_t(i)].setBounds(rowX(x, next) + 1, wells.getY() + 20, next - x - 2, wells.getHeight() - 20);
        }
        first = end;
    }
    body.removeFromBottom(gap);
    const int sideWidth = juce::jlimit(176, 300, body.getWidth() * 25 / 100);
    auto side = look.rtl ? body.removeFromLeft(sideWidth) : body.removeFromRight(sideWidth);
    audition.setBounds(side.removeFromBottom(compact ? 28 : 32));
    side.removeFromBottom(compact ? 4 : 6);
    pad.setBounds(side);
    if (look.rtl) body.removeFromLeft(gap);
    else body.removeFromRight(gap);
    scene.setBounds(body);
}
