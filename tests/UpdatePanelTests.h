#pragma once

#include "DengueUpdates.h"
#include <stdexcept>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #ifdef small
  #undef small
 #endif
#endif

namespace updateTests {

inline bool receiveWorkerArguments(int argc, char** argv)
{
    if (argc != 8 || juce::String(argv[1]) != "test-updates")
        return false;
    const juce::File result(juce::String::fromUTF8(argv[7]));
    const auto fixture = result.getSiblingFile("fake-release").loadFileAsString();
    juce::Thread::sleep(360);
    if (!result.replaceWithText(fixture))
        throw std::runtime_error("Cannot write simulated update result");
    return true;
}

inline void capture(juce::Component& screen, const juce::String& name)
{
    const auto directory = juce::SystemStats::getEnvironmentVariable("DENGUE_UPDATE_SNAPSHOTS", {});
    if (directory.isEmpty())
        return;
    const juce::File target(directory);
    if (!target.createDirectory().wasOk())
        throw std::runtime_error("Cannot create test screenshot directory");
    const auto file = target.getChildFile(name + ".png");
    auto output = file.createOutputStream();
    const auto image = screen.createComponentSnapshot(screen.getLocalBounds());
    if (output == nullptr || !output->setPosition(0) || output->truncate().failed() ||
        !juce::PNGImageFormat().writeImageToStream(image, *output))
        throw std::runtime_error("Cannot capture the current editor");
}

inline void run(const std::function<void(const dengueUpdates::Location&)>& verifyEditor)
{
    const auto check = [](bool condition, const char* message) {
        if (!condition)
            throw std::runtime_error(message);
    };
    const juce::File sandbox = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("dengue-qa-" + juce::Uuid().toString());
    const auto state = sandbox.getChildFile("preferences");
    const auto display = sandbox.getChildFile("plug/Contents");
    const auto resources = display.getChildFile("Resources");
#if JUCE_MAC
    const auto module = display.getChildFile("MacOS/test");
#else
    const auto module = display.getChildFile("native/test");
#endif
    check(module.getParentDirectory().createDirectory().wasOk(), "Create test installation");
    check(resources.createDirectory().wasOk() && state.createDirectory().wasOk(), "Create private test folders");
    check(state.getChildFile("fake-release").replaceWithText("available\n0.9.0\n"), "Write feed fixture");

    constexpr char copy[] = R"({"en":{"automatic":"Update automatically","download":"Download","close":"Close"},"ar":{"automatic":"التحديث تلقائيًا","download":"تنزيل","close":"إغلاق"}})";
    constexpr auto page = "https://licenciadodengue.com/dengue-power/";
    double now = 0.0;
    bool clicked = false;

    {
        dengueUpdates::Panel unavailable("test-updates", "0.8.0", page, copy, int(sizeof(copy) - 1),
                                         {module, state}, [&] { return now; });
        check(!unavailable.supported(), "Unpackaged editor has no updater");
    }
#if JUCE_WINDOWS
    const auto executable = juce::File::getSpecialLocation(juce::File::hostApplicationPath);
    check(executable.copyFileTo(resources.getChildFile("DengueUpdate.exe")), "Stage real child-process fixture");
#elif JUCE_MAC
    const auto directory = display.getChildFile("Helpers");
    check(directory.createDirectory().wasOk(), "Create native helper directory");
    const auto script = directory.getChildFile("DengueUpdate");
    const auto fixture = R"(#!/bin/sh
sleep 0.36
cp "$(dirname "$7")/fake-release" "$7.tmp" && mv "$7.tmp" "$7"
)";
    check(script.replaceWithText(fixture, false, false, "\n"), "Stage macOS child-process fixture");
#elif JUCE_LINUX
    const auto script = resources.getChildFile("dengue-update.py");
    check(script.replaceWithText("from pathlib import Path\nimport sys, time\ntime.sleep(0.36)\nout = Path(sys.argv[-1])\nout.write_text(out.with_name('fake-release').read_text())\n"),
          "Stage Linux child-process fixture");
#endif

