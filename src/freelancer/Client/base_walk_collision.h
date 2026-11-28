#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

struct FWalkPoint
{
    float X, Y, Z;
    FWalkPoint operator+(FWalkPoint B) const { return {X+B.X,Y+B.Y,Z+B.Z}; }
    FWalkPoint operator-(FWalkPoint B) const { return {X-B.X,Y-B.Y,Z-B.Z}; }
    FWalkPoint operator*(float T) const { return {X*T,Y*T,Z*T}; }
};

class FWalkRoomCollision
{
    struct FTriangle
    {
        FWalkPoint V[3], Min, Max;
        bool Floor;
    };

    std::vector<FTriangle> Triangles;
    static constexpr float Radius = .25f;

    static float Dot(FWalkPoint A, FWalkPoint B) { return A.X*B.X+A.Y*B.Y+A.Z*B.Z; }
    static FWalkPoint Cross(FWalkPoint A, FWalkPoint B)
    {
        return {A.Y*B.Z-A.Z*B.Y,A.Z*B.X-A.X*B.Z,A.X*B.Y-A.Y*B.X};
    }

    static unsigned ClipHeight(const FWalkPoint* In, unsigned Count, FWalkPoint* Out,
                               float Height, bool KeepAbove)
    {
        unsigned Written = 0;
        for (unsigned Index = 0; Index < Count; ++Index)
        {
            const auto A = In[Index];
            const auto B = In[(Index+1)%Count];
            const bool InsideA = KeepAbove ? A.Y >= Height : A.Y <= Height;
            const bool InsideB = KeepAbove ? B.Y >= Height : B.Y <= Height;
            if (InsideA)
                Out[Written++] = A;
            if (InsideA != InsideB)
                Out[Written++] = A + (B-A)*((Height-A.Y)/(B.Y-A.Y));
        }
        return Written;
    }

    static float DistanceXZ(FWalkPoint P, const FWalkPoint* Vertices, unsigned Count)
    {
        float Best = 100.f;
        bool Positive = false, Negative = false;
        float Area = 0.f;
        for (unsigned Index = 0; Index < Count; ++Index)
        {
            const auto A = Vertices[Index];
            const auto B = Vertices[(Index+1)%Count];
            const auto Edge = B-A;
            const auto Offset = P-A;
            const float Side = Edge.X*Offset.Z-Edge.Z*Offset.X;
            Positive |= Side > 1e-6f;
            Negative |= Side < -1e-6f;
            Area += A.X*B.Z-A.Z*B.X;
            const float Length = Edge.X*Edge.X+Edge.Z*Edge.Z;
            const float T = Length > 1e-9f
                ? std::clamp((Edge.X*Offset.X+Edge.Z*Offset.Z)/Length,0.f,1.f)
                : 0.f;
            const auto Gap = Offset-Edge*T;
            Best = (std::min)(Best,Gap.X*Gap.X+Gap.Z*Gap.Z);
        }
        return Count >= 3 && std::abs(Area) > .00001f && !(Positive && Negative) ? 0.f : Best;
    }

    bool FloorAt(FWalkPoint P, float& Height, float Up = .23f, float Down = .42f, bool Nearest = false) const
    {
        const float Low = P.Y-Down;
        const float High = P.Y+Up;
        Height = Low;
        bool Found = false;
        for (const auto& T : Triangles)
        {
            if (!T.Floor || P.X < T.Min.X-.0001f || P.X > T.Max.X+.0001f ||
                P.Z < T.Min.Z-.0001f || P.Z > T.Max.Z+.0001f ||
                T.Min.Y > High || T.Max.Y < Low)
                continue;
            const auto A = T.V[0], U = T.V[1]-A, V = T.V[2]-A, Q = P-A;
            const float Det = U.X*V.Z-U.Z*V.X;
            const float UWeight = (Q.X*V.Z-Q.Z*V.X)/Det;
            const float VWeight = (U.X*Q.Z-U.Z*Q.X)/Det;
            if (UWeight < -.0001f || VWeight < -.0001f || UWeight+VWeight > 1.0001f)
                continue;
            const float Y = A.Y+U.Y*UWeight+V.Y*VWeight;
            if (Y >= Low && Y <= High &&
                (!Found || (Nearest ? std::abs(Y-P.Y) < std::abs(Height-P.Y) : Y > Height)))
            {
                Height = Y;
                Found = true;
            }
        }
        return Found;
    }

    static constexpr float HeadHeight = 1.72f;

    float PenetrationInBand(FWalkPoint P, float Low, float High) const
    {
        float Nearest = Radius*Radius;
        for (const auto& T : Triangles)
        {
            if (P.X+Radius < T.Min.X || P.X-Radius > T.Max.X ||
                P.Z+Radius < T.Min.Z || P.Z-Radius > T.Max.Z ||
                T.Min.Y > High || T.Max.Y <= Low)
                continue;
            FWalkPoint A[6], B[6];
            const unsigned N = ClipHeight(T.V,3,A,Low,true);
            const unsigned M = ClipHeight(A,N,B,High,false);
            if (M != 0)
                Nearest = (std::min)(Nearest,DistanceXZ(P,B,M));
        }
        return Radius*Radius-Nearest;
    }

