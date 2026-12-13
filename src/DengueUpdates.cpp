#include "DengueUpdates.h"
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif JUCE_MAC
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#elif JUCE_LINUX
#include <unistd.h>
#endif

namespace dengueUpdates {
namespace {
constexpr double sixHoursMs = 6.0 * 60.0 * 60.0 * 1000.0;
#if JUCE_WINDOWS
constexpr auto platform = "windows-x64";
constexpr auto helperName = "DengueUpdate.exe";
#elif JUCE_LINUX
constexpr auto platform = "linux-x64";
constexpr auto helperName = "dengue-update.py";
#elif JUCE_MAC
#if JUCE_ARM
constexpr auto platform = "macos-arm64";
#else
constexpr auto platform = "macos-x86_64";
#endif
constexpr auto helperName = "DengueUpdate";
#endif

juce::File getHelper(const juce::File& running)
{
#if JUCE_MAC
    if (running.getParentDirectory().getFileName() == "MacOS")
        return running.getParentDirectory().getSiblingFile("Helpers").getChildFile(helperName);
    return {};
#elif (JUCE_WINDOWS || JUCE_LINUX) && (JUCE_INTEL && JUCE_64BIT)
    if (running.getParentDirectory().getParentDirectory().getFileName() == "Contents")
        return running.getParentDirectory().getSiblingFile("Resources").getChildFile(helperName);
    return running.getSiblingFile(helperName);
#else
    juce::ignoreUnused(running);
    return {};
#endif
}

juce::File getDirectory(const juce::String& product)
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Licenciado Dengue").getChildFile("updates").getChildFile(product);
}

juce::String executableHeading()
{
    return juce::File::getSpecialLocation(juce::File::hostApplicationPath).getFileNameWithoutExtension();
}
} // namespace

Location Location::installed(const char* product)
{
#if JUCE_MAC
    // JUCE's application path can denote the DAW. Use a symbol in this loaded bundle.
    Dl_info image {};
    if (dladdr(reinterpret_cast<const void*>(&getHelper), &image) == 0 || image.dli_fname == nullptr)
        return {{}, getDirectory(product)};
    const auto binary = juce::File(juce::String::fromUTF8(image.dli_fname));
    return {binary, getDirectory(product)};
#else
    return {juce::File::getSpecialLocation(juce::File::currentApplicationFile), getDirectory(product)};
#endif
}

Panel::Panel(const char* productId, const char* installedVersion, const char* page, const char* copy, int copySize,
             const Location& location, std::function<double()> timeSource)
    : onDownload(std::mem_fn(&juce::URL::launchInDefaultBrowser)),
      product(productId), version(installedVersion), website(page),
      running(location.module), directory(location.preferences), consent(directory.getChildFile("automatic")),
      helper(getHelper(running)), catalog(juce::JSON::parse(juce::String::fromUTF8(copy, copySize))),
      clock(std::move(timeSource))
{
    setComponentID("desktop-updates");
    automatic.setComponentID("automatic-updates");
    download.setComponentID("download-update");
    status.setComponentID("update-status");
    addAndMakeVisible(automatic);
    addChildComponent(download);
    addChildComponent(status);
    automatic.setToggleState(consent.loadFileAsString() == "1", juce::dontSendNotification);
    automatic.onClick = [this] {
        directory.createDirectory();
        if (!directory.isDirectory() || consent.isDirectory() ||
            !consent.replaceWithText(automatic.getToggleState() ? "1" : "0", false, false, "\n"))
            automatic.setToggleState(consent.loadFileAsString() == "1", juce::dontSendNotification);
        if (automatic.getToggleState())
            nextCheck = 0.0;
    };
    download.onClick = [this] { onDownload(website); };
    status.setMinimumHorizontalScale(0.7f);
    if (supported())
        startTimer(250);
}

void Panel::localize(const juce::String& locale, bool rtl, float textScale)
{
    words = catalog[juce::Identifier(locale)];
    rightToLeft = rtl;
    scale = textScale;
    const auto text = words["automatic"].toString();
    automatic.setButtonText(text);
    automatic.setTitle(text);
    status.setFont(juce::Font(juce::FontOptions(15.0f * scale)));
    refresh();
    resized();
}

