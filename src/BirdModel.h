#pragma once
#include "BirdProfiles.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace birds3d {
constexpr float pi = 3.14159265f;
using Colour = std::uint32_t;
constexpr Colour navy = 0x263446, ink = 0x203038, cream = 0xf5e9c7, lime = 0xbacc59;

struct Vec {
    float x{}, y{}, z{};
    Vec operator+(Vec q) const { return {x+q.x,y+q.y,z+q.z}; }
    Vec operator-(Vec q) const { return {x-q.x,y-q.y,z-q.z}; }
    Vec operator*(float k) const { return {x*k,y*k,z*k}; }
};
inline Vec cross(Vec a, Vec b) {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float dot(Vec a, Vec b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec unit(Vec v) {return v*(1.f/std::sqrt(std::max(1e-8f,dot(v,v))));}
inline Colour mix(Colour a,Colour b,float amt) {
    auto ch=[&](int k){return static_cast<Colour>(((a>>k)&255u)*(1.f-amt)+((b>>k)&255u)*amt);};
    return (ch(16)<<16)|(ch(8)<<8)|ch(0);
}

struct Face { Vec a,b,c; Colour colour; };
struct Ring {Vec centre; float height,width;};

class Mesh {
public:
    std::vector<Face> faces;
    void tri(Vec a,Vec b,Vec c,Colour colour) {faces.push_back({a,b,c,colour});}
    void quad(Vec a,Vec b,Vec c,Vec d,Colour colour) {tri(a,b,c,colour);tri(a,c,d,colour);}

    template<std::size_t N>
    void loft(const std::array<Ring,N>& path,Colour colour) {
        // Elliptical sections stay normal to the local spine of necks and bills.
        constexpr int slices=10;
        std::array<Vec,slices> previous{},next{};
        for (std::size_t j=0;j<N;++j) {
            const auto tangent=unit(path[j+1<N?j+1:j].centre-path[j>0?j-1:0].centre);
            const auto up=unit(cross({0,0,1},tangent));
            const auto side=unit(cross(tangent,up));
            for (int k=0;k<slices;++k) {
                const float angle=2.f*pi*float(k)/slices;
                next[k]=path[j].centre+up*(std::cos(angle)*path[j].height)+side*(std::sin(angle)*path[j].width);
            }
            if(j>0) for(int k=0;k<slices;++k) {
                const int l=(k+1)%slices;
                quad(previous[k],previous[l],next[l],next[k],colour);
            }
            previous=next;
        }
    }
    void rod(Vec a,Vec b,float radiusA,float radiusB,Colour c) {
        loft(std::array<Ring,2>{{{a,radiusA,radiusA},{b,radiusB,radiusB}}},c);
    }
    void ellipsoid(Vec centre, Vec radius,Colour c,float pitch=0.f) {
        constexpr int rings=7,slices=12;
        static const auto sphere=[] {
            std::array<std::array<Vec,slices>,rings+1> grid{};
            for(int j=0;j<=rings;++j) for(int k=0;k<slices;++k) {
                const float a=pi*(float(j)/rings-.5f), b=2.f*pi*float(k)/slices;
                grid[j][k]={std::cos(a)*std::cos(b),std::sin(a),std::cos(a)*std::sin(b)};
            }
            return grid;
        }();
        std::array<Vec,slices> previous{},next{};
        const float co=std::cos(pitch),si=std::sin(pitch);
        for(int j=0;j<=rings;++j) {
            for(int k=0;k<slices;++k) {
                auto v=sphere[j][k];
                const float x=v.x*radius.x,y=v.y*radius.y;
                next[k]=centre+Vec{x*co-y*si,x*si+y*co,v.z*radius.z};
            }
            if(j) for(int k=0;k<slices;++k) {
                const int l=(k+1)%slices;
                quad(previous[k],next[k],next[l],previous[l],c);
            }
            previous=next;
        }
    }
};

struct Pose {
    float wave, cycle, lift, pitch, bank, step, activity;
};
inline bool walks(Form form) {return form==Form::rhea || form==Form::penguin;}
inline bool hasTrailingLegs(Form f) {
    return f==Form::flamingo || f==Form::ibis || f==Form::crane || f==Form::shorebird || f==Form::lapwing;
}
inline float standingLeg(const Profile& p) {
    if (p.form==Form::flamingo || p.form==Form::crane) return .85f;
    return hasTrailingLegs(p.form) ? .64f : .39f;
}
inline Pose pose(const Profile& p,float seconds,float activity,float attack=0.f) {
    activity = std::clamp(activity,0.f,1.f);
    if (activity == 0.f) return {};
    const float phase = seconds*2.f*pi*p.beats;
    const bool ground = walks(p.form);
    const bool soaring = p.form==Form::raptor || p.form==Form::petrel || p.form==Form::crane;
    const float stroke = soaring ? .74f+.23f*std::sin(seconds*.96f) : 1.f;
    const float wave = std::sin(phase)*stroke*activity;
    float lift = ground ? .035f*std::abs(wave) : .085f*wave+.045f*std::sin(seconds*1.7f)*activity;
    float bank = ground ? 0.f : .11f*std::sin(seconds*.93f)*activity;
    if(p.form==Form::penguin) bank=.13f*wave;
    const float pitch = ground ? .022f*wave : .052f*std::cos(phase)*stroke*activity;
    return {wave,phase,lift+attack*(ground?.013f:.052f),pitch+attack*.045f,
            bank,std::sin(phase)*activity,activity};
}

inline void tail(Mesh& mesh,const Profile& p,float y,float pitch) {
    const bool fork=p.form==Form::swallow;
    const bool fan=p.form==Form::turkey || p.form==Form::peacock || p.form==Form::raptor || p.form==Form::lapwing;
    const float halfWidth=fan?.31f:(p.form==Form::woodpecker?.12f:.18f);
    const Vec root={-.64f*p.bodyLength,y,0};
    for(int i=-3;i<=3;++i) {
        const float f=float(i)/3.f,a=std::abs(f);
        const float len=p.tail*(fork ? .47f+.53f*a*a : .97f-.13f*a);
        auto pt=[&](float t,float lateral) {
            return root+Vec{-len*t,.05f*t+pitch*t+.045f*a*t,halfWidth*f*(.30f+.92f*t)+lateral};
        };
        const auto base=pt(0,0),left=pt(.68f,-.058f),tip=pt(1,0),right=pt(.68f,.058f);
        const auto ridge=pt(.63f,0)+Vec{0,.025f,0};
        auto c=mix(p.plumage,navy,.33f+a*.18f);
        mesh.tri(base,left,ridge,c);mesh.tri(left,tip,ridge,c);
        mesh.tri(tip,right,ridge,c);mesh.tri(right,base,ridge,c);
        if(p.form==Form::peacock) {
            const Vec eye=pt(.81f,0)+Vec{0,.019f,0};
            mesh.ellipsoid(eye,{.082f,.018f,.047f},0xbb9a56);
            mesh.ellipsoid(eye+Vec{-.008f,.013f,0},{.051f,.012f,.027f},0x426982);
        }
    }
}
inline void wings(Mesh& mesh,const Profile& p,const Pose& m,float breadth) {
    const bool pointed=p.form==Form::swallow||p.form==Form::petrel||p.form==Form::duck||p.form==Form::hummingbird;
    const bool fingered=p.form==Form::raptor||p.form==Form::corvid||p.form==Form::crane||p.form==Form::ibis;
    const Colour upper=mix(p.plumage,navy,.32f), outer=mix(p.plumage,ink,.70f);
    for(float side:{-1.f,1.f}) {
        const float beat=.13f+.64f*m.wave;
        const float wrist=beat+.30f*std::cos(m.cycle);
        auto pt=[&](float chord,float span,float height=0.f) {
            const float elbow=std::min(.49f,span), hand=std::max(0.f,span-.49f);
            float sweep=(pointed?.42f:.22f)*span*span;
            if(p.form==Form::hummingbird) sweep+=std::cos(m.cycle)*span*.53f;
            const Vec extended{.12f+chord-sweep,.08f+height+p.span*(elbow*std::sin(beat)+hand*std::sin(wrist)),
                               side*(breadth*.66f+p.span*(elbow*std::cos(beat)+hand*std::cos(wrist)))};
            // The resting wrist folds back beside the flank. The late primaries
            // lie over the tail instead of shrinking into the shoulder.
            const Vec folded{.15f+chord*.50f-span*(1.29f*p.bodyLength+.20f*p.tail),
                             .105f+height-.22f*span+chord*.31f,
                             side*(breadth*(.88f-.38f*span)+.035f+.064f*std::sin(pi*span))};
            return folded+(extended-folded)*m.activity;
        };
        const float chord=(pointed?.35f:(fingered?.53f:.43f))*(.69f+.48f*p.bodyLength);
        const auto root=pt(-.03f,0),shoulder=pt(.10f,.32f,.025f),wristPt=pt(.04f,.59f);
        const auto trailingRoot=pt(-chord*.94f,.03f), trailingElbow=pt(-chord,.42f);
        const auto ridge=pt(-chord*.29f,.33f,.085f);
        mesh.tri(root,shoulder,ridge,upper);mesh.tri(shoulder,wristPt,ridge,upper);
        mesh.tri(wristPt,trailingElbow,ridge,mix(upper,cream,.14f));
        mesh.tri(trailingElbow,trailingRoot,ridge,upper);mesh.tri(trailingRoot,root,ridge,upper);
        mesh.quad(trailingRoot,trailingElbow,wristPt,root,mix(upper,cream,.06f));
        const int feathers=fingered?8:6;
        for(int i=0;i<feathers;++i) {
            float t=float(i)/(feathers-1);
            const float reach=1.f-(pointed?.47f:.33f)*t;
            const float tipX=-chord*(.18f+1.06f*t);
            Vec A=pt(.045f-chord*.55f*t,.53f-.23f*t), B=pt(-chord*(.27f+.72f*t),.49f-.26f*t);
            Vec tip=pt(tipX,reach,-.035f*t);
            Vec left=pt(tipX+.045f,reach-(fingered?.092f:.058f));
            Vec right=pt(tipX-.09f,reach-.070f);
            auto c=mix(upper,outer,.27f+.55f*t);
            if(p.form==Form::flamingo||p.form==Form::ibis) c=mix(c,ink,.72f);
            mesh.quad(A,left,tip,B,c);mesh.tri(tip,right,B,mix(c,cream,.05f));
        }
    }
}

inline void makeLegs(Mesh& mesh,const Profile& p,const Pose& m,float depth) {
    const bool rhea=p.form==Form::rhea,penguin=p.form==Form::penguin;
    const bool trailing=hasTrailingLegs(p.form);
    const float legLen=(p.form==Form::flamingo?1.40f:(p.form==Form::crane?1.23f:.79f));
    Colour leg=p.form==Form::flamingo?0xd68b88:(penguin?0x8f7168:0x756953);
    for(float side:{-1.f,1.f}) {
        const float step=side*m.step, z=side*depth*.57f;
        Vec hip={-.1f,-.14f,z},knee{},foot{};
        if(rhea) {
            knee={-.28f+.17f*step,-.56f,z};
            foot={-.08f+.39f*step,-1.12f+.18f*m.activity*std::max(0.f,std::cos(m.cycle)*side),z+.04f*side};
        } else if(penguin) {
            hip.y=-.35f;
            knee={-.13f+.08f*step,-.51f,z};
            foot={.02f+.15f*step,-.64f+.06f*m.activity*std::max(0.f,std::cos(m.cycle)*side),z+.045f*side};
        } else if(trailing) {
            knee={-.45f,-.22f,z};
            foot={-.52f-legLen*.70f,-.23f+.04f*m.wave,z+.025f*side};
        } else {
            knee={-.21f,-.25f,z};
            foot={-.34f,-.25f+.02f*m.wave,z};
        }
        if(!rhea && !penguin) {
            const float length=standingLeg(p);
            const Vec foldedKnee{-.16f,-.65f*length,z};
            const Vec plantedFoot{-.085f,-length,z+.018f*side};
            knee=foldedKnee+(knee-foldedKnee)*m.activity;
            foot=plantedFoot+(foot-plantedFoot)*m.activity;
        }
        mesh.rod(hip,knee,rhea?.068f:.042f,rhea?.048f:.029f,leg);
        mesh.rod(knee,foot,rhea?.047f:.031f,rhea?.025f:.022f,leg);
        const float toeLength=rhea?.23f:(penguin?.17f:(trailing?.14f:.09f));
        for(int i=-1;i<=1;++i) {
            Vec tip=foot+Vec{toeLength*(trailing?1.f-1.9f*m.activity:1.f)*(1.f-.23f*std::abs(i)),.004f,float(i)*toeLength*.53f};
            mesh.rod(foot,tip,penguin?.045f:.023f,.004f,leg);
            if(penguin) mesh.tri(foot,tip,foot+Vec{toeLength,0,0},leg);
        }
    }
}

inline void bill(Mesh& mesh,const Profile& p,Vec root,const Pose& m) {
    const auto f=p.form;
    auto c=(f==Form::toucan||f==Form::raptor||f==Form::duck)?0xd59851u:0x646051u;
    float depth=.075f,width=.073f,curve=-.025f;
    if(f==Form::toucan) {depth=.19f;width=.14f;curve=-.15f;}
    if(f==Form::flamingo) {depth=.11f;width=.105f;curve=-.24f;c=0xefbcad;}
    if(f==Form::ibis) {depth=.063f;width=.064f;curve=-.25f;c=0x5c5351;}
    if(f==Form::raptor) {depth=.102f;curve=-.15f;}
    if(f==Form::parrot||f==Form::cockatoo) {depth=.144f;width=.113f;curve=-.245f;c=f==Form::parrot?0x565953:0x797c70;}
    if(f==Form::swan) {depth=.079f;width=.106f;c=0xca895b;}
    if(std::string_view(p.scientific)=="Alcedo atthis") {depth=.046f;width=.052f;c=0x4e595d;}
    if(f==Form::finch||f==Form::sparrow) {depth=f==Form::finch?.102f:.073f;width=depth;}
    if(f==Form::duck||f==Form::goose) {width=.115f;depth=.056f;}
    if(f==Form::flycatcher||f==Form::nightjar) {width=.102f;depth=.05f;}
    if(f==Form::hummingbird) {width=.027f;depth=.028f;curve=0;}
    if(f==Form::creeper) curve=-.085f;
    if(f==Form::penguin) c=0x5e5450;
    const float len=p.bill;
    auto section=[&](float x,float y,float h,float w) {return Ring{root+Vec{x*len,y,0},h*depth,w*width};};
    const bool hooked=f==Form::parrot||f==Form::cockatoo;
    const bool large=f==Form::toucan||f==Form::flamingo||f==Form::raptor||f==Form::ibis||hooked;
    if(f==Form::flamingo) {
        auto elbow=section(.47f,.026f,1.12f,1.02f);
        mesh.loft(std::array<Ring,3>{{section(0,0,.74f,.80f),section(.26f,.034f,.94f,.93f),elbow}},c);
        auto bend=section(.65f,-.072f,.98f,.92f);
        mesh.loft(std::array<Ring,3>{{elbow,bend,section(.77f,-.16f,.63f,.62f)}},mix(c,ink,.79f));
        mesh.loft(std::array<Ring,2>{{section(.77f,-.16f,.63f,.62f),section(.88f,-.205f,.22f,.26f)}},ink);
        return;
    }
    auto join=section(.77f,large?curve*.28f:0.f,large?.64f:.30f,large?.65f:.28f);
    mesh.loft(std::array<Ring,3>{{section(0.f,0,1,1),section(.32f,large?.024f:0.f,large?1.12f:.78f,.89f),join}},c);
    mesh.loft(std::array<Ring,2>{{join,section(1.f,curve,.025f,.025f)}},large?mix(c,ink,.78f):c);
    const float gape=.006f+(f==Form::ibis?.021f:.050f)*m.activity;
    if(hooked) {
        mesh.loft(std::array<Ring,3>{{section(0,-.07f,.55f,.72f),section(.34f,-.095f,.59f,.79f),
                                     section(.60f,-.12f,.23f,.40f)}},mix(c,ink,.28f));
        return;
    }
    auto lower=root+Vec{0,-depth*.59f,0};
    mesh.loft(std::array<Ring,3>{{{lower,depth*.42f,width*.87f},
              {lower+Vec{len*.42f,-gape,0},depth*.30f,width*.67f},
              {root+Vec{len*.94f,curve-depth*.10f-gape,0},.006f,.003f}}},mix(c,ink,.32f));
    if(std::string_view(p.scientific)=="Loxia curvirostra")
        mesh.rod(lower+Vec{len*.65f,-gape,0},lower+Vec{len*.99f,.074f,.013f},.025f,.002f,c);
}

inline void build(Mesh& mesh,const Profile& p,const Pose& m) {
    mesh.faces.clear();
    const auto f=p.form;
    const bool rhea=f==Form::rhea,penguin=f==Form::penguin,flamingo=f==Form::flamingo,ibis=f==Form::ibis;
    const bool longNeck=flamingo||ibis||f==Form::darter||f==Form::crane||f==Form::goose||f==Form::swan;
    const bool billHeavy=f==Form::toucan||f==Form::kingfisher||f==Form::parrot||f==Form::cockatoo;
    const bool stout=f==Form::owl||f==Form::turkey||f==Form::finch||f==Form::kinglet;
    const float breadth=penguin?.34f:(rhea?.37f:(stout?.31f:(f==Form::swallow?.21f:.26f)));
    const float belly=penguin?.55f:(rhea?.39f:(stout?.34f:(f==Form::swallow?.22f:.27f)));
    const float bodyPitch=penguin?1.12f:(rhea?.04f:(f==Form::hummingbird?.48f:.10f));
    const float longRadius=penguin?.67f:p.bodyLength;
    mesh.ellipsoid({0,0,0},{longRadius,penguin?.35f:belly,breadth},p.plumage,bodyPitch);
    Vec breast=penguin?Vec{.19f,-.015f,0}:Vec{p.bodyLength*.18f,-belly*.23f,0};
    mesh.ellipsoid(breast,{longRadius*.80f,(penguin?.29f:belly*.86f),breadth*.94f},p.breast,bodyPitch);
    float neckLen=flamingo?1.11f:(ibis?.74f:(f==Form::crane?1.05f:(f==Form::darter?.94f:(f==Form::swan?1.20f:.69f))));
    Vec head={p.bodyLength*.85f,.22f,0};
    float skull=stout?.232f:.207f;
    if(f==Form::owl) skull=.305f;
    if(billHeavy) skull=.252f;
    if(f==Form::hummingbird) {head={.25f,.29f,0};skull=.16f;}
    if(rhea) {head={.64f+.055f*m.step,1.10f+.023f*m.wave,0};skull=.175f;}
    if(penguin) {head={.22f,.59f,0};skull=.232f;}
    if(longNeck) {head={p.bodyLength*.63f+neckLen,.20f+(ibis?.035f:.01f)*m.wave,0};skull=ibis?.153f:.173f;}
    if(f==Form::turkey||f==Form::peacock) {head={.69f,.51f,0};skull=.16f;}
    const bool bandurria=std::string_view(p.scientific)=="Theristicus melanopis";
    if(bandurria) {head.x-=.14f;head.y+=.15f;skull=.17f;}
    if(f==Form::cockatoo) {head.y+=.06f;skull=.27f;}
    if(std::string_view(p.scientific)=="Dacelo novaeguineae") skull=.29f;
    if(longNeck) {
        const Vec restingHead{p.bodyLength*.62f+neckLen*.27f,.24f+neckLen*.51f,0};
        head=restingHead+(head-restingHead)*m.activity;
    }
    const auto neckCol=(ibis||rhea||flamingo)?p.breast:(f==Form::goose?ink:p.plumage);
    const Vec neckRoot={p.bodyLength*.42f,.07f,0};
    auto middle=neckRoot+(head-neckRoot)*.47f;
    middle.y+=rhea?.05f:(longNeck?.072f:0.f);
    if(longNeck) middle.x-=.14f*(1.f-m.activity);
    if(bandurria) {
        middle.y+=.095f;
        mesh.ellipsoid(middle,{.30f,.137f,.13f},neckCol,.26f);
    }
    mesh.loft(std::array<Ring,4>{{{neckRoot,.19f,.185f},{middle,longNeck||rhea?.102f:.18f,longNeck||rhea?.103f:.165f},
              {head+Vec{-.095f,-.03f,0},skull*.63f,skull*.65f},{head,skull*.58f,skull*.61f}}},neckCol);
    Colour headCol=p.plumage;
    if(f==Form::duck) headCol=0x427260;
    if(f==Form::goose||f==Form::penguin) headCol=ink;
    if(f==Form::turkey) headCol=0xa87c73;
    if(ibis) headCol=bandurria?mix(p.breast,ink,.40f):p.breast;
    if(std::string_view(p.scientific)=="Haliaeetus leucocephalus") headCol=cream;
    mesh.ellipsoid(head,{skull*1.05f,skull,skull*.91f},headCol);
    if(billHeavy||penguin||f==Form::goose||f==Form::owl)
        mesh.ellipsoid(head+Vec{skull*.44f,-skull*.18f,0},{skull*.79f,skull*.73f,skull*.87f},p.breast,-.15f);
    Vec billRoot=head+Vec{skull*.72f,-.016f,0};
    bill(mesh,p,billRoot,m);
    // The cream eye shield, dark brow and lime piping echo Licenciado Dengue’s mask.
    for(float side:{-1.f,1.f}) {
        Vec eye=head+Vec{skull*.28f,skull*.17f,side*skull*.84f};
        mesh.ellipsoid(eye,{skull*.40f,skull*.26f,.022f},cream,.10f);
        mesh.ellipsoid(eye+Vec{.012f,.003f,side*.016f},{skull*.16f,skull*.18f,.015f},ink);
        mesh.ellipsoid(eye+Vec{.018f,.013f,side*.028f},{.009f,.010f,.004f},cream);
        Vec brow=eye+Vec{0,skull*.20f,side*.007f};
        mesh.rod(brow+Vec{-skull*.41f,.016f,0},brow+Vec{skull*.37f,-.008f,0},.016f,.009f,navy);
        mesh.rod(brow+Vec{-skull*.38f,.023f,side*.004f},brow+Vec{skull*.19f,.003f,side*.004f},.008f,.004f,lime);
    }
    if(f==Form::swan) mesh.ellipsoid(billRoot+Vec{.05f,.066f,0},{.102f,.083f,.096f},ink);
    if(f==Form::cockatoo||f==Form::peacock||std::string_view(p.scientific)=="Bubo bubo") {
        for(int i=-2;i<=2;++i) {
            float u=float(i)/2.f;
            if(f==Form::owl&&i==0) continue;
            Vec crestRoot=head+Vec{-.07f,skull*.77f,u*skull*.47f};
            float len=f==Form::cockatoo?.36f:.21f;
            Vec plume=crestRoot+Vec{f==Form::owl?-.06f:-.16f,len*(1.f-.17f*std::abs(u)),u*.095f};
            Colour plumage=f==Form::cockatoo?0xddbd51:(f==Form::peacock?0x475955:p.plumage);
            mesh.rod(crestRoot,plume,f==Form::peacock?.013f:.043f,.004f,plumage);
            if(f==Form::peacock) mesh.ellipsoid(plume,{.038f,.039f,.024f},0x47818c);
        }
    }
    if(f==Form::jay||std::string_view(p.scientific)=="Megaceryle alcyon"||std::string_view(p.scientific)=="Vanellus chilensis") {
        const bool filament=f==Form::lapwing;
        for(int i=-1;i<=1;++i) {
            Vec base=head+Vec{-.06f,skull*.66f,i*.035f};
            Vec tip=base+Vec{filament?-.29f:-.19f,(filament?.20f:.29f)-std::abs(i)*.044f,i*.035f};
            mesh.rod(base,tip,filament?.017f:.067f,.003f,ink);
        }
    }
    if(penguin||f==Form::lapwing)
        mesh.ellipsoid(breast+Vec{penguin?.11f:.20f,penguin?.21f:.065f,0},
                       {penguin?.145f:.18f,penguin?.089f:.15f,breadth*.89f},ink,penguin?.18f:.33f);
    if(penguin||rhea) {
        for(float side:{-1.f,1.f}) {
            auto a=Vec{.035f,penguin?.23f:.10f,side*breadth*.79f};
            auto b=a+Vec{penguin?-.17f:-.39f,penguin?-.45f:-.11f,side*(.13f+.06f*m.step)};
            auto c=b+Vec{penguin?-.07f:-.15f,penguin?-.15f:-.02f,side*.021f};
            mesh.loft(std::array<Ring,3>{{{a,.108f,.080f},{b,penguin?.073f:.135f,.062f},{c,.008f,.008f}}},mix(p.plumage,navy,.28f));
        }
    } else wings(mesh,p,m,breadth);
    if(!rhea&&!penguin) tail(mesh,p,.02f,f==Form::wren?.33f:(f==Form::creeper?-.12f:.025f*m.wave));
    makeLegs(mesh,p,m,breadth);
}

} // namespace birds3d