    {
        dengueUpdates::Panel panel("test-updates", "0.8.0", page, copy, int(sizeof(copy) - 1),
                                   {module, state}, [&] { return now; });
        check(panel.supported(), "Bundled editor enables updates");
        panel.onDownload = [&](const auto& url) { clicked = url.toString(false) == page; };
        auto& automatic = *dynamic_cast<juce::ToggleButton*>(panel.findChildWithID("automatic-updates"));
        auto& download = *dynamic_cast<juce::TextButton*>(panel.findChildWithID("download-update"));
        auto& status = *dynamic_cast<juce::Label*>(panel.findChildWithID("update-status"));
        panel.localize("en", false);
        panel.setSize(800, panel.heightFor(800));
        check(automatic.getBounds().getX() == 0 && automatic.getTitle() == "Update automatically",
              "Standard checkbox label and order");
        check(!automatic.getToggleState() && !download.isVisible(), "Opt-in starts disabled");
        const auto wait = [&](auto done) {
            for (int i = 0; i < 80; ++i) {
                juce::Thread::sleep(30);
                juce::Timer::callPendingTimersSynchronously();
                if (done())
                    return;
            }
            throw std::runtime_error("Update worker did not reach the expected state");
        };
        wait([&] { return download.isVisible(); });
        check(download.getTitle().contains("0.9.0"), "Available update shows its version");
        download.onClick();
        check(clicked, "Download opens the official page");

        panel.localize("ar", true);
        panel.setSize(800, panel.heightFor(800));
        check(automatic.getBounds().getX() >= 400, "Wide RTL checkbox is on the leading side");
        panel.localize("ar", true, 2.0f);
        panel.setSize(800, panel.heightFor(800));
        panel.setSize(360, panel.heightFor(360));
        check(automatic.getBounds().getBottom() <= download.getBounds().getY(),
              "Compact scaled controls remain grouped and avoid overlap");
        check(state.getChildFile("fake-release").replaceWithText("ready\n0.9.0\n"), "Write staged fixture");
        automatic.setToggleState(true, juce::dontSendNotification);
        automatic.onClick();
        check(state.getChildFile("automatic").loadFileAsString() == "1", "Persist explicit opt-in");
        wait([&] { return status.isVisible(); });
        check(!download.isVisible(), "Prepared update prompts closing the application");

        automatic.setToggleState(false, juce::dontSendNotification);
        automatic.onClick();
        check(state.getChildFile("automatic").loadFileAsString() == "0", "Persist opt-out");
        check(state.getChildFile("fake-release").replaceWithText("offline\n\n"), "Write network failure fixture");
        now += 6 * 60 * 60 * 1000;
        wait([&] {
            for (const auto& result : state.findChildFiles(juce::File::findFiles, false, "check-*.txt"))
                if (result.loadFileAsString().startsWith("offline")) return true;
            return false;
        });
        check(status.isVisible(), "Connection failures preserve the last confirmed state");
        check(state.getChildFile("fake-release").replaceWithText("current\n\n"), "Write current fixture");
        now += 6 * 60 * 60 * 1000;
        wait([&] { return !status.isVisible(); });
        check(!download.isVisible(), "Retry with current version clears the prompt");

        check(state.getChildFile("automatic").deleteFile(), "Clear only the test preference");
        check(state.getChildFile("automatic").createDirectory().wasOk(), "Simulate nonwritable preference");
        automatic.setToggleState(true, juce::dontSendNotification);
        automatic.onClick();
        check(!automatic.getToggleState(), "A write failure must not appear opted in");
        check(state.getChildFile("automatic").deleteFile(), "Remove the preference fixture");
        {
            panel.addToDesktop(juce::ComponentPeer::windowIsTemporary);
            panel.setVisible(true);
            panel.toFront(true);
            auto* peer = panel.getPeer();
            check(peer != nullptr, "Attach update controls to a native test window");
            peer->handleFocusGain();
            automatic.grabKeyboardFocus();
            check(automatic.hasKeyboardFocus(false), "The update checkbox accepts native keyboard focus");
            juce::Image image(juce::Image::ARGB, panel.getWidth(), panel.getHeight(), true);
            juce::Graphics graphics(image);
            panel.paintOverChildren(graphics);
            automatic.giveAwayKeyboardFocus();
            panel.removeFromDesktop();
        }
        juce::Image image(juce::Image::ARGB, panel.getWidth(), panel.getHeight(), true);
        juce::Graphics graphics(image);
        panel.paintOverChildren(graphics);
    }
    const auto locked = sandbox.getChildFile("file-not-a-directory");
    check(locked.replaceWithText("fixture"), "Create read-only-path fixture");
    {
        dengueUpdates::Panel panel("test-updates", "0.8.0", page, copy, int(sizeof(copy) - 1),
                                   {module, locked}, [&] { return now; });
        auto& automatic = *dynamic_cast<juce::ToggleButton*>(panel.findChildWithID("automatic-updates"));
        automatic.setToggleState(true, juce::dontSendNotification);
        automatic.onClick();
        check(!automatic.getToggleState(), "Unavailable setting directory cannot enable updates");
        juce::Thread::sleep(270);
        juce::Timer::callPendingTimersSynchronously();
    }
#if JUCE_WINDOWS
    {
        const auto area = sandbox.getChildFile("fail-copy");
        check(area.createDirectory().wasOk(), "Create helper-copy fixture");
        dengueUpdates::Panel panel("test-updates", "0.8.0", page, copy, int(sizeof(copy) - 1),
                                   {module, area}, [&] { return now; });
        const auto helper = resources.getChildFile("DengueUpdate.exe");
        const auto saved = helper.getSiblingFile("fixture-backup.exe");
        check(helper.moveFileTo(saved), "Simulate removed packaged helper");
        juce::Thread::sleep(270);
        juce::Timer::callPendingTimersSynchronously();
        check(saved.moveFileTo(helper), "Restore local fixture");
        check(area.getNumberOfChildFiles(juce::File::findFiles, "*.txt") == 0, "Failed helper copy does not launch another process");
    }
#endif
    {
#if JUCE_WINDOWS
        const auto config = sandbox.getChildFile("locked-file");
        check(config.createDirectory().wasOk(), "Create preference lock fixture");
        const auto selection = config.getChildFile("automatic");
        check(selection.replaceWithText("0"), "Write unlocked preference fixture");
        const auto handle = CreateFileW(selection.getFullPathName().toWideCharPointer(), GENERIC_READ,
                                        FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(handle != INVALID_HANDLE_VALUE, "Lock test preference against replacement");
#elif JUCE_MAC
        const auto config = sandbox.getChildFile("not-a-config-directory");
        check(config.replaceWithText("fixture"), "Use a read-only preference path inside the sandbox");
#else
        // Procfs refuses arbitrary file creation even in a root-owned test container.
        const juce::File config("/proc");
#endif
        dengueUpdates::Panel panel("test-updates", "0.8.0", page, copy, int(sizeof(copy) - 1),
                                   {module, config}, [&] { return now; });
        auto& automatic = *dynamic_cast<juce::ToggleButton*>(panel.findChildWithID("automatic-updates"));
        automatic.setToggleState(true, juce::dontSendNotification);
        automatic.onClick();
#if JUCE_WINDOWS
        CloseHandle(handle);
#endif
        check(!automatic.getToggleState(), "A failed atomic preference write restores the previous value");
    }
    verifyEditor({module, state});
    check(sandbox.deleteRecursively(), "Remove owned updater fixture");
}

} // namespace updateTests
