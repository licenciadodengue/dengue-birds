#pragma once

#include "BirdModel.h"

namespace birds3d {
struct ScreenVertex { float x,y,depth; };
inline float edge(const ScreenVertex& a,const ScreenVertex& b,float x,float y) {
    return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);
}

// Same camera, z-buffer and sampling for the plug-in and offline render checks.
// The caller supplies a renderable image. putPixel receives packed RGB and is
// only called inside the image.
template<class PutPixel>
void drawModel(const Mesh& mesh,const Profile& p,const Pose& m,float seconds,
               int width,int height,std::vector<float>& depthBuffer,PutPixel putPixel) {
    depthBuffer.assign(static_cast<std::size_t>(width)*height,0.f);
    const bool ground=walks(p.form), longBird=p.form==Form::flamingo||p.form==Form::crane||p.form==Form::darter||p.form==Form::swan;
    const float yaw=.46f+.09f*std::sin(seconds*.63f)*m.activity;
    const float elevation=ground?.12f:.28f;
    const float cy=std::cos(yaw), sy=std::sin(yaw), ce=std::cos(elevation), se=std::sin(elevation);
    const float cp=std::cos(m.pitch), sp=std::sin(m.pitch), cb=std::cos(m.bank), sb=std::sin(m.bank);
    const float frameX=ground?2.87f:(longBird?4.85f:(p.form==Form::toucan?4.15f:3.78f));
    const float frameY=p.form==Form::rhea?2.95f:(ground?2.05f:(1.10f+p.span*1.17f));
    const float scale=std::min(width/frameX,height/frameY);
    const float cx=width*(longBird?.51f:.49f);
    const float origin=ground?(p.form==Form::penguin?.60f:.52f):.50f;
    const float restingY=.78f*height-standingLeg(p)*scale*.96f;
    const float centreY=ground ? height*origin : restingY+(height*origin-restingY)*m.activity;
    auto camera=[&](Vec v) {
        float x=cp*v.x-sp*v.y, y1=sp*v.x+cp*v.y;
        float y=cb*y1-sb*v.z+m.lift, z=sb*y1+cb*v.z;
        float d=sy*x+cy*z;
        return Vec{cy*x-sy*z,ce*y-se*d,ce*d+se*y};
    };
    auto project=[&](Vec v) {
        const float depth=1.f/(7.5f-v.z);
        return ScreenVertex{cx+7.5f*scale*v.x*depth,centreY-7.5f*scale*v.y*depth,depth};
    };
    const Vec light=unit(Vec{-.37f,.82f,.53f});
    for(const auto& face:mesh.faces) {
        const Vec a=camera(face.a),b=camera(face.b),c=camera(face.c);
        const auto v0=project(a),v1=project(b),v2=project(c);
        const float area=edge(v0,v1,v2.x,v2.y);
        if(std::abs(area)<.009f) continue;
        auto n=unit(cross(b-a,c-a));
        if(n.z<0) n=n*(-1.f);
        const float illum=.71f+.35f*std::max(-.4f,dot(n,light));
        auto channel=[&](int shift) {return static_cast<Colour>(std::min(255.f,((face.colour>>shift)&255u)*illum));};
        const Colour colour=(channel(16)<<16)|(channel(8)<<8)|channel(0);
        const int left=std::max(0,int(std::floor(std::min({v0.x,v1.x,v2.x}))));
        const int right=std::min(width-1,int(std::ceil(std::max({v0.x,v1.x,v2.x}))));
        const int top=std::max(0,int(std::floor(std::min({v0.y,v1.y,v2.y}))));
        const int bottom=std::min(height-1,int(std::ceil(std::max({v0.y,v1.y,v2.y}))));
        const float invArea=1.f/area;
        const float dx0=(v1.y-v2.y)*invArea, dx1=(v2.y-v0.y)*invArea;
        for(int y=top;y<=bottom;++y) {
            float w0=edge(v1,v2,float(left)+.5f,float(y)+.5f)*invArea;
            float w1=edge(v2,v0,float(left)+.5f,float(y)+.5f)*invArea;
            for(int x=left;x<=right;++x,w0+=dx0,w1+=dx1) {
                const float w2=1.f-w0-w1;
                if(std::min({w0,w1,w2})<-.00002f) continue;
                const float z=v0.depth*w0+v1.depth*w1+v2.depth*w2;
                auto& previous=depthBuffer[static_cast<std::size_t>(y)*width+x];
                if(z<=previous) continue;
                previous=z;
                putPixel(x,y,colour);
            }
        }
    }
}
} // namespace birds3d
