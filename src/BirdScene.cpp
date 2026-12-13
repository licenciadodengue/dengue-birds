#include "BirdScene.h"
#include "BirdRender.h"
#include <cstring>

namespace {
using birds3d::Form;
using birds3d::Profile;
juce::Colour rgb(juce::uint32 colour) { return juce::Colour(0xff000000u | colour); }

enum class Habitat { woodland, lake, coast, grassland };
Habitat habitatFor(const Profile* profile) {
    if (!profile) return Habitat::woodland;
    switch (profile->form) {
        case Form::penguin: case Form::petrel: return Habitat::coast;
        case Form::flamingo: case Form::ibis: case Form::lapwing: case Form::shorebird:
        case Form::crane: case Form::goose: case Form::swan: case Form::darter: return Habitat::lake;
        case Form::rhea: case Form::turkey: case Form::peacock: case Form::pipit:
        case Form::sparrow: case Form::nightjar: return Habitat::grassland;
        default: return Habitat::woodland;
    }
}

struct Palette {
    juce::uint32 sky, horizon, ridge, forest, nearTrees, field, shadow;
};
Palette palette(Habitat habitat) {
    constexpr std::array<Palette, 4> palettes {{
        {0x85b5aa,0xeadcad,0x9aafa0,0x75978a,0x416f60,0x8ba381,0x3d6357},
        {0xaccbd0,0xf6d6ab,0xa5aaa1,0x7f9b95,0x657f70,0x9bb9b4,0x4d7372},
        {0xabc6d0,0xecdfc4,0xa7b1b4,0x8c9c9b,0x74837b,0xb2b4a7,0x656f6f},
        {0x9dbcb5,0xf5dcad,0xb7b49c,0x9ca389,0x808d69,0xc4b386,0x6f7756},
    }};
    return palettes[static_cast<std::size_t>(habitat)];
}

// Deterministic sampling prevents repeated diagonal rows of reeds and wavelets.
float scatter(unsigned seed) {
    seed = (seed ^ (seed >> 16)) * 0x7feb352du;
    seed = (seed ^ (seed >> 15)) * 0x846ca68bu;
    return float((seed ^ (seed >> 16)) >> 8) / 16777216.f;
}

void ridge(juce::Graphics& g,float width,float height,float base,float relief,
           float offset,juce::Colour colour) {
    juce::Path path;
    path.startNewSubPath(-1.f,height+1.f);
    for(int i=0;i<=100;++i) {
        const float x=i*.01f;
        const float ridgeLine=.45f*std::sin(x*9.f+offset)+.25f*std::sin(x*21.f+.8f*offset)
                             +.10f*std::sin(x*37.f+1.7f*offset)+.05f*std::sin(x*87.f+offset);
        path.lineTo(x*(width+2.f)-1.f,height*(base+relief*ridgeLine));
    }
    path.lineTo(width+1.f,height+1.f);
    path.closeSubPath();
    g.setColour(colour);
    g.fillPath(path);
}

void branch(juce::Graphics& g,float width,float height) {
    // This taper crosses the projected feet at rest and recedes behind the
    // body as the wings open. A fork, bark and leaves locate it in depth.
    auto b=[&](float x,float y){return juce::Point<float>(x*width,y*height);};
    juce::Path wood;
    wood.startNewSubPath(b(-.02f,.932f));
    wood.cubicTo(b(.17f,.874f),b(.31f,.768f),b(.50f,.779f));
    wood.quadraticTo(b(.585f,.773f),b(.654f,.739f));
    wood.quadraticTo(b(.588f,.80f),b(.50f,.805f));
    wood.cubicTo(b(.32f,.794f),b(.16f,.95f),b(-.02f,1.0f));
    wood.closeSubPath();
    g.setColour(rgb(0x5d6450));g.fillPath(wood);
    juce::Path grain;
    grain.startNewSubPath(b(-.02f,.951f));
    grain.cubicTo(b(.18f,.904f),b(.32f,.775f),b(.495f,.785f));
    g.setColour(rgb(0xa29671));g.strokePath(grain,juce::PathStrokeType(1.5f));
    for(int i=0;i<5;++i) {
        const float x=.05f+.019f*i,y=.923f-.008f*i;
        g.setColour(rgb(0x667154));
        g.drawLine(x*width,y*height,(x-.022f)*width,(y-.102f)*height,1.5f);
        g.fillEllipse((x-.041f)*width,(y-.112f)*height,.028f*width,.021f*height);
    }
}

void landscape(juce::Graphics& g,int w,int h,Habitat habitat) {
    const auto p=palette(habitat);
    const float width=float(w),height=float(h);
    const bool wood=habitat==Habitat::woodland;
    const bool water=habitat==Habitat::lake||habitat==Habitat::coast;
    juce::ColourGradient sky(rgb(p.sky),0,0,rgb(p.horizon),width*.68f,height*.8f,false);
    sky.addColour(.68,rgb(p.horizon).interpolatedWith(rgb(p.sky),.26f));
    g.setGradientFill(sky);g.fillAll();

    const auto sun=juce::Point<float>(width*.76f,height*.22f);
    const float radius=std::min(width*.08f,height*.13f);
    juce::ColourGradient light(rgb(0xf9e3ad).withAlpha(.75f),sun,
                               rgb(0xf9e3ad).withAlpha(0.f),sun.translated(radius*2.9f,0.f),true);
    g.setGradientFill(light);
    g.fillEllipse(sun.x-3.f*radius,sun.y-3.f*radius,6.f*radius,6.f*radius);
    g.setColour(rgb(0xf7dfa8));g.fillEllipse(sun.x-radius,sun.y-radius,2.f*radius,2.f*radius);
    for(int i=0;i<6;++i) {
        const float x=std::fmod(.19f+.31f*i,1.f)*width;
        const float y=(.12f+.047f*(i%3))*height;
        juce::Path vapour;
        vapour.startNewSubPath(x-width*.08f,y);
        vapour.quadraticTo(x,y-.014f*height,x+.13f*width,y);
        vapour.quadraticTo(x,y+.006f*height,x-.08f*width,y);
        g.setColour(rgb(0xf3ead2).withAlpha(.33f));g.fillPath(vapour);
    }

    ridge(g,width,height,.53f,.17f,3.8f,rgb(p.ridge));
    ridge(g,width,height,.63f,.105f,.5f,rgb(p.forest));
    ridge(g,width,height,.69f,.073f,3.f,rgb(p.nearTrees));
    if(habitat!=Habitat::coast) {
        // Small, low-contrast trees mass along the distant shore. Overlapping
        // groups in the foreground are larger and darker than these trees.
        for(unsigned i=1;i<=89;++i) {
            const float t=scatter(i+299u), x=t*width;
            const float y=height*(.713f+.004f*scatter(i+113u));
            const float density=.52f+.48f*std::sin(t*21.f+2.1f);
            const float size=height*(wood?.058f:.026f)*density*(.55f+.55f*scatter(i));
            g.setColour(rgb(p.nearTrees).interpolatedWith(rgb(p.forest),.37f*scatter(i+97u)));
            juce::Path canopy;
            canopy.startNewSubPath(x-size*1.15f,y);
            canopy.quadraticTo(x-size*.94f,y-size*.76f,x-size*.56f,y-size*.61f);
            canopy.quadraticTo(x-size*.24f,y-size*1.19f,x+size*.19f,y-size*.73f);
            canopy.quadraticTo(x+size*.70f,y-size*.87f,x+size*1.05f,y);
            canopy.closeSubPath();
            g.fillPath(canopy);
        }
    }

    const float shore=height*.71f;
    juce::ColourGradient field(rgb(p.field).interpolatedWith(rgb(p.horizon),.20f),0,shore,
                               rgb(p.field).interpolatedWith(rgb(p.shadow),.27f),width*.16f,height,false);
    g.setGradientFill(field);
    g.fillRect(0.f,shore,width,height-shore);
    if(water) {
        juce::Path spit;
        spit.startNewSubPath(0,shore+height*.035f);
        spit.quadraticTo(width*.15f,shore,width*.38f,shore+height*.014f);
        spit.quadraticTo(width*.21f,shore+height*.036f,0,shore+height*.056f);
        g.setColour(rgb(p.nearTrees).withAlpha(.57f));g.fillPath(spit);
        for(int i=0;i<42;++i) {
            const float t=float(i)/42.f, y=shore+height*.29f*t;
            const float x=scatter(unsigned(i)+715u)*width;
            const float len=width*(.006f+.032f*t)*(.65f+.55f*scatter(unsigned(i)+23u));
            g.setColour((i%3==0?rgb(p.shadow):rgb(p.horizon)).withAlpha(.50f-.2f*t));
            g.drawLine(x-len*.5f,y,x+len*.5f,y,.65f+1.15f*t);
        }
        if(habitat==Habitat::coast) {
            // A stony foreshore gives the penguin solid footing at the waterline.
            ridge(g,width,height,.80f,.042f,3.7f,rgb(p.field));
            for(int i=0;i<34;++i) {
                const float x=scatter(unsigned(i)+307u)*width,y=height*(.83f+.17f*scatter(unsigned(i)+157u));
                g.setColour(rgb(i%2?p.shadow:p.horizon).withAlpha(.36f));
                g.fillEllipse(x,y,width*(.006f+.002f*(i%5)),height*.005f);
            }
        }
    } else {
        ridge(g,width,height,.82f,.072f,5.3f,rgb(p.field));
        for(int i=0;i<64;++i) {
            const float x=scatter(unsigned(i)+46u)*width,y=height*(.79f+.24f*scatter(unsigned(i)+367u));
            const float blade=height*(.009f+.015f*std::fmod(i*.21f,1.f));
            g.setColour(rgb(p.shadow).withAlpha(.21f));
            g.drawLine(x,y,x+blade*.55f,y-blade,1.f);
        }
    }
    if(wood) branch(g,width,height);
    if(habitat!=Habitat::coast) {
        g.setColour(rgb(p.shadow).withAlpha(.89f));
        for(int i=0;i<21;++i) {
            const float t=float(i%11)/11.f;
            const float x=width*(i<11?t*.09f:1.f-t*.098f);
            const float blade=height*(.06f+.089f*(.50f+.50f*std::sin(i*5.13f)));
            juce::Path leaf;
            leaf.startNewSubPath(x-1.2f,height);
            leaf.quadraticTo(x+.012f*width,height-.68f*blade,x+blade*.37f,height-blade);
            leaf.quadraticTo(x+.015f*width,height-.33f*blade,x+2.f,height);
            g.fillPath(leaf);
        }
    }
}
}

