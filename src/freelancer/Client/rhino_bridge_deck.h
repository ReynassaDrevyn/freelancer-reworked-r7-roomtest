#pragma once

#include "base_walk_math.h"
#include "rhino_deck_layout.h"
#include "rhino_airlock_layout.h"
#include "rhino_cargo_lift.h"

#include <algorithm>

namespace rhino_bridge
{
constexpr float BodyRadius = .29f;
constexpr float HelmX = 2.03f;
constexpr float HelmZ = 1.44f;
constexpr unsigned CrewDeck = 1;
constexpr unsigned AirlockDeck = 3;

inline constexpr const char* DeckModels[]{
    "cockpits\\liberty\\models\\rhino_bridge.3db",
    "cockpits\\liberty\\models\\rhino_crew.3db",
    "cockpits\\liberty\\models\\rhino_loading_bay.3db",
    "cockpits\\liberty\\models\\rhino_airlock.3db"
};
inline constexpr const char* DeckNames[]{
    "Deck 1 - Bridge", "Deck 2 - Crew Quarters",
    "Deck 3 - Cargo and Engineering", "Deck 4 - Airlock"
};
inline constexpr float DeckShipFloors[]{2.3f, -1.f, BoardingShipFloor, AirlockShipFloor};

struct Airlock
{
    bool exterior = false;
    bool extendRamp = false;
    float inner = 1.f;
    float outer = 0.f;
    float ramp = 0.f;

    void Tick(float seconds)
    {
        const float doorStep = seconds * 1.22f;
        if (exterior)
        {
            inner = std::max(0.f, inner - doorStep);
            if (inner == 0.f)
                outer = std::min(1.f, outer + doorStep);
        }
        else
        {
            outer = std::max(0.f, outer - doorStep);
            if (outer == 0.f)
                inner = std::min(1.f, inner + doorStep);
        }
        ramp = std::clamp(ramp + seconds * (extendRamp ? .47f : -.47f), 0.f, 1.f);
    }

    bool OuterOpen() const { return exterior && outer == 1.f; }
    bool RampReady() const { return extendRamp && ramp == 1.f; }
};

inline const DeckLayout& LayoutFor(unsigned deck)
{
    if (deck == CargoDeck)
        return CargoLayout;
    return deck == AirlockDeck ? AirlockLayout : Layouts[deck];
}

inline float AirlockServiceProgress(float z)
{
    return std::clamp((AirlockInclineFront - z) /
                      (AirlockInclineFront - AirlockInclineAft), 0.f, 1.f);
}

inline float AirlockFloor(float z)
{
    if (z > OuterDoorZ)
        return -RampDrop * std::min(1.f, (z - OuterDoorZ) / RampLength);
    return AirlockLandingRise * AirlockServiceProgress(z);
}

inline bool Near(float x, float z, float targetX, float targetZ, float range)
{
    const float dx = x - targetX, dz = z - targetZ;
    return dx*dx + dz*dz < range*range;
}

inline bool MayStand(float x, float z, unsigned deck = 0, const Airlock* airlock = nullptr,
                     const CargoLift* lift = nullptr)
{
    const DeckLayout& layout = LayoutFor(deck);
    if (deck == AirlockDeck)
    {
        if (!airlock)
            return false;
        if (z >= OuterDoorZ)
            return airlock->OuterOpen() && airlock->RampReady() &&
                   std::abs(x) <= RampHalfWidth - BodyRadius &&
                   z <= OuterDoorZ + RampLength - BodyRadius;

        const float halfWidth = DoorHalfWidth + .53f * AirlockServiceProgress(z);
        if (std::abs(x) > halfWidth - BodyRadius)
            return false;
        if (std::abs(z - InnerDoorZ) < BodyRadius + .11f && airlock->inner < 1.f)
            return false;
        if (z > OuterDoorZ - BodyRadius - .11f && (!airlock->OuterOpen() || !airlock->RampReady()))
            return false;
    }
    if (deck == CargoDeck && z > BayAft - BodyRadius)
    {
        if (std::abs(x) > BayHalfWidth - BodyRadius)
            return false;
        // While the platform is away, the rear gates close on the seam.
        if (lift && !lift->AtDeck() && std::abs(z - BayAft) < BodyRadius)
            return false;
    }
    if (std::abs(x) > layout.width - BodyRadius ||
        z < layout.aft + BodyRadius || (deck != AirlockDeck && z > layout.forward - BodyRadius))
        return false;
    for (unsigned i = 0; i < layout.count; ++i)
    {
        auto const& box = layout.obstacles[i];
        if (x > box.left - BodyRadius && x < box.right + BodyRadius &&
            z > box.aft - BodyRadius && z < box.forward + BodyRadius)
            return false;
    }
    return deck != 0 || !Near(x, z, HelmX, HelmZ, .56f);
}

inline bool NearHelm(FBaseWalkPose const& pose)
{
    return Near(pose.Position[0], pose.Position[2], HelmX, HelmZ, 1.54f);
}

inline bool Step(FBaseWalkPose& pose, float forward, float strafe, float seconds, unsigned deck, bool running,
                 const Airlock* airlock = nullptr, const CargoLift* lift = nullptr)
{
    FBaseWalkPose next = pose;
    if (!next.Step(forward, strafe, running, seconds))
        return false;
    const float x = pose.Position[0];
    const float z = pose.Position[2];
    if (MayStand(next.Position[0], z, deck, airlock, lift))
        pose.Position[0] = next.Position[0];
    if (MayStand(pose.Position[0], next.Position[2], deck, airlock, lift))
        pose.Position[2] = next.Position[2];
    return x != pose.Position[0] || z != pose.Position[2];
}

// A bridge-local forward axis of +Z corresponds to the ship's native -Z.
inline void ToShipFrame(const float* ship, const float* local, float* world)
{
    for (unsigned row = 0; row != 3; ++row)
    {
        const unsigned i = row * 3;
        for (unsigned column = 0; column != 3; ++column)
            world[i + column] = -ship[i] * local[column] +
                 ship[i + 1] * local[column + 3] - ship[i + 2] * local[column + 6];
        world[9 + row] = ship[9 + row] - ship[i] * local[9] +
                         ship[i + 1] * local[10] - ship[i + 2] * local[11];
    }
}
}

