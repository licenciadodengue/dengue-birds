#include "../src/BirdRender.h"
#include "../src/BirdMotion.h"
#include <array>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>

using namespace birds3d;
constexpr int width=300,height=210;
struct Frame {
    std::vector<Colour> rgb=std::vector<Colour>(width*height);
    int pixels=0;
};
Frame frame(const Profile& p,float seconds,bool neutral=false,float activity=1.f,float accent=0.f) {
    Frame out;
    Mesh mesh;
    auto poseState=pose(p,seconds,activity,accent);
    if(neutral) poseState={.2f,.6f,0,0,0,0,1.f};
    build(mesh,p,poseState);
    std::vector<float> z;
    drawModel(mesh,p,poseState,neutral?0.f:seconds,width,height,z,[&](int x,int y,Colour c){out.rgb[y*width+x]=c;});
    for(int i=0;i<width*height;++i) if(out.rgb[i]) {
        ++out.pixels;
        if(i%width<1||i%width>=width-1||i/width<1||i/width>=height-1)
            throw std::runtime_error(std::string("Clipped silhouette: ")+p.scientific);
    }
    if(out.pixels<width*height/(activity<.8f?65:30)) throw std::runtime_error(std::string("Undersized silhouette: ")+p.scientific);
    return out;
}
double difference(const Frame& a,const Frame& b) {
    int overlap=0,total=0;
    for(int i=0;i<width*height;++i) {
        const bool x=a.rgb[i]!=0,y=b.rgb[i]!=0;
        if(x&&y) ++overlap;
        if(x||y) ++total;
    }
    return 1.-double(overlap)/std::max(total,1);
}
void saveFrame(const Frame& f,const std::string& file) {
    std::ofstream out(file,std::ios::binary);
    if(!out) throw std::runtime_error(file);
    out << "P6\n" << width << " " << height << "\n255\n";
    for(auto colour:f.rgb) {
        if(!colour) colour=0xd4d8b8;
        const char pixel[]={char(colour>>16),char(colour>>8),char(colour)};
        out.write(pixel,3);
    }
}

