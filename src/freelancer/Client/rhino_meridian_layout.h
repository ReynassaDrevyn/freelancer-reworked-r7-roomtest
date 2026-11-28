#pragma once

#include "rhino_refit_motion.h"

namespace rhino_meridian
{
using rhino_refit::Rectangle;
enum Deck : unsigned { Cockpit, Cargo, Crew, Operations, DeckCount };
enum class Control { None, LiftDoor, Pilot, BayDoors, CargoElevator, Recall, HoloTable };

constexpr float DeckFloor[]{1.425f, rhino_refit::CargoFloor, 0.f, 0.f};
constexpr float Eye = 1.515f;
constexpr float Radius = .235f;
constexpr float SeatEye = 3.f;
constexpr float SeatForward = 9.83f;
constexpr float StandForward = 9.05f;
constexpr float LiftDoorForward[]{4.67f, -4.12f, -5.77f, -4.8f};
constexpr float TableForward = 2.30f;
constexpr float TableHeight = 1.66f;
constexpr float TableRadius = .76f;
constexpr Rectangle CrewSolids[]{
    {-4.56f,-2.80f,1.74f,2.02f}, {-1.51f,1.51f,1.74f,2.02f},
    {2.80f,4.56f,1.74f,2.02f}, {-.102f,.102f,1.96f,5.25f},
    {-4.56f,-1.33f,-2.40f,-2.25f},
    {-1.50f,-1.31f,-2.25f,-.91f}, {-1.50f,-1.31f,.38f,1.80f},
    {-4.48f,-3.17f,-.28f,1.82f}, {-4.40f,-2.11f,-2.21f,-1.65f},
    {-4.46f,-3.15f,2.57f,4.83f}, {3.15f,4.46f,2.57f,4.83f},
    {-1.56f,-.29f,4.59f,5.19f}, {.29f,1.56f,4.59f,5.19f},
    {.24f,1.02f,2.74f,3.52f}, {-1.02f,-.24f,2.74f,3.52f},
    {-4.49f,-1.97f,-5.59f,-4.89f}, {2.45f,3.77f,-4.67f,-3.99f},
    {3.54f,4.23f,-5.31f,-4.39f},
    {3.88f,4.55f,-2.43f,.92f}, {2.54f,3.40f,-1.67f,.29f}
};
constexpr Rectangle OpsSolids[]{
    {-3.2f,-.74f,-.68f,-.47f}, {.74f,3.2f,-.68f,-.47f},
    {-3.15f,-1.76f,-4.56f,-1.10f}, {1.65f,3.15f,-4.46f,-1.30f},
    {-3.16f,-2.54f,.15f,3.93f}, {2.54f,3.16f,.15f,3.93f},
    {-2.60f,2.60f,4.06f,4.70f}
};
constexpr Rectangle CargoSolids[]{
    {-1.68f,-1.05f,-3.98f,-2.83f}, {1.10f,1.70f,-3.96f,-2.73f},
    {1.12f,1.44f,-2.35f,-2.07f}, {-1.44f,-1.12f,-2.35f,-2.07f}
};
constexpr Rectangle CarSolids[]{
    {-1.34f,-.79f,-.96f,1.49f}, {.90f,1.34f,2.75f,3.19f}
};

inline bool Hits(const Rectangle& r,float x,float f)
{
    const float dx=x-std::clamp(x,r.left,r.right);
    const float df=f-std::clamp(f,r.aft,r.forward);
    return dx*dx+df*df < Radius*Radius;
}

template<std::size_t N>
bool Clear(const Rectangle (&solids)[N],float x,float f)
{
    return std::none_of(std::begin(solids),std::end(solids),
        [=](const Rectangle& r) { return Hits(r,x,f); });
}

using CargoState = rhino_refit::State;

inline bool OnCar(float x,float f)
{
    return rhino_refit::In(rhino_refit::CargoCar,x,f);
}

inline bool Fits(Deck deck,float x,float f,const CargoState& cargo,bool riding)
{
    if (deck == Cockpit)
    {
        const bool nextToEquipment=std::abs(f-5.05f)<.51f || std::abs(f-6.74f)<.51f;
        const float width=nextToEquipment ? .441f : f<7.52f ? .575f : .55f;
        return std::abs(x)+Radius<=width && f>=4.75f+Radius && f<=9.38f-Radius;
    }
    if (deck == Cargo)
    {
        if (riding && !cargo.CargoAtDeck())
            return rhino_refit::In(rhino_refit::CargoCar,x,f,Radius) && Clear(CarSolids,x,f);
        if (!cargo.CargoAtDeck() && f+Radius > -1.53f)
            return false;
        const float halfWidth=f+Radius < -1.53f ? 1.69f : 1.325f;
        return std::abs(x)+Radius<=halfWidth && f>=-4.10f+Radius &&
               f<=3.60f-Radius && Clear(CargoSolids,x,f) && Clear(CarSolids,x,f);
    }
    if (deck == Crew)
        return std::abs(x)+Radius<=4.51f && f-Radius>=-5.70f && f+Radius<=5.21f &&
               Clear(CrewSolids,x,f);
    if (std::abs(x)+Radius > 3.16f || f-Radius < -4.75f || f+Radius > 4.70f)
        return false;
    const float df=f-TableForward;
    const float reach=TableRadius+Radius;
    return Clear(OpsSolids,x,f) && x*x+df*df>=reach*reach;
}

inline Control Find(Deck deck,float x,float f,const CargoState& cargo)
{
    using rhino_refit::Near;
    if (Near(x,f,0.f,LiftDoorForward[deck]+.29f,.60f))
        return Control::LiftDoor;
    if (deck == Cockpit && f >= 8.60f)
        return Control::Pilot;
    if (deck == Operations && Near(x,f,0.f,TableForward,TableRadius+.68f))
        return Control::HoloTable;
    if (deck == Cargo)
    {
        if (Near(x,f,1.10f,-2.13f,.76f))
            return Control::BayDoors;
        if (Near(x,f,-1.15f,-2.13f,.58f) && !cargo.CargoAtDeck())
            return Control::Recall;
        if (OnCar(x,f) && Near(x,f,.63f,2.99f,1.09f))
            return Control::CargoElevator;
    }
    return Control::None;
}

inline rhino_refit::Station CargoStation(Control control)
{
    switch (control)
    {
    case Control::BayDoors: return rhino_refit::Station::BayDoors;
    case Control::CargoElevator: return rhino_refit::Station::Cargo;
    case Control::Recall: return rhino_refit::Station::CargoCall;
    default: return rhino_refit::Station::None;
    }
}
}