    float Penetration(FWalkPoint P, float FootClearance = .23f) const
    {
        return PenetrationInBand(P, P.Y + FootClearance, P.Y + HeadHeight);
    }

    bool TryStep(FWalkPoint& P, float DX, float DZ, bool Airborne) const
    {
        FWalkPoint Next{P.X+DX,P.Y,P.Z+DZ};
        float Floor;
        // Keep an attainable floor beneath an airborne player at the edge of a room.
        if (!FloorAt(Next, Floor, Airborne ? .001f : .23f, Airborne ? 1.45f : .42f))
            return false;
        if (!Airborne)
            Next.Y = Floor;
        const float FootClearance = Airborne ? .001f : .23f;
        const float Depth = Penetration(Next, FootClearance);
        if (Depth > 1e-5f && Depth >= Penetration(P, FootClearance)-1e-5f)
            return false;
        P = Next;
        return true;
    }

public:
    bool Empty() const { return Triangles.empty(); }
    void Clear() { Triangles.clear(); }

    void Append(const FWalkRoomCollision& Geometry)
    {
        Triangles.insert(Triangles.end(), Geometry.Triangles.begin(), Geometry.Triangles.end());
    }

    std::size_t Size() const { return Triangles.size(); }
    void Truncate(std::size_t Count)
    {
        if (Count < Triangles.size())
            Triangles.resize(Count);
    }
    void AppendTranslated(const FWalkRoomCollision& Geometry, FWalkPoint Delta)
    {
        for (const auto& Source : Geometry.Triangles)
        {
            auto T = Source;
            for (auto& Point : T.V)
                Point = Point + Delta;
            T.Min = T.Min + Delta;
            T.Max = T.Max + Delta;
            Triangles.push_back(T);
        }
    }
    static FWalkPoint RotateAroundUp(FWalkPoint Local, float Yaw)
    {
        const float C = std::cos(Yaw), S = std::sin(Yaw);
        return {C*Local.X+S*Local.Z,Local.Y,C*Local.Z-S*Local.X};
    }
    void AppendYawed(const FWalkRoomCollision& Geometry, FWalkPoint Origin, float Angle)
    {
        for (const auto& Source : Geometry.Triangles)
        {
            auto T = Source;
            for (auto& Point : T.V)
                Point = RotateAroundUp(Point,Angle)+Origin;
            T.Min = {std::min({T.V[0].X,T.V[1].X,T.V[2].X}),
                     std::min({T.V[0].Y,T.V[1].Y,T.V[2].Y}),
                     std::min({T.V[0].Z,T.V[1].Z,T.V[2].Z})};
            T.Max = {std::max({T.V[0].X,T.V[1].X,T.V[2].X}),
                     std::max({T.V[0].Y,T.V[1].Y,T.V[2].Y}),
                     std::max({T.V[0].Z,T.V[1].Z,T.V[2].Z})};
            Triangles.push_back(T);
        }
    }
    void AddQuad(FWalkPoint A, FWalkPoint B, FWalkPoint C, FWalkPoint D)
    {
        for (const auto Point : {B,D})
        {
            FTriangle T{{A,Point,C},
                {std::min({A.X,Point.X,C.X}),std::min({A.Y,Point.Y,C.Y}),std::min({A.Z,Point.Z,C.Z})},
                {std::max({A.X,Point.X,C.X}),std::max({A.Y,Point.Y,C.Y}),std::max({A.Z,Point.Z,C.Z})},
                false};
            Triangles.push_back(T);
        }
    }

    bool Load(const char* Path)
    {
        Clear();
        FILE* File = std::fopen(Path,"rb");
        if (File == nullptr)
            return false;
        char Magic[4];
        std::uint32_t Count = 0;
        bool Valid = std::fread(Magic,1,4,File)==4 && std::memcmp(Magic,"WCOL",4)==0 &&
                     std::fread(&Count,sizeof(Count),1,File)==1 && Count>0 && Count<=100000;
        for (std::uint32_t Index=0; Valid && Index<Count; ++Index)
        {
            FTriangle T{};
            Valid = std::fread(T.V,sizeof(FWalkPoint),3,File)==3;
            if (!Valid)
                break;
            T.Min = T.Max = T.V[0];
            for (const auto P : T.V)
            {
                Valid &= std::isfinite(P.X) && std::isfinite(P.Y) && std::isfinite(P.Z);
                T.Min = {(std::min)(T.Min.X,P.X),(std::min)(T.Min.Y,P.Y),(std::min)(T.Min.Z,P.Z)};
                T.Max = {(std::max)(T.Max.X,P.X),(std::max)(T.Max.Y,P.Y),(std::max)(T.Max.Z,P.Z)};
            }
            const auto Normal = Cross(T.V[1]-T.V[0],T.V[2]-T.V[0]);
            T.Floor = std::abs(Normal.Y)>1e-5f && Normal.Y*Normal.Y >= .54f*Dot(Normal,Normal);
            Triangles.push_back(T);
        }
        std::fclose(File);
        if (!Valid)
            Clear();
        return Valid;
    }

