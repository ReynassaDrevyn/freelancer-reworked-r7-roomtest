#pragma once

// Cabin axes are +Z forward. The outer sill is at the marked stock keel plane.
namespace rhino_bridge
{
inline constexpr Obstacle AirlockLockers[]{
    {-1.23f, -.845f, -4.45f, -3.71f},
    {.845f, 1.23f, -4.45f, -3.71f},
};
inline constexpr DeckLayout AirlockLayout{1.30f, -4.52f, 0.f, AirlockLockers, 2};
inline constexpr float InnerDoorZ = -1.40f;
inline constexpr float OuterDoorZ = 0.f;
inline constexpr float DoorHalfWidth = .74f;
inline constexpr float AirlockInclineAft = -3.60f;
inline constexpr float AirlockInclineFront = -1.48f;
inline constexpr float AirlockLandingRise = 1.06f;
inline constexpr float RampLength = 11.20f;
inline constexpr float RampHalfWidth = DoorHalfWidth;
inline constexpr float RampDrop = .36f;
inline constexpr float AirlockControlX = -.71f;
inline constexpr float AirlockControlZ = -.69f;
inline constexpr float AirlockShipFloor = -4.84f;
inline constexpr float AirlockShipForward = 4.5438f;
}
