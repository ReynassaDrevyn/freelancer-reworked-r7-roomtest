#pragma once

#include <algorithm>
#include <cmath>

namespace liberty
{
enum class Phase { Open, Closing, Moving, Opening };

struct Lift
{
    Phase State = Phase::Open;
    unsigned Level = 0;
    unsigned Target = 0;
    float Height = 0;
    float Velocity = 0;
    float Door = 1;
    bool Rider = false;

    bool Request(unsigned To)
    {
        if (To >= 102 || State != Phase::Open || To == Level)
            return false;
        Target = To;
        State = Phase::Closing;
        return true;
    }

    void Tick(float Dt, const float* Heights, bool InCab, bool InDoor)
    {
        if (State == Phase::Closing)
        {
            if (InDoor)
            {
                Target = Level;
                State = Phase::Opening;
                return;
            }
            Door = std::max(0.f, Door - Dt * 1.2f);
            if (Door == 0)
            {
                Rider = InCab;
                State = Phase::Moving;
            }
        }
        else if (State == Phase::Moving)
        {
            const float Distance = std::abs(Heights[Target] - Height);
            constexpr float Acceleration = 4.0f;
            const float Desired = std::min(22.f, std::sqrt(2.f * Acceleration * Distance));
            Velocity += std::clamp(Desired - Velocity, -Acceleration * Dt, Acceleration * Dt);
            if (Distance <= std::max(.002f, Velocity * Dt))
            {
                Height = Heights[Target];
                Level = Target;
                Velocity = 0;
                State = Phase::Opening;
            }
            else
                Height += std::copysign(Velocity * Dt, Heights[Target] - Height);
        }
        else if (State == Phase::Opening)
        {
            Door = std::min(1.f, Door + Dt * 1.25f);
            if (Door == 1)
            {
                Rider = false;
                State = Phase::Open;
            }
        }
    }

    bool Serves(unsigned Floor) const
    {
        return Level == Floor && State != Phase::Moving;
    }
};
}