    // Arena decks provide their maximum walkable grade. Sample the upper surface,
    // preserving the existing closest-floor spawn behavior in the rest of Walk Mode.
    bool ArenaSurface(FWalkPoint& point, float rise) const
    {
        return FloorAt(point,point.Y,rise,.35f) && Penetration(point)<=1e-5f;
    }

    // Initialization probes around the authored standing marker. Script/animation roots can
    // start above or below the normal per-step tolerance, or inside a prop's collision radius.
    bool Place(FWalkPoint& P) const
    {
        for (int Ring=0; Ring<=8; ++Ring)
        {
            const int Samples = Ring==0 ? 1 : 16;
            for (int Index=0; Index<Samples; ++Index)
            {
                const float Angle = Index*6.28318530718f/Samples;
                FWalkPoint Candidate{P.X+.25f*Ring*std::cos(Angle),P.Y,
                                     P.Z+.25f*Ring*std::sin(Angle)};
                if (!FloorAt(Candidate,Candidate.Y,1.35f,1.35f,true) ||
                    Penetration(Candidate)>1e-5f)
                    continue;
                P = Candidate;
                return true;
            }
        }
        return false;
    }

    FWalkPoint Move(FWalkPoint P, float DX, float DZ, bool Airborne = false) const
    {
        if (Empty())
            return {P.X+DX,P.Y,P.Z+DZ};
        const int Steps = (std::max)(1,static_cast<int>(std::ceil(std::hypot(DX,DZ)/.065f)));
        const float X = DX/Steps, Z = DZ/Steps;
        for (int Step=0; Step<Steps; ++Step)
        {
            if (TryStep(P,X,Z,Airborne))
                continue;
            if (std::abs(X) >= std::abs(Z))
            {
                if (X != 0.f) TryStep(P,X,0,Airborne);
                if (Z != 0.f) TryStep(P,0,Z,Airborne);
            }
            else
            {
                if (Z != 0.f) TryStep(P,0,Z,Airborne);
                if (X != 0.f) TryStep(P,X,0,Airborne);
            }
        }
        return P;
    }

    bool Rise(FWalkPoint& P, float Distance) const
    {
        const float Head = P.Y + HeadHeight;
        // Only the newly occupied band above the head can stop ascent.
        if (PenetrationInBand(P, Head, Head + Distance) > 1e-5f)
            return false;
        P.Y += Distance;
        return true;
    }

    bool Descend(FWalkPoint& P, float Distance) const
    {
        float Floor;
        if (FloorAt(P, Floor, .001f, Distance + .001f))
        {
            P.Y = Floor;
            return true;
        }
        P.Y -= Distance;
        return false;
    }

    float RayDistance(FWalkPoint Origin, FWalkPoint Direction, float Length) const
    {
        float Nearest = Length;
        for (const auto& T : Triangles)
        {
            const auto U = T.V[1]-T.V[0], V = T.V[2]-T.V[0];
            const auto P = Cross(Direction,V);
            const float Det = Dot(U,P);
            if (std::abs(Det)<1e-6f)
                continue;
            const auto Offset = Origin-T.V[0];
            const float S = Dot(Offset,P)/Det;
            if (S<0.f || S>1.f)
                continue;
            const auto Q = Cross(Offset,U);
            const float R = Dot(Direction,Q)/Det;
            if (R<0.f || S+R>1.f)
                continue;
            const float Distance = Dot(V,Q)/Det;
            if (Distance > .005f && Distance < Nearest)
                Nearest = Distance;
        }
        return Nearest;
    }

    float CameraDistance(FWalkPoint Origin, FWalkPoint Direction, float Length) const
    {
        const float Nearest = RayDistance(Origin,Direction,Length);
        return Nearest == Length ? Length : (std::max)(.08f,Nearest-.14f);
    }
};


// A jump uses feet coordinates. Grounded walking continues to use the original step solver.
struct FWalkJump
{
    bool Airborne = false;
    float Velocity = 0.f;

    void Start(float TakeoffSpeed = 4.4f)
    {
        if (Airborne)
            return;
        Airborne = true;
        Velocity = TakeoffSpeed;
    }

    FWalkPoint Tick(FWalkPoint P, float DX, float DZ, float Seconds,
                    const FWalkRoomCollision& Collision)
    {
        if (!Airborne || Seconds <= 0.f)
            return P;
        constexpr float Gravity = 13.f;
        const int Steps = static_cast<int>(std::ceil(Seconds * 120.f));
        const float Dt = Seconds / Steps;
        for (int I = 0; I < Steps; ++I)
        {
            if (!Airborne)
            {
                const float Left = static_cast<float>(Steps - I) / Steps;
                return Collision.Move(P, DX * Left, DZ * Left);
            }
            const float DY = (Velocity - .5f * Gravity * Dt) * Dt;
            Velocity -= Gravity * Dt;
            if (DY > 0.f && !Collision.Rise(P, DY))
                Velocity = 0.f;
            P = Collision.Move(P, DX / Steps, DZ / Steps, true);
            if (DY <= 0.f && Collision.Descend(P, -DY))
                Airborne = false;
        }
        return P;
    }
};