BirdScene::BirdScene() : mesh(std::make_unique<birds3d::Mesh>()) {
    setInterceptsMouseClicks(false,false);
    setOpaque(true);
    mesh->faces.reserve(7200);
}
BirdScene::~BirdScene() = default;

void BirdScene::setSpecies(const juce::String& scientific,const juce::String& common) {
    const auto* found=birds3d::findProfile(scientific.trim().toStdString(),common.trim().toStdString());
    if(found==profile) return;
    if(habitatFor(found)!=habitatFor(profile)) scenery={};
    profile=found;
    repaint();
}
void BirdScene::setActivity(float voices,std::uint64_t generation) noexcept {
    const double now=juce::Time::getMillisecondCounterHiRes()*.001;
    const float delta=lastTick==0. ? 1.f/24.f : float(now-lastTick);
    lastTick=now;
    if(motion.advance(delta,voices,generation) && profile) repaint();
}

void BirdScene::paint(juce::Graphics& g) {
    const int w=getWidth(),h=getHeight();
    if(w<2 || h<2) return;
    if(scenery.getWidth()!=w || scenery.getHeight()!=h) {
        scenery=juce::Image(juce::Image::RGB,w,h,true,juce::SoftwareImageType{});
        juce::Graphics background(scenery);
        landscape(background,w,h,habitatFor(profile));
    }
    g.setOpacity(1.f);
    g.drawImageAt(scenery,0,0);
    if(!profile) return;

    const float time=float(std::fmod(motion.seconds,10000.));
    const auto pose=birds3d::pose(*profile,time,motion.opening,motion.accent);
    birds3d::build(*mesh,*profile,pose);
    const float factor=std::min({1.4f,920.f/float(w),650.f/float(h)});
    const int rw=std::max(2,juce::roundToInt(float(w)*factor));
    const int rh=std::max(2,juce::roundToInt(float(h)*factor));
    if(modelImage.getWidth()!=rw || modelImage.getHeight()!=rh)
        modelImage=juce::Image(juce::Image::ARGB,rw,rh,true,juce::SoftwareImageType{});
    {
        juce::Image::BitmapData image(modelImage,juce::Image::BitmapData::writeOnly);
        for(int y=0;y<rh;++y) std::memset(image.getLinePointer(y),0,static_cast<std::size_t>(rw)*4u);
        birds3d::drawModel(*mesh,*profile,pose,time,rw,rh,depthBuffer,[&](int x,int y,birds3d::Colour c) {
            auto* row=reinterpret_cast<juce::PixelARGB*>(image.getLinePointer(y));
            row[x].setARGB(255,static_cast<juce::uint8>(c>>16),static_cast<juce::uint8>(c>>8),static_cast<juce::uint8>(c));
        });
    }
    if(birds3d::walks(profile->form)) {
        const bool penguin=profile->form==Form::penguin;
        const float scale=std::min(w/2.87f,h/(penguin?2.05f:2.95f));
        const float y=float(h)*(penguin?.60f:.52f)+(penguin?.64f:1.12f)*scale;
        g.setColour(juce::Colour(0x36534b42));
        g.fillEllipse(.49f*w-.51f*scale,y-.045f*scale,1.02f*scale,.085f*scale);
    } else if(habitatFor(profile)!=Habitat::woodland) {
        // Shadow and water rings stay on the surface as the bird lifts away.
        const float rest=1.f-motion.opening;
        const float span=std::min(w*.25f,h*.52f);
        const float floorY=h*.786f;
        g.setColour(rgb(0x465950).withAlpha(.035f+.17f*rest));
        g.fillEllipse(w*.49f-span*.53f,floorY-span*.026f,span*(.88f+.15f*rest),span*.063f);
        if(habitatFor(profile)==Habitat::lake) {
            g.setColour(rgb(0xe2dcb6).withAlpha(.47f*rest));
            g.drawEllipse(w*.47f-span*.31f,floorY-span*.029f,span*.62f,span*.058f,1.1f);
        }
    }
    g.setOpacity(1.f);
    g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
    g.drawImage(modelImage,getLocalBounds().toFloat());
}
