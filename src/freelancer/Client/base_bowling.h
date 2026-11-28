#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace bowling
{
constexpr int LaneCount = 3;
constexpr int PinCount = 10;
constexpr int MaxFrames = 10;
constexpr float Deck = .032f;
constexpr float TerminalZ = -2.55f;
constexpr float TerminalOffset = .98f;
constexpr float ApproachZ = -1.90f;
constexpr float LaneCenter(int Lane) { return 3.2f-3.2f*Lane; }
constexpr float PinFront = 16.8f;

struct Settings
{
    int Frames = 10;
    int BallWeight = 13;
    bool Bumpers = false;
};

struct Frame
{
    std::array<int,3> Rolls{};
    int Count = 0;
};

struct Game
{
    std::array<Frame,MaxFrames> Frames{};
    int Length = 10;
    int Index = 0;
    int Standing = PinCount;
    bool Finished = false;

    explicit Game(int Count = MaxFrames) : Length(std::clamp(Count,1,MaxFrames)) {}

    // Returns whether the next delivery needs a fresh rack.
    bool Record(int Knocked)
    {
        if (Finished)
            return false;
        Knocked = std::clamp(Knocked,0,Standing);
        auto& F = Frames[Index];
        F.Rolls[F.Count++] = Knocked;
        Standing -= Knocked;
        if (Index != Length-1)
        {
            if (F.Rolls[0] == PinCount || F.Count == 2)
            {
                ++Index;
                Standing = PinCount;
                return true;
            }
            return false;
        }
        const bool Strike = F.Rolls[0] == PinCount;
        const bool Spare = !Strike && F.Count >= 2 && F.Rolls[0]+F.Rolls[1] == PinCount;
        Finished = F.Count == 3 || (F.Count == 2 && !Strike && !Spare);
        if (Finished)
            return false;
        const bool Fresh = (F.Count == 1 && Strike) ||
            (F.Count == 2 && (Spare || F.Rolls[1] == PinCount));
        if (Fresh)
            Standing = PinCount;
        return Fresh;
    }

    int Value(int I) const
    {
        const auto& F = Frames[I];
        if (I == Length-1)
            return Finished ? F.Rolls[0]+F.Rolls[1]+F.Rolls[2] : -1;
        if (!F.Count || (F.Rolls[0] != PinCount && F.Count != 2))
            return -1;
        const bool Strike = F.Rolls[0] == PinCount;
        const bool Spare = !Strike && F.Rolls[0]+F.Rolls[1] == PinCount;
        if (!Strike && !Spare)
            return F.Rolls[0]+F.Rolls[1];
        int Bonus = Strike ? 2 : 1;
        int Total = PinCount;
        for (int Next = I+1; Next < Length; ++Next)
        {
            for (int Delivery = 0; Delivery < Frames[Next].Count; ++Delivery)
            {
                Total += Frames[Next].Rolls[Delivery];
                if (--Bonus == 0)
                    return Total;
            }
        }
        return -1;
    }

    int Cumulative(int End) const
    {
        int Total = 0;
        for (int I = 0; I <= End; ++I)
        {
            const int F = Value(I);
            if (F < 0)
                return -1;
            Total += F;
        }
        return Total;
    }

    int Score() const
    {
        int Total = 0;
        for (int I = 0; I < Length; ++I)
        {
            const int F = Value(I);
            if (F < 0)
                break;
            Total += F;
        }
        return Total;
    }

    bool IsSpare(int I, int Delivery) const
    {
        const auto& R = Frames[I].Rolls;
        if (Delivery == 1)
            return R[0] < PinCount && R[0]+R[1] == PinCount;
        return Delivery == 2 && R[0] == PinCount && R[1] < PinCount && R[1]+R[2] == PinCount;
    }
};

struct Pin
{
    float X = 0.f, Z = 0.f;
    float VX = 0.f, VZ = 0.f;
    float Fall = 0.f;
    float NX = 0.f, NZ = 1.f;
    bool Down = false;
    bool Cleared = false;
};

enum class Phase { Ready, Rolling, ResetDelay };
enum class Result { None, Gutter, Strike, Spare, Pins };

struct Lane
{
    Game ScoreSheet;
    Settings Options;
    std::array<Pin,PinCount> Pins{};
    bool Started = false;
    Phase State = Phase::Ready;
    Result Last = Result::None;
    int LastPins = 0;
    float Aim = .30f;
    float Power = .72f;
    float BallX = 0.f, BallZ = .12f, BallY = Deck+.118f, Angle = 0.f;
    float VX = 0.f, VZ = 0.f;
    float Timer = 0.f;
    bool Gutter = false;
    bool NewRack = false;
    std::uint16_t BallContacts = 0;
    int StandingBefore = PinCount;

    Lane() { PlaceRack(true); }

    void PlaceRack(bool Full)
    {
        int I = 0;
        for (int Row = 0; Row < 4; ++Row)
        {
            for (int Column = 0; Column <= Row; ++Column)
            {
                const bool Down = !Full && Pins[I].Down;
                Pins[I++] = {(Column-Row*.5f)*.302f, PinFront+Row*.263f, 0,0,
                             Down ? 1.57f : 0.f, 0,1, Down, Down};
            }
        }
    }

    void Start(Settings S)
    {
        *this = Lane{};
        Options = S;
        ScoreSheet = Game(S.Frames);
        Started = true;
    }

    int Standing() const
    {
        return static_cast<int>(std::count_if(Pins.begin(),Pins.end(),[](const Pin& P){return !P.Down;}));
    }

    void Deliver()
    {
        if (!Started || State != Phase::Ready || ScoreSheet.Finished)
            return;
        State = Phase::Rolling;
        StandingBefore = Standing();
        Gutter = false;
        BallContacts = 0;
        Timer = 0.f;
        VZ = 4.6f+5.4f*Power;
        VX = Aim/PinFront*VZ;
        Last = Result::None;
    }

    static void Tip(Pin& P, float DX, float DZ, float Force)
    {
        P.Down = true;
        P.NX = DX;
        P.NZ = DZ;
        P.VX = DX*Force;
        P.VZ = DZ*Force;
    }

    void AdvancePins(float Dt)
    {
        for (auto& P : Pins)
        {
            if (!P.Down || P.Cleared)
                continue;
            P.Fall = (std::min)(1.57f,P.Fall+Dt*7.5f);
            P.X = std::clamp(P.X+P.VX*Dt,-1.16f,1.16f);
            P.Z = std::clamp(P.Z+P.VZ*Dt,16.0f,20.23f);
            for (auto& Q : Pins)
            {
                const float DX = Q.X-P.X, DZ = Q.Z-P.Z;
                const float Gap = DX*DX+DZ*DZ;
                if (Q.Down || Gap >= .232f*.232f || Gap < 1e-7f)
                    continue;
                const float D = std::sqrt(Gap);
                const float Transfer = (P.VX*DX+P.VZ*DZ)/D;
                if (Transfer > .64f)
                {
                    Tip(Q,DX/D,DZ/D,Transfer*.79f);
                    P.VX *= .72f;
                    P.VZ *= .72f;
                }
            }
            const float Drag = std::exp(-2.8f*Dt);
            P.VX *= Drag;
            P.VZ *= Drag;
        }
    }

    void StepBall(float Dt)
    {
        if (BallZ >= 20.24f)
            return;
        BallZ += (std::max)(VZ,2.f)*Dt;
        Angle += std::hypot(VX,VZ)*Dt/.118f;
        if (Gutter)
        {
            BallY = (std::max)(-.075f,BallY-Dt*1.3f);
            return;
        }
        BallX += VX*Dt;
        if (std::abs(BallX) >= 1.03f)
        {
            if (Options.Bumpers)
            {
                BallX = std::copysign(1.03f,BallX);
                VX *= -.78f;
            }
            else
            {
                Gutter = true;
                BallX = std::copysign(1.18f,BallX);
                return;
            }
        }
        if (BallZ < PinFront-.23f)
            return;
        const float Weight = .74f+.020f*Options.BallWeight;
        for (unsigned I = 0; I < Pins.size(); ++I)
        {
            auto& P = Pins[I];
            const std::uint16_t Bit = static_cast<std::uint16_t>(1u<<I);
            const float DX = P.X-BallX, DZ = P.Z-BallZ;
            const float Gap = DX*DX+DZ*DZ;
            if (P.Down || (BallContacts&Bit) || Gap > .205f*.205f || Gap < 1e-7f)
                continue;
            const float D = std::sqrt(Gap);
            Tip(P,DX/D,DZ/D,Weight*(2.25f+.51f*VZ));
            BallContacts |= Bit;
            VX -= .44f*DX/D;
            VZ *= .92f;
        }
    }

    void Tick(float Seconds)
    {
        if (State == Phase::Ready || Seconds <= 0.f)
            return;
        const int Steps = (std::max)(1,static_cast<int>(std::ceil(Seconds*120.f)));
        const float Dt = Seconds/Steps;
        for (int I=0; I<Steps; ++I)
        {
            if (State == Phase::Rolling)
            {
                StepBall(Dt);
                AdvancePins(Dt);
                if (BallZ >= 20.24f)
                    Timer += Dt;
                if (Timer >= .30f)
                {
                    const int F = ScoreSheet.Index, D = ScoreSheet.Frames[F].Count;
                    LastPins = StandingBefore-Standing();
                    NewRack = ScoreSheet.Record(LastPins);
                    Last = Gutter ? Result::Gutter : ScoreSheet.IsSpare(F,D) ? Result::Spare :
                        LastPins == PinCount ? Result::Strike : Result::Pins;
                    State = Phase::ResetDelay;
                    Timer = .85f;
                }
            }
            else if (State == Phase::ResetDelay)
            {
                Timer -= Dt;
                if (Timer <= 0.f)
                {
                    if (!ScoreSheet.Finished)
                        PlaceRack(NewRack);
                    BallX = 0.f;
                    BallZ = .12f;
                    BallY = Deck+.118f;
                    Angle = 0.f;
                    State = Phase::Ready;
                }
            }
        }
    }
};
}
