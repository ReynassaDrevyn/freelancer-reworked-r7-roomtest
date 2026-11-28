#pragma once

#include "rhino_meridian_layout.h"
#include "engine_light.h"
#include "DALib.h"
#include "render/IRenderPipeline.h"

namespace rhino_meridian
{
struct FixtureLight
{
    float x,h,f,range;
    float r,g,b;
};

constexpr FixtureLight Fixtures[DeckCount][4]{
    {{0.f,3.07f,5.97f,3.5f,.64f,.75f,.92f},
     {0.f,3.10f,7.90f,3.0f,.77f,.84f,.98f},
     {-.39f,3.25f,9.61f,2.5f,.52f,.72f,.88f},
     {.45f,2.72f,10.54f,1.7f,.74f,.53f,.31f}},
    {{-.65f,3.22f,-3.11f,3.0f,.88f,.69f,.45f},
     {.65f,3.22f,-3.08f,3.0f,.69f,.77f,.94f},
     {-1.06f,3.55f,.20f,4.8f,.66f,.75f,.91f},
     {1.12f,3.59f,2.64f,4.8f,.85f,.75f,.60f}},
    {{0.f,2.61f,-4.43f,4.8f,.87f,.75f,.62f},
     {3.20f,2.58f,-.23f,4.12f,.88f,.73f,.47f},
     {-3.07f,2.57f,-.47f,4.3f,.75f,.76f,.78f},
     {0.f,2.59f,3.16f,5.8f,.69f,.77f,.92f}},
    {{-2.14f,2.40f,-2.75f,4.4f,.75f,.62f,.48f},
     {2.14f,2.40f,-2.75f,4.4f,.66f,.76f,.83f},
     {0.f,2.40f,1.33f,4.5f,.60f,.75f,.91f},
     {0.f,2.44f,3.71f,3.4f,.72f,.84f,.94f}}
};

constexpr unsigned CabinAmbient[DeckCount]{
    0xff626b77u,0xff6a6e76u,0xff767171u,0xff5f6873u
};

class CabinLighting
{
public:
    explicit CabinLighting(Deck deck)
    {
        auto* pipeline=DALib::Pipeline;
        pipeline->GetRenderState(D3DRS_AMBIENT,&Ambient);
        pipeline->SetRenderState(D3DRS_AMBIENT,static_cast<int>(CabinAmbient[deck]));
        for (unsigned i=0;i<std::size(Lights);++i)
        {
            const auto& src=Fixtures[deck][i];
            auto& light=Lights[i];
            light.Type=1;
            light.Diffuse[0]=src.r;
            light.Diffuse[1]=src.g;
            light.Diffuse[2]=src.b;
            light.Diffuse[3]=1.f;
            light.Position[0]=-src.x;
            light.Position[1]=src.h;
            light.Position[2]=-src.f;
            light.Range=src.range;
            light.Attenuation0=1.f;
            light.Attenuation2=3.2f/(src.range*src.range);
            Added[i]=pipeline->AddLight(&light)>=0;
            if (Added[i])
                pipeline->SetLightEnable(&light,1);
        }
    }

    ~CabinLighting()
    {
        auto* pipeline=DALib::Pipeline;
        for (unsigned i=0;i<std::size(Lights);++i)
            if (Added[i])
                pipeline->RemoveLight(&Lights[i]);
        pipeline->SetRenderState(D3DRS_AMBIENT,Ambient);
    }

    CabinLighting(const CabinLighting&)=delete;
    CabinLighting& operator=(const CabinLighting&)=delete;

private:
    int Ambient=0;
    FD3dLight8 Lights[4]{};
    bool Added[4]{};
};
}

