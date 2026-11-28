#pragma once

#include "rhino_deck_layout.h"
#include <algorithm>

namespace rhino_bridge
{
inline constexpr unsigned CargoDeck = 2;
inline constexpr float BoardingShipFloor = 1.425f;
inline constexpr float BayHalfWidth = 1.479f;
inline constexpr float BayAft = -1.631f;
inline constexpr float BayForward = 3.829f;
inline constexpr float LiftTravel = 3.825f - BoardingShipFloor;
inline constexpr float LiftControlX = .82f;
inline constexpr float LiftControlZ = 3.00f;
inline constexpr float HatchControlX = 1.197f;
inline constexpr float LiftCallX = -1.197f;
inline constexpr float LandingControlsZ = -2.08f;

inline constexpr float LoadingLandingHalfWidth = 1.59f;
inline constexpr float LoadingLandingAft = -5.88f;
inline constexpr float EngineeringFanPosition[]{1.545f, 1.43f, -4.07f};

// Authored loading landing and moving console in cabin axes.
inline constexpr Obstacle CargoObstacles[]{
    {-1.59f, -.85f, -5.50f, -4.37f},
    {1.05f, 1.58f, -3.10f, -2.54f},
    {.625f, 1.015f, 2.85f, 3.15f},
};
inline constexpr DeckLayout CargoLayout{LoadingLandingHalfWidth, LoadingLandingAft, BayForward,
                                        CargoObstacles, sizeof(CargoObstacles) / sizeof(*CargoObstacles)};

enum class CargoControl { None, Hatch, Lift, Call };

inline bool CargoLiftFootprint(float z)
{
    return z >= BayAft;
}

inline CargoControl CargoControlAt(float x, float z)
{
    const auto within = [=](float px, float pz, float reach)
    {
        const float dx = x - px, dz = z - pz;
        return dx*dx + dz*dz < reach*reach;
    };
    if (CargoLiftFootprint(z))
        return within(LiftControlX, LiftControlZ, 1.06f) ? CargoControl::Lift : CargoControl::None;
    if (within(HatchControlX, LandingControlsZ, 1.08f))
        return CargoControl::Hatch;
    if (within(LiftCallX, LandingControlsZ, 1.08f))
        return CargoControl::Call;
    return CargoControl::None;
}

struct CargoLift
{
    bool raise = false;
    bool hatchOpen = false;
    float height = 0.f;
    float doors = 0.f;

    bool AtDeck() const { return height == 0.f && !raise; }
    bool DoorsOpen() const { return hatchOpen && doors == 1.f; }
    float DoorAngle() const { return doors * 1.570796327f; }

    void Use(CargoControl control)
    {
        switch (control)
        {
            case CargoControl::Hatch:
                if (AtDeck())
                    hatchOpen = !hatchOpen;
                break;
            case CargoControl::Lift:
                if (raise || DoorsOpen())
                    raise = !raise;
                break;
            case CargoControl::Call:
                raise = false;
                break;
            case CargoControl::None:
                break;
        }
    }

    void Tick(float seconds)
    {
        constexpr float speed = .86f;
        constexpr float hingeRate = .82f;
        doors = std::clamp(doors + (hatchOpen ? hingeRate : -hingeRate) * seconds, 0.f, 1.f);
        if (!raise)
            height = std::max(0.f, height - speed * seconds);
        else if (DoorsOpen())
            height = std::min(LiftTravel, height + speed * seconds);
    }

    const char* Hint(CargoControl control) const
    {
        switch (control)
        {
            case CargoControl::Hatch:
                if (!AtDeck())
                    return "Lower cargo lift first";
                return hatchOpen ? "Close cargo hatch" : "Open cargo hatch";
            case CargoControl::Lift:
                if (raise)
                    return "Lower cargo lift";
                if (DoorsOpen())
                    return "Raise cargo lift";
                return hatchOpen ? "Wait for cargo hatch" : "Open cargo hatch first";
            case CargoControl::Call:
                return AtDeck() ? nullptr : "Call cargo lift";
            case CargoControl::None:
                return nullptr;
        }
        return nullptr;
    }
};

inline bool ViewFromCargoRoof(float z, float height)
{
    // The eye has cleared the hatch rim, including the motion of walking.
    return CargoLiftFootprint(z) && height >= LiftTravel - 1.69f + .14f;
}
}