int main(int argc,char** argv) try {
    std::string renderDir;
    std::set<std::string> catalog;
    if(argc>1 && std::string(argv[1])=="--catalog") {
        for(int i=2;i<argc;++i) catalog.insert(argv[i]);
        if(catalog.size()<50) throw std::runtime_error("Fewer than 50 catalog species");
        for(const auto& scientific:catalog)
            if(!findProfile(scientific,{})) throw std::runtime_error("Missing species model: "+scientific);
        if(catalog.size()!=std::size(profiles)) throw std::runtime_error("Orphan model profile");
    } else if(argc>1) renderDir=argv[1];
    if (findProfile({}, profiles[0].common) != &profiles[0]
        || findProfile("Uncatalogued bird", profiles[0].common)
        || findProfile({}, "Uncatalogued bird"))
        throw std::runtime_error("Invalid scientific or legacy model lookup");

    auto alternate = profiles[0];
    alternate.form = Form::goose;
    const auto goose = frame(alternate, .19f);
    alternate.form = Form::duck;
    const auto duck = frame(alternate, .19f);
    alternate.form = Form::creeper;
    const auto creeper = frame(alternate, .19f);
    if (difference(goose, duck) < .05 || difference(duck, creeper) < .05)
        throw std::runtime_error("Waterfowl and tree-climbing model shapes are indistinguishable");
    alternate.form = Form::finch;
    const auto finch = frame(alternate, .19f);
    alternate.scientific = "Loxia curvirostra";
    if (finch.rgb == frame(alternate, .19f).rgb)
        throw std::runtime_error("Crossbill did not render the crossed bill");
    std::array<const char*,7> required={{"Rhea americana","Spheniscus magellanicus","Phoenicopterus ruber",
       "Ramphastos toco","Eudocimus ruber","Theristicus melanopis","Vanellus chilensis"}};
    VoiceMotion motion;
    // An editor opened after past MIDI events must start at rest.
    if(motion.advance(.04f,0.f,32) || motion.opening!=0.f) throw std::runtime_error("Stale note-on animated editor");
    // A ten-millisecond note can fall between the two editor polls.
    motion.advance(.04f,0.f,33);
    if(motion.opening<.5f || motion.accent<.6f) throw std::runtime_error("Missed short MIDI note");
    for(int i=0;i<18;++i) motion.advance(.04f,1.f,33);
    if(motion.opening<.99f || motion.accent>.01f) throw std::runtime_error("Held note did not sustain motion");
    const double before=motion.seconds;
    motion.advance(.04f,1.f,34);
    if(motion.accent<.6f || motion.seconds<=before) throw std::runtime_error("Missed polyphonic attack");
    for(int i=0;i<24;++i) motion.advance(.04f,0.f,34);
    if(motion.opening!=0.f || motion.seconds!=0. || motion.advance(.04f,0.f,34))
        throw std::runtime_error("Scene failed to return to rest");
    std::vector<Frame> silhouettes;
    std::set<std::string> geometry;
    for(const auto& p:profiles) {
        const Frame idle=frame(p,.19f,false,0.f);
        if(idle.rgb!=frame(p,1.53f,false,0.f).rgb)
            throw std::runtime_error(std::string("Motion without a voice: ")+p.scientific);
        const Frame still=frame(p,.19f),moving=frame(p,.54f);
        if(difference(idle,still)<.055) throw std::runtime_error(std::string("Missing takeoff or step: ")+p.scientific);
        if(difference(still,moving)<.032) throw std::runtime_error(std::string("No motion: ")+p.scientific);
        const bool expectedGround=std::string_view(p.scientific)=="Rhea americana"||std::string_view(p.scientific)=="Spheniscus magellanicus";
        if(walks(p.form)!=expectedGround) throw std::runtime_error("Wrong locomotion");
        Mesh limbs;
        auto state=pose(p,.25f/p.beats,1.f);
        build(limbs,p,state);
        float span=0,low=100;
        for(auto face:limbs.faces) for(Vec v:{face.a,face.b,face.c}) {
            span=std::max(span,std::abs(v.z));low=std::min(low,v.y);
        }
        if(expectedGround && (span>.70f||low>-.60f)) throw std::runtime_error("Grounded bird took flight");
        if(!expectedGround && span<.62f) throw std::runtime_error(std::string("Missing wings: ")+p.scientific);
        if(expectedGround) {
            Mesh right,left;
            makeLegs(right,p,pose(p,.25f/p.beats,1.f),.34f);
            makeLegs(left,p,pose(p,.75f/p.beats,1.f),.34f);
            float footDelta=0;
            for(std::size_t i=0;i<right.faces.size();++i)
                footDelta=std::max(footDelta,std::abs(right.faces[i].a.x-left.faces[i].a.x));
            if(footDelta<.21f) throw std::runtime_error("Missing walking stride");
        }
        const auto neutral=frame(p,0,true);
        std::string mask;mask.reserve(neutral.rgb.size());
        for(auto rgb:neutral.rgb) mask+=rgb?'1':'0';
        if(!geometry.insert(mask).second)
            throw std::runtime_error(std::string("Duplicate silhouette: ")+p.scientific);
    }
    for(auto scientific:required) {
        auto* p=findProfile(scientific,{});
        if(!p) throw std::runtime_error(scientific);
        auto image=frame(*p,0,true);
        for(const auto& other:silhouettes) if(difference(image,other)<.09)
            throw std::runtime_error(std::string("Indistinct mandatory silhouette: ")+scientific);
        silhouettes.push_back(image);
        if(!renderDir.empty()) {
            saveFrame(frame(*p,0.f,false,0.f),renderDir+"/"+scientific+"-rest.ppm");
            saveFrame(frame(*p,.18f/p->beats),renderDir+"/"+scientific+"-a.ppm");
            saveFrame(frame(*p,.64f/p->beats),renderDir+"/"+scientific+"-b.ppm");
        }
        std::cout<<scientific<<"  "<<image.pixels<<" visible pixels; "
                 <<(walks(p->form)?"walking":"flying")<<"\n";
    }
    std::cout<<geometry.size()<<" distinct body silhouettes using one fixed pose, camera and binary mask.\n";
    std::cout<<geometry.size()<<" silent poses held pixel-exact; short notes, sustain, repeated note-on and release passed.\n";
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
