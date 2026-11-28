#pragma once

#include "rhino_meridian_layout.h"
#include "part_cache.h"
#include "DALib.h"
#include "common_csys.h"
#include "render/rendcomp.h"
#include "render/shading.h"

#include <cfloat>

namespace rhino_meridian
{
// The native wireframe and textured hierarchy share the same table position.
struct Hologram
{
    FPartCache Parts{};
    FVector Center{};
    float Scale=0.f;
    bool Textured=false;

    void ToggleMode() { Textured=!Textured; }

    void Clear()
    {
        PartCacheClear(&Parts);
        Scale=0.f;
        ModelScale=0.f;
    }

    bool Build(void* instance)
    {
        Clear();
        if (!instance || instance==reinterpret_cast<void*>(static_cast<std::intptr_t>(-1)))
            return false;
        FRendererLodMap saved;
        BindRendererLods(instance,3,&saved);
        const bool built=PartCacheBuild(&Parts,instance,0xff69d8ebu);
        ApplyRendererDetailQueue(instance,&saved);
        if (!built || !Parts.TotalIndices)
            return false;

        FVector low{FLT_MAX,FLT_MAX,FLT_MAX},high{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        for (unsigned part=0;part<Parts.PartCount;++part)
        {
            const auto& entry=Parts.Entries[part];
            for (unsigned i=0;i<entry.VertexCount;++i)
            {
                const auto& v=entry.Vertices[i];
                low.X=std::min(low.X,v.X); high.X=std::max(high.X,v.X);
                low.Y=std::min(low.Y,v.Y); high.Y=std::max(high.Y,v.Y);
                low.Z=std::min(low.Z,v.Z); high.Z=std::max(high.Z,v.Z);
            }
        }
        const float span=std::max({high.X-low.X,high.Y-low.Y,high.Z-low.Z});
        if (!std::isfinite(span) || span<=.0001f)
            return false;
        Center={(low.X+high.X)*.5f,(low.Y+high.Y)*.5f,(low.Z+high.Z)*.5f};
        Scale=1.08f/span;
        return true;
    }

    void Draw(ICamera* camera,float angle,void* instance=nullptr)
    {
        if (Textured && DrawModel(camera,angle,instance))
            return;
        if (Scale>0.f)
        {
            const auto transform=Placement(angle,Center,Scale);
            PartCacheDraw(&Parts,camera,&transform);
        }
    }

private:
    FVector ModelCenter{};
    float ModelScale=0.f;

    static FTransform Placement(float angle,const FVector& center,float scale)
    {
        const float c=std::cos(angle)*scale,s=std::sin(angle)*scale;
        return {{{{c,0.f,s},{0.f,scale,0.f},{-s,0.f,c}}},
                {-c*center.X-s*center.Z,TableHeight-scale*center.Y,TableForward+s*center.X-c*center.Z}};
    }

    bool PrepareModel(void* instance)
    {
        if (ModelScale>0.f)
            return true;

        // Prefer the wireframe's framing so the object stays in place while
        // switching. Some textured archetypes have no usable HUD wireframe.
        ModelCenter=Center;
        ModelScale=Scale;
        if (ModelScale<=0.f)
        {
            float extent=0.f;
            float center[3]{};
            DALib::Engine->GetInstanceExtent(instance,0,&extent,center);
            if (!std::isfinite(extent) || extent<=.0001f ||
                !std::isfinite(center[0]) || !std::isfinite(center[1]) || !std::isfinite(center[2]))
                return false;
            ModelCenter={center[0],center[1],center[2]};
            ModelScale=.54f/extent;
        }
        return true;
    }

    bool DrawModel(ICamera* camera,float angle,void* instance)
    {
        if (!instance || instance==G_InvalidEngineHandle || !PrepareModel(instance))
            return false;

        // The renderer applies this matrix to every part's world transform.
        // Rebase the assembled target onto the table without moving it in space.
        const auto& world=*reinterpret_cast<const FTransform*>(DALib::Engine->GetInstanceTransform(instance));
        auto* const math=Acquire3DMathEngine();
        FMatrix inverse{};
        if (math->Inverse(inverse,world.Rotation)<0)
            return false;
        const auto placement=Placement(angle,ModelCenter,ModelScale);
        FTransform rebase{};
        math->MulMatrix(rebase.Rotation,placement.Rotation,inverse);
        FVector offset{};
        math->Rotate(offset,rebase,world.Translation);
        rebase.Translation={placement.Translation.X-offset.X,placement.Translation.Y-offset.Y,
                            placement.Translation.Z-offset.Z};

        constexpr unsigned long NoWorldCulling=0x100u;
        DALib::Renderer->RenderInstance(camera,instance,1.f,NoWorldCulling,&rebase,nullptr);
        DALib::MaterialBatcher->FlushAll(1);
        return true;
    }
};
}

