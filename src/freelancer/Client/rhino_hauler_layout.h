#pragma once

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string_view>

namespace rhino_hauler
{
constexpr float Floor = 1.425f;
constexpr float EyeHeight = 1.515f;
constexpr float Radius = .26f;
constexpr float SeatForward = 9.83f;
constexpr float SeatEye = 3.0f;
constexpr float ScreenForward = 10.825f;
constexpr float SpawnForward = -3.26f;
constexpr float HelmApproach = 8.6f;

inline float HalfWidth(float f)
{
    if (f < -1.64f)
        return 1.70f;
    if (f <= 3.56f)
        return 1.45f;
    if (f < 4.64f)
        return 1.45f-(f-3.56f)*(.86f/1.08f);
    if (f < 7.52f)
        return .59f+(f-4.64f)*(.05f/2.88f);
    return .59f;
}

inline bool Fits(float x,float f)
{
    const float aft = f-Radius, forward = f+Radius;
    if (aft < -4.03f || forward > 9.43f)
        return false;
    const float edge = std::fabs(x)+Radius;
    if (edge > std::min({HalfWidth(aft),HalfWidth(f),HalfWidth(forward)})-.026f)
        return false;
    return !(aft < -2.46f && edge > 1.045f);
}

struct Telemetry
{
    float speed{};
    float hull{};
    float shield{};
    float hold{};
    bool shieldFitted{};
    std::wstring_view system;
    std::wstring_view mode;
};

constexpr unsigned Aqua[] = {100,230,220};
constexpr unsigned Muted[] = {105,170,173};
constexpr unsigned Amber[] = {227,174,88};

template<class Text,class Line>
void Instruments(const Telemetry& data, Text text, Line line)
{
    wchar_t speed[24]{}, hull[24]{}, shield[24]{}, hold[24]{};
    std::swprintf(speed,std::size(speed),L"%.0f",data.speed);
    std::swprintf(hull,std::size(hull),L"HULL %3.0f%%",100.0*data.hull);
    if (data.shieldFitted)
        std::swprintf(shield,std::size(shield),L"SHLD %3.0f%%",100.0*data.shield);
    else
        std::swprintf(shield,std::size(shield),L"SHLD   --");
    std::swprintf(hold,std::size(hold),L"FREE %.0f",data.hold);

    text(.587f,2.821f,L"FLIGHT SYSTEM",.00265f,Muted);
    text(.587f,2.763f,data.system.substr(0,16),.00255f,Aqua);
    if (data.system.size()>16)
        text(.587f,2.728f,data.system.substr(16,16),.00255f,Aqua);
    text(.587f,2.661f,data.mode,.00345f,Aqua);
    text(.162f,2.819f,L"VELOCITY",.00285f,Muted);
    text(.152f,2.758f,speed,.0060f,Aqua);
    text(-.070f,2.752f,L"M/S",.0025f,Muted);
    text(-.254f,2.818f,L"SHIP STATUS",.00265f,Amber);
    text(-.254f,2.765f,hull,.0027f,Aqua);
    text(-.254f,2.713f,shield,.0027f,Aqua);
    text(-.254f,2.656f,hold,.0027f,Amber);

    line(.587f,.246f,2.785f,.002f,Muted);
    line(.164f,-.162f,2.785f,.002f,Muted);
    line(-.255f,-.592f,2.785f,.002f,Amber);
    line(.163f,-.162f,2.677f,.013f,Muted);
    line(.163f,.163f-.325f*std::clamp(data.speed/300.f,0.f,1.f),2.677f,.013f,Aqua);
}
}

