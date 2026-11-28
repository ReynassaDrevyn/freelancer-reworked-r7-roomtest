#pragma once

#include <array>
#include <cstdio>

namespace apartment
{
struct ColorChoice
{
    const char* Name;
    std::array<float,3> RGB;
};

inline constexpr ColorChoice Colors[] = {
    {"Cold white",{.76f,.88f,1.f}},
    {"Warm white",{1.f,.80f,.63f}},
    {"Red",       {1.f,.20f,.20f}},
    {"Orange",    {1.f,.48f,.16f}},
    {"Green",     {.25f,1.f,.43f}},
    {"Blue",      {.23f,.48f,1.f}},
    {"Yellow",    {1.f,.88f,.22f}},
    {"Purple",    {.73f,.33f,1.f}},
};
inline constexpr unsigned Levels[] = {25,50,75,100};
enum class Fit : unsigned { Empty = 0, Furniture = 1, Decorated = 3 };
inline constexpr unsigned RoomCount = 5;
inline constexpr unsigned Sets = 2*RoomCount;
inline constexpr unsigned AllSets = (1u<<Sets)-1u;

struct Settings
{
    unsigned Fitted = 0;
    bool LightsOn = true;
    unsigned Color = 1;
    unsigned Level = 2;

    bool Contains(unsigned Set) const { return (Fitted & (1u<<Set)) != 0; }
    Fit RoomFit(unsigned Room) const
    {
        return static_cast<Fit>((Fitted >> (2*Room)) & 3u);
    }

    void SetRoomFit(unsigned Room, Fit Layout)
    {
        const unsigned Shift = 2*Room;
        Fitted = (Fitted & ~(3u << Shift)) | (static_cast<unsigned>(Layout) << Shift);
    }

    static bool Read(FILE* File, Settings& Out)
    {
        unsigned Fitted, On, Color, Level;
        if (!File || std::fscanf(File,"PH1 %u %u %u %u",&Fitted,&On,&Color,&Level)!=4 ||
            Fitted>AllSets || On>1 || Color>=std::size(Colors) || Level>=std::size(Levels))
            return false;
        Out={Fitted,On!=0,Color,Level};
        // Profiles from the first apartment build allowed decoration on its own.
        for (unsigned Room=0; Room<RoomCount; ++Room)
        {
            if (Out.Contains(2*Room+1))
                Out.SetRoomFit(Room,Fit::Decorated);
        }
        return true;
    }

    bool Write(FILE* File) const
    {
        return File && std::fprintf(File,"PH1 %u %u %u %u\n",Fitted,LightsOn?1u:0u,Color,Level)>0;
    }

    void Light(float (&Ambient)[3], float (&Diffuse)[3]) const
    {
        // Leave a little cool daylight from the window when the interior fixtures are off.
        constexpr float Daylight[] = {.073f,.092f,.13f};
        const float Power = LightsOn ? Levels[Level]*.01f : 0.f;
        for (unsigned I=0; I<3; ++I)
        {
            Ambient[I]=Daylight[I]+Colors[Color].RGB[I]*Power*.37f;
            Diffuse[I]=Colors[Color].RGB[I]*Power*.82f;
        }
    }
};
}