int Panel::heightFor(int width) const
{
    const int row = juce::roundToInt(35.0f * scale);
    return width >= 540 && scale <= 1.0f ? row : row * 2;
}

void Panel::resized()
{
    auto bounds = getLocalBounds();
    if (bounds.getWidth() >= 540 && scale <= 1.0f) {
        automatic.setBounds(rightToLeft ? bounds.removeFromRight(bounds.getWidth() / 2)
                                        : bounds.removeFromLeft(bounds.getWidth() / 2));
    } else {
        automatic.setBounds(bounds.removeFromTop(bounds.getHeight() / 2));
    }
    status.setBounds(bounds.reduced(4, 1));
    download.setBounds(bounds.reduced(4, 1));
}

void Panel::paintOverChildren(juce::Graphics& graphics)
{
    if (automatic.hasKeyboardFocus(false)) {
        graphics.setColour(findColour(juce::Label::textColourId));
        graphics.drawRoundedRectangle(automatic.getBounds().toFloat().reduced(1), 3.0f, 1.0f);
    }
}

void Panel::refresh()
{
    const bool ready = state == "ready";
    const bool available = !ready && offeredVersion.isNotEmpty();
    status.setVisible(ready);
    download.setVisible(available);
    status.setText(words["close"].toString() + " " + executableHeading() + juce::String::fromUTF8(u8" · v") + offeredVersion, juce::dontSendNotification);
    status.setTitle(status.getText());
    status.setJustificationType(rightToLeft ? juce::Justification::centredRight : juce::Justification::centredLeft);
    const auto action = words["download"].toString() + juce::String::fromUTF8(u8" · v") + offeredVersion;
    download.setButtonText(action);
    download.setTitle(action);
    download.setTooltip(action);
}

void Panel::timerCallback()
{
    automatic.setToggleState(consent.loadFileAsString() == "1", juce::dontSendNotification);
    if (result.existsAsFile()) {
        const auto text = result.loadFileAsString();
        if (text != lastResult) {
            lastResult = text;
            const auto lines = juce::StringArray::fromLines(text);
            if (lines[0] != "offline") {
                state = lines[0];
                offeredVersion = lines[1];
                refresh();
            }
        }
    }
    if (!child.isRunning() && clock() >= nextCheck)
        start();
}

void Panel::start()
{
#if JUCE_WINDOWS || JUCE_LINUX || JUCE_MAC
    nextCheck = clock() + sixHoursMs;
    directory.createDirectory();
    if (!directory.isDirectory())
        return;
    result.deleteFile();
    lastResult.clear();
    result = directory.getChildFile("check-" + juce::Uuid().toString() + ".txt");
    juce::StringArray args;
 #if JUCE_WINDOWS
    // Run outside the installation so the helper cannot hold its directory open.
    const auto localHelper = directory.getChildFile("DengueUpdate-" + version + ".exe");
    if (!localHelper.existsAsFile() && !helper.copyFileTo(localHelper))
        return;
    args.add(localHelper.getFullPathName());
    const auto pid = GetCurrentProcessId();
 #elif JUCE_MAC
    const auto localHelper = directory.getChildFile("DengueUpdate-" + version + "-" + platform);
    if (localHelper.isSymbolicLink())
        return;
    if (!localHelper.existsAsFile()) {
        juce::TemporaryFile draft(localHelper);
        const auto temp = draft.getFile();
        if (!helper.copyFileTo(temp) ||
            chmod(temp.getFullPathName().toRawUTF8(), S_IRUSR | S_IWUSR | S_IXUSR) != 0 ||
            !draft.overwriteTargetFileWithTemporary())
            return;
    }
    args.add(localHelper.getFullPathName());
    const auto pid = getpid();
 #else
    args.add("/usr/bin/python3");
    args.add("-I");
    args.add(helper.getFullPathName());
    const auto pid = getpid();
 #endif
    args.addArray({product, platform, version, running.getFullPathName(), juce::String(static_cast<juce::int64>(pid)),
                   consent.getFullPathName(), result.getFullPathName()});
    child.start(args, 0);
#endif
}

} // namespace dengueUpdates
