#pragma once

#include "base_walk_collision.h"

#include <limits>

enum class ESkateTrick { None, Ollie, Kickflip, Spin };

struct FSkateRun
{
    static constexpr float Tau = 6.28318530718f;
    static constexpr float DeckHeight = .16f;
    static constexpr float JumpSpeed = 5.2f;

    FWalkJump Jump;
    unsigned Score = 0;
    ESkateTrick Trick = ESkateTrick::None;
    ESkateTrick LastLanded = ESkateTrick::None;
    float Speed = 0.f;
    float Heading = 0.f;
    float AirTime = 0.f;
    float TrickTime = 0.f;
    float Pitch = 0.f;
    float Lean = 0.f;
    float ResultTime = 0.f;
    bool HitObstacle = false;

    static unsigned Points(ESkateTrick T)
    {
        switch (T)
        {
        case ESkateTrick::Ollie: return 100;
        case ESkateTrick::Kickflip: return 250;
        case ESkateTrick::Spin: return 350;
        default: return 0;
        }
    }

    static const char* Name(ESkateTrick T)
    {
        switch (T)
        {
        case ESkateTrick::Ollie: return "Ollie";
        case ESkateTrick::Kickflip: return "Kickflip";
        case ESkateTrick::Spin: return "360 spin";
        default: return "";
        }
    }

    void Ollie()
    {
        if (Jump.Airborne)
            return;
        Jump.Start(JumpSpeed);
        Trick = ESkateTrick::Ollie;
        AirTime = 0.f;
        TrickTime = 0.f;
        HitObstacle = false;
    }

    void StartTrick(ESkateTrick T)
    {
        // A late button press cannot start a trick that is unlikely to finish before landing.
        if (!Jump.Airborne || Trick != ESkateTrick::Ollie || AirTime > .40f ||
            Jump.Velocity < -.8f || (T != ESkateTrick::Kickflip && T != ESkateTrick::Spin))
            return;
        Trick = T;
        TrickTime = 0.f;
    }

    float TrickRotation(ESkateTrick T) const
    {
        if (Trick != T || !Jump.Airborne)
            return 0.f;
        const float T01 = std::clamp(TrickTime / .32f, 0.f, 1.f);
        return Tau * T01 * T01 * (3.f - 2.f*T01);
    }

    FWalkPoint Tick(FWalkPoint P, bool Push, bool Brake, float Steer, float Dt,
                    const FWalkRoomCollision& Collision)
    {
        if (Dt <= 0.f)
            return P;
        const bool Airborne = Jump.Airborne;
        if (!Airborne)
        {
            const float Acceleration = Brake ? -9.f : Push ? 5.8f : -1.45f;
            Speed = std::clamp(Speed + Acceleration*Dt, 0.f, 7.5f);
        }
        const float Turn = Airborne ? .62f : 2.f + (std::min)(Speed, 4.f) * .22f;
        Heading = std::remainder(Heading - Steer*Turn*Dt, Tau);
        const float Distance = Speed*Dt;
        const float DX = std::sin(Heading)*Distance, DZ = std::cos(Heading)*Distance;
        const auto Next = Airborne ? Jump.Tick(P, DX, DZ, Dt, Collision) :
            Distance > 0.f ? Collision.Move(P, DX, DZ) : P;
        const float Travel = std::hypot(Next.X-P.X, Next.Z-P.Z);
        if (Distance > .005f && Travel < Distance*.55f)
        {
            Speed *= .30f;
            HitObstacle |= Airborne;
        }

        const float Balance = 1.f-std::exp(-12.f*Dt);
        const float TargetPitch = Airborne
            ? -.22f*std::clamp(Jump.Velocity/JumpSpeed,-1.f,1.f)
            : Travel > .001f ? -std::clamp(std::atan2(Next.Y-P.Y,Travel),-.55f,.55f) : 0.f;
        Pitch += (TargetPitch-Pitch)*Balance;
        Lean += (.27f*Steer*(std::min)(Speed/4.f,1.f)-Lean)*Balance;

        ResultTime = (std::max)(0.f, ResultTime-Dt);
        if (Airborne)
        {
            AirTime += Dt;
            TrickTime += Dt;
            if (!Jump.Airborne)
            {
                const bool Complete = Trick == ESkateTrick::Ollie || TrickTime >= .32f;
                if (!HitObstacle && Complete && AirTime >= .20f)
                {
                    const unsigned Award = Points(Trick);
                    Score += (std::min)(Award, (std::numeric_limits<unsigned>::max)()-Score);
                    LastLanded = Trick;
                    ResultTime = 1.8f;
                }
                Trick = ESkateTrick::None;
            }
        }
        return Next;
    }

    void BoardTransform(FWalkPoint P, float (&Out)[12]) const
    {
        // Yaw, bank/flip about the board's length, then pitch along the ramp.
        const float Yaw = Heading + TrickRotation(ESkateTrick::Spin);
        const float Roll = Lean + TrickRotation(ESkateTrick::Kickflip);
        const float C = std::cos(Yaw), S = std::sin(Yaw);
        const float Cr = std::cos(Roll), Sr = std::sin(Roll);
        const float Cp = std::cos(Pitch), Sp = std::sin(Pitch);
        Out[0]= C*Cr; Out[1]= -C*Sr*Cp + S*Sp; Out[2]= C*Sr*Sp + S*Cp;
        Out[3]= Sr;   Out[4]= Cr*Cp;           Out[5]= -Cr*Sp;
        Out[6]=-S*Cr; Out[7]= S*Sr*Cp + C*Sp; Out[8]= -S*Sr*Sp + C*Cp;
        Out[9]=P.X;   Out[10]=P.Y;            Out[11]=P.Z;
    }
};
