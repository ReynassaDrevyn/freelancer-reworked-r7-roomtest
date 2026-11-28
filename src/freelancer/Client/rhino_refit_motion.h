#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace rhino_refit
{
constexpr float BodyRadius = .29f;
constexpr float BodyHeight = 1.86f;
constexpr float EyeHeight = 1.69f;
constexpr float BridgeFloor = 1.10f;
constexpr float CargoFloor = 1.425f;
constexpr float CrewFloor = -1.00f;
constexpr float ServiceFloor = -2.40f;
constexpr float Sill = -4.84f;
constexpr float Keel = 4.5438069f;
constexpr float CargoRear = -1.43f;
constexpr float CargoTravel = 2.40f;
constexpr float RampRun = 11.20f;
constexpr float RampDrop = .36f;
constexpr float RampStage = .86f;
constexpr unsigned RampCount = 14;
constexpr float RampStride = (RampRun - RampStage) / (RampCount - 1);
constexpr float RampPitch = .0321318f;

enum class Deck { Bridge, Cargo, Quarters, Utility, Airlock };
enum class Lift { Aft, Forward, Step };
enum class Station { None, Aft, Forward, Step, BayDoors, Cargo, CargoCall, Airlock, Helm };

struct Rectangle { float left, right, aft, forward; };
struct Obstacle { float left, right, aft, forward, low, high; };
struct Placement { float x, y, f; };

constexpr Rectangle AftCar{-.58f,.58f,-5.39f,-4.15f};
constexpr Rectangle ForeCar{-.58f,.58f,4.64f,5.825f};
constexpr Rectangle StepCar{-.573f,.573f,2.87f,3.625f};
constexpr Rectangle CargoCar{-1.35f,1.35f,CargoRear,3.62f};
constexpr Obstacle CargoConsole{.91f,1.142f,2.928f,3.14f,0.f,1.095f};
constexpr float BaySwitchX = 1.197f;
constexpr float BaySwitchF = -2.08f;
constexpr float CarSwitchX = 1.024f;
constexpr float CarSwitchF = 3.01f;
constexpr Rectangle Stair{-.825f,.92f,1.83f,2.95f};
constexpr Rectangle BridgeRoute[]{
    {-.685f,.685f,5.825f,7.52f}, {-.64f,.64f,7.52f,8.54f},
    {-.68f,.68f,8.54f,10.15f}, {-.63f,.63f,10.15f,10.91f}
};
constexpr Rectangle CargoLanding[]{
    {-1.76f,1.76f,-4.15f,-1.68f}, {-1.33f,1.33f,-1.68f,CargoRear}
};
constexpr Rectangle QuartersRoute[]{
    {-1.865f,1.865f,-4.15f,-1.35f}, {-.57f,1.71f,-1.35f,1.30f},
    {-1.83f,-.81f,-1.35f,3.65f}, {-.83f,-.55f,-.69f,.23f},
    {-1.83f,.54f,3.65f,4.45f}, {-.62f,.54f,4.45f,4.64f}
};
constexpr Rectangle ServiceRoute[]{
    {.92f,1.68f,1.83f,2.95f}, {.573f,1.68f,2.95f,4.11f}
};

constexpr float Clamp(float x) { return std::clamp(x,0.f,1.f); }

inline float Toward(float current, float target, float delta)
{
    if (current < target)
        return std::min(current + delta,target);
    return std::max(current - delta,target);
}

constexpr bool In(const Rectangle& area,float x,float f,float margin=0.f)
{
    constexpr float edge=.0002f;
    return x >= area.left+margin-edge && x <= area.right-margin+edge &&
           f >= area.aft+margin-edge && f <= area.forward-margin+edge;
}

template<std::size_t N>
bool InAny(const Rectangle (&areas)[N],float x,float f)
{
    return std::any_of(std::begin(areas),std::end(areas),
                      [=](const Rectangle& area){ return In(area,x,f); });
}

inline bool Near(float x,float f,float cx,float cf,float radius)
{
    return (x-cx)*(x-cx)+(f-cf)*(f-cf)<=radius*radius;
}

struct Move
{
    bool active = false;
    bool riding = false;
    Lift lift = Lift::Aft;
    Deck destination = Deck::Bridge;
    float target = 0.f;
};

struct State
{
    Deck deck = Deck::Bridge;
    bool seated = false;
    bool raiseCargo = false;
    bool openHatch = false;
    bool deployRamp = false;
    float cargo = 0.f;
    float doors = 0.f;
    float air = 0.f;
    std::array<float,3> lifts{CargoFloor,BridgeFloor,ServiceFloor};
    Move move;

    float& Car(Lift id) { return lifts[static_cast<unsigned>(id)]; }
    float Car(Lift id) const { return lifts[static_cast<unsigned>(id)]; }
    bool At(Lift id,float level) const { return Car(id)==level; }
    bool RampReady() const { return deployRamp && air==1.f; }
    bool CargoAtDeck() const { return !raiseCargo && cargo==0.f; }

    bool HatchReady() const { return openHatch && doors==1.f; }

    const char* CargoHint(Station control) const
    {
        switch (control)
        {
        case Station::BayDoors:
            if (!CargoAtDeck())
                return "Lower cargo elevator first";
            return openHatch ? "Close bay doors" : "Open bay doors";
        case Station::Cargo:
            if (raiseCargo)
                return "Lower cargo elevator";
            if (HatchReady())
                return "Raise cargo elevator";
            return openHatch ? "Wait for bay doors" : "Open bay doors first";
        case Station::CargoCall:
            return CargoAtDeck() ? nullptr : "Call cargo elevator";
        default:
            return nullptr;
        }
    }

    void UseCargo(Station control)
    {
        switch (control)
        {
        case Station::BayDoors:
            if (CargoAtDeck())
                openHatch=!openHatch;
            break;
        case Station::Cargo:
            if (raiseCargo || HatchReady())
                raiseCargo=!raiseCargo;
            break;
        case Station::CargoCall:
            raiseCargo=false;
            break;
        default:
            break;
        }
    }

    void Start(Lift lift,float floor,Deck destination,bool ride)
    {
        move={Car(lift)!=floor,ride,lift,destination,floor};
    }

    void Tick(float dt)
    {
        doors=Toward(doors,openHatch?1.f:0.f,dt*.82f);
        if (!raiseCargo || HatchReady())
            cargo=Toward(cargo,raiseCargo?CargoTravel:0.f,dt*.86f);
        if (deck==Deck::Airlock && !move.active)
            air=Toward(air,deployRamp?1.f:0.f,dt*.24f);
        if (move.active)
        {
            float& level=Car(move.lift);
            level=Toward(level,move.target,dt*1.60f);
            if (level==move.target)
            {
                if (move.riding)
                    deck=move.destination;
                move.active=false;
            }
        }
    }

    void FollowStair(float x,float f)
    {
        if (f<Stair.aft || f>Stair.forward)
            return;
        if (deck==Deck::Quarters && x>Stair.left+.002f)
            deck=Deck::Utility;
        else if (deck==Deck::Utility && x<Stair.left-.002f)
            deck=Deck::Quarters;
    }

    float Floor(float x,float f) const
    {
        if (move.active && move.riding)
            return Car(move.lift);
        switch (deck)
        {
        case Deck::Bridge: return BridgeFloor;
        case Deck::Cargo: return CargoFloor+(In(CargoCar,x,f)?cargo:0.f);
        case Deck::Quarters: return CrewFloor;
        case Deck::Utility:
            if (In(Stair,x,f))
                return CrewFloor+(ServiceFloor-CrewFloor)*Clamp((x-Stair.left)/(Stair.right-Stair.left));
            return ServiceFloor;
        case Deck::Airlock: return Sill-RampDrop*Clamp((f-Keel)/RampRun);
        }
        return 0.f;
    }

    bool Support(float x,float f,bool onCargo) const
    {
        switch (deck)
        {
        case Deck::Bridge:
            return InAny(BridgeRoute,x,f) || (At(Lift::Forward,BridgeFloor) && In(ForeCar,x,f));
        case Deck::Cargo:
            if (onCargo && !CargoAtDeck())
                return In(CargoCar,x,f);
            if (!CargoAtDeck() && f > -1.565f)
                return false;
            return InAny(CargoLanding,x,f) || (At(Lift::Aft,CargoFloor) && In(AftCar,x,f)) ||
                   (CargoAtDeck() && In(CargoCar,x,f));
        case Deck::Quarters:
            return InAny(QuartersRoute,x,f) || In(Stair,x,f) ||
                   (At(Lift::Aft,CrewFloor) && In(AftCar,x,f)) ||
                   (At(Lift::Forward,CrewFloor) && In(ForeCar,x,f));
        case Deck::Utility:
            return InAny(ServiceRoute,x,f) || In(Stair,x,f) ||
                   (f>=Stair.aft-.29f && f<=Stair.forward+.29f && x<=Stair.left && InAny(QuartersRoute,x,f)) ||
                   (At(Lift::Step,ServiceFloor) && In(StepCar,x,f));
        case Deck::Airlock:
            return RampReady() ? In({-.700f,.700f,2.87f,Keel+RampRun},x,f) : In(StepCar,x,f);
        }
        return false;
    }

    Station Find(float x,float f) const
    {
        if (move.active || seated)
            return Station::None;
        switch (deck)
        {
        case Deck::Bridge:
            if (Near(x,f,0.f,5.64f,.84f))
                return Station::Forward;
            if (Near(x,f,0.f,9.13f,.47f))
                return Station::Helm;
            break;
        case Deck::Cargo:
            if (Near(x,f,0.f,-4.16f,.88f))
                return Station::Aft;
            if (In(CargoCar,x,f,.28f))
                return Near(x,f,CarSwitchX,CarSwitchF,1.13f) ? Station::Cargo : Station::None;
            if (Near(x,f,BaySwitchX,BaySwitchF,1.01f))
                return Station::BayDoors;
            if (Near(x,f,-BaySwitchX,BaySwitchF,1.01f))
                return Station::CargoCall;
            break;
        case Deck::Quarters:
            if (Near(x,f,0.f,-4.16f,.91f))
                return Station::Aft;
            if (Near(x,f,0.f,4.63f,.86f))
                return Station::Forward;
            break;
        case Deck::Utility:
            if (Near(x,f,.41f,3.25f,.88f))
                return Station::Step;
            break;
        case Deck::Airlock:
            if (Near(x,f,0.f,3.22f,.47f) && f<=3.545f)
                return Station::Airlock;
            break;
        }
        return Station::None;
    }
};

constexpr float Phase(float frame,float a,float b) { return Clamp((frame-a)/(b-a)); }
constexpr float RampFrame(float phase) { return 235.f+phase*68.f; }
constexpr float Isolation(float frame) { return Phase(frame,235.f,244.f); }
constexpr float Outer(float frame) { return Phase(frame,244.f,252.f); }
constexpr float Settle(float frame) { return Phase(frame,292.f,297.f); }
constexpr float Guards(float frame) { return Phase(frame,297.f,303.f); }

constexpr Placement RampPosition(unsigned i,float frame)
{
    const float parked=Keel-RampStage-.052f;
    const float shipEdge=Keel+.004f;
    const float travel=Phase(frame,252.f,261.f);
    const float extension=Phase(frame,261.f,292.f);
    const float settle=Settle(frame);
    const float base=Sill+.036f+i*.040f;
    const float grade=Sill-RampDrop*i*RampStride/RampRun+.0006f*i;
    return {0.f,base+(grade-base)*settle,
            parked+(shipEdge-parked)*travel+i*RampStride*extension};
}

inline bool Blocks(const Obstacle& bounds,float x,float f,float foot,float ceiling)
{
    if (bounds.high<=foot+.018f || bounds.low>=ceiling)
        return false;
    const float dx=std::max({bounds.left-x,0.f,x-bounds.right});
    const float df=std::max({bounds.aft-f,0.f,f-bounds.forward});
    return dx*dx+df*df<BodyRadius*BodyRadius;
}
}
