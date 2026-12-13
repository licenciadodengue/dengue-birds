#pragma once

#include "BirdScene.h"
#include "BirdsProcessor.h"
#include <stdexcept>

// Exercise the live processor -> editor timer -> renderer path using the same
// MIDI buffer a VST3 host supplies. The component is never driven directly.
inline void validateVoiceDrivenScene(BirdsProcessor& processor, juce::AudioProcessorEditor& editor) {
    BirdScene* scene=nullptr;
    for (auto* child : editor.getChildren())
        if (auto* candidate=dynamic_cast<BirdScene*>(child)) scene=candidate;
    if (!scene) throw std::runtime_error("Missing native bird scene");

    auto snapshot=[&] { return scene->createComponentSnapshot(scene->getLocalBounds(),true,1.f); };
    auto pixelsChanged=[](const juce::Image& a,const juce::Image& b) {
        juce::Image::BitmapData before(a,juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData after(b,juce::Image::BitmapData::readOnly);
        int changed=0;
        for(int y=0;y<before.height;y+=2)
            for(int x=0;x<before.width;x+=2)
                changed+=before.getPixelColour(x,y)!=after.getPixelColour(x,y);
        return changed;
    };
    auto tick=[&] {
        juce::Thread::sleep(48);
        juce::Timer::callPendingTimersSynchronously();
    };
    auto save=[&](const juce::Image& image,const juce::String& name) {
        const auto folder=juce::File::getCurrentWorkingDirectory().getChildFile("work/model-qa/voice-motion");
        if (folder.createDirectory().failed()) throw std::runtime_error("Cannot create motion evidence directory");
        juce::FileOutputStream output(folder.getChildFile(name+".png"));
        if (!output.openedOk() || !output.setPosition(0) || output.truncate().failed()
            || !juce::PNGImageFormat().writeImageToStream(image,output))
            throw std::runtime_error("Cannot write native motion snapshot");
    };

    constexpr int blockSize=256;
    processor.prepareToPlay(48000,blockSize);
    auto& selector=*processor.parameters.getParameter("species");
    const float savedSelection=selector.getValue();
    juce::AudioBuffer<float> audio(2,blockSize);
    juce::MidiBuffer midi;
    auto audioAndFrame=[&] {
        for(int n=0;n<9;++n) {
            audio.clear();
            processor.processBlock(audio,midi);
        }
        tick();
    };
    struct Specimen {const char* latin;const char* shortName;};
    for(const auto& specimen : {Specimen{"Ramphastos toco","toucan"},Specimen{"Rhea americana","rhea"},
                                Specimen{"Spheniscus magellanicus","penguin"}}) {
        int index=0;
        while(index<processor.speciesNames().size() && processor.speciesScientific(index)!=specimen.latin) ++index;
        if(index==processor.speciesNames().size()) throw std::runtime_error("Required species missing in scene test");
        selector.setValueNotifyingHost(selector.convertTo0to1(float(index)));
        tick();
        auto resting=snapshot();
        tick();
        if(pixelsChanged(resting,snapshot())) throw std::runtime_error("Editor bird moved during silent MIDI buffer");

        const juce::String label(specimen.shortName);
        if(label=="penguin") processor.previewNote(true);
        else if(label=="rhea") processor.keyboard.noteOn(1,72,.83f);
        else midi.addEvent(juce::MidiMessage::noteOn(9,67,juce::uint8(105)),12);
        for(int i=0;i<3;++i) audioAndFrame();
        if(processor.voiceActivity()<.9f) throw std::runtime_error("Voice gate failed to follow accepted note");
        auto sounding=snapshot();
        if(pixelsChanged(resting,sounding)<120)
            throw std::runtime_error("Active host or UI note failed to animate bird scene");
        audioAndFrame();
        if(pixelsChanged(sounding,snapshot())<30) throw std::runtime_error("Held note froze the actual scene");
        save(resting,label+"-rest");save(sounding,label+"-sounding");

        if(label=="penguin") processor.previewNote(false);
        else if(label=="rhea") processor.keyboard.noteOff(1,72,0.f);
        else midi.addEvent(juce::MidiMessage::noteOff(9,67),21);
        for(int i=0;i<14;++i) audioAndFrame();
        if(processor.voiceActivity()!=0 || pixelsChanged(resting,snapshot())!=0)
            throw std::runtime_error("Released voice did not restore the exact idle scene");
    }
    selector.setValueNotifyingHost(savedSelection);
    processor.releaseResources();
}
