// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

// Port-only feature, compiled only with FREELANCER_WALK_MODE (src/Directory.Build.props).
#ifdef FREELANCER_WALK_MODE

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "base_walk.h"
#include "newark_observation.h"
#include "base_walk_collision.h"
#include "base_walk_math.h"
#include "base_tournament.h"
#include "menu_sound_arch.h"
#include "base_skate.h"
#include "base_bowling.h"
#include "base_apartment.h"
#include "liberty_lift.h"
#include "liberty_directory.h"

#include "DALib.h"
#include "character_info.h"
#include "character_select_equip.h"
#include "cargo_bar_control.h"
#include "client_environment.h"
#include "common_goods.h"
#include "common_id.h"
#include "common_misc.h"
#include "common_reputation.h"
#include "fade_to_black.h"
#include "gameflow.h"
#include "gf_character_object.h"
#include "gf_script_object.h"
#include "gf_hotspot.h"
#include "globals.h"
#include "hud_command_dispatch.h"
#include "input_manager.h"
#include "login_mgr.h"
#include "menu_universe_base.h"
#include "nav_bar.h"
#include "nn_button_control.h"
#include "nn_inventory.h"
#include "nn_montage_draw.h"
#include "nn_modal.h"
#include "object_prop.h"
#include "playtest_trace.h"
#include "room_camera.h"
#include "room_control.h"
#include "space_camera.h"
#include "space_letterbox.h"
#include "tooltip_hover.h"
#include "wincontrol_base.h"
#include "win3d_engine_submit.h"
#include "ui/PlayerMenus.h"

#include <cstring>
#include <array>
#include <memory>
#include <string>
#include <windows.h>

namespace
{
    struct FBaseWalkController
    {
        bool bEnabled = false;
        bool bLooking = false;
        bool bConsumeLookEvents = false;
        bool bWaitingForRelease = false;
        bool bKeys[5] = {};
        bool bSavedNoUpdate = false;
        bool bOwnPlayer = false;
        unsigned char SavedCursorFlag = 1;
        int CursorX = 0;
        int CursorY = 0;
        FRoomRuntime* Room = nullptr;
        FCharacterObject* Player = nullptr;
        void* Deformable = nullptr;
        FBaseWalkPose Pose;
        FWalkJump Jump;
        FBaseWalkMouseLook MouseLook;
        FBaseWalkInterfaceFade InterfaceFade;
        float SavedPosition[3] = {};
        float SavedOrientation[9] = {};
        float SavedCamera[12] = {};
        float SavedHalfFov = 35.0f;
        float SavedNear = 0.25f;
        float SavedHeight = 0.0f;
        std::string SavedScript;
        int MotionHandle = -1;
        unsigned MotionId = 0;
        int MotionKind = -1;
        int OutgoingMotion = -1;
        unsigned OutgoingScript = 0;
        float BlendRemaining = 0.f;
        float VelocityX = 0.f, VelocityZ = 0.f;
        float CameraDistance = 3.f;
        float FrameSeconds = 0.f;
        bool bUseCollision = false;
        bool bLoggedMove = false;
    };

    FBaseWalkController G_BaseWalk;
    FWalkRoomCollision G_WalkCollision;
    unsigned G_WalkCollisionRoom = 0;
    constexpr char SkateparkRoom[] = "Skatepark";
    FSkateRun G_Skate;
    FRoomRuntime* G_SkateRoom = nullptr;

    unsigned SkateparkLocation()
    {
        return MakeLocationID(CreateID("Li01_01_Base"), SkateparkRoom);
    }

    bool InSkatepark()
    {
        return SinglePlayer() && GetClientLocationCurrentBase() == CreateID("Li01_01_Base") &&
            GetClientLocationCurrentRoom() == SkateparkLocation();
    }

    void PresentSkateboard()
    {
        auto* const Board = RoomControlFindProp(G_BaseWalk.Room, "Prop_TrentSkateboard");
        if (!Board)
            return;
        void* const Instance = Board->GetEngineInstance();
        if (Instance == nullptr || Instance == kRoomObjectNoInstance)
            return;
        const auto& P = G_BaseWalk.Pose.Position;
        float Transform[12];
        G_Skate.BoardTransform({P[0], P[1], P[2]}, Transform);
        DALib::Engine->SetInstanceMatrix(Instance, Transform);
        DALib::Engine->UpdateInstance(Instance, 0, nullptr);
    }

    void PresentSkateHud()
    {
        std::string Line = "Score  " + std::to_string(G_Skate.Score);
        if (G_Skate.ResultTime > 0.f)
        {
            Line += "   |   ";
            Line += FSkateRun::Name(G_Skate.LastLanded);
            Line += " +" + std::to_string(FSkateRun::Points(G_Skate.LastLanded));
        }
        player_ui::SetSkateHud(Line.c_str());
    }

    bool InputAvailable();
    void ReleaseLook();

    constexpr char BowlingRoomName[] = "BowlingAlley";
    constexpr char SkylineRoomName[] = "SkylineBar";
    struct FBowlingRoom
    {
        FRoomRuntime* Room = nullptr;
        std::array<bowling::Lane,bowling::LaneCount> Lanes;
        std::array<std::array<FObjectProp*,bowling::PinCount>,bowling::LaneCount> Pins{};
        std::array<FObjectProp*,bowling::LaneCount> Balls{};
        FObjectProp* AimGuide = nullptr;
        int Selected = -1;
        int Terminal = -1;
        bool Armed = false;
        bool SettingUp = false;
        bowling::Settings Draft;
    } G_Bowling;

    unsigned BowlingLocation()
    {
        return MakeLocationID(CreateID("Li01_01_Base"), BowlingRoomName);
    }

    bool InBowlingAlley()
    {
        return SinglePlayer() && GetClientLocationCurrentBase() == CreateID("Li01_01_Base") &&
            GetClientLocationCurrentRoom() == BowlingLocation();
    }

    void AttachBowlingRoom(FRoomRuntime* Room)
    {
        G_Bowling = {};
        G_Bowling.Room = Room;
        G_Bowling.AimGuide = RoomControlFindProp(Room, "BowlAim");
        for (int Lane=0; Lane<bowling::LaneCount; ++Lane)
        {
            const auto Number = std::to_string(Lane+1);
            G_Bowling.Balls[Lane] = RoomControlFindProp(Room, ("BowlBall"+Number).c_str());
            for (int Pin=0; Pin<bowling::PinCount; ++Pin)
                G_Bowling.Pins[Lane][Pin] = RoomControlFindProp(Room,
                    ("BowlPin"+Number+"_"+std::to_string(Pin+1)).c_str());
        }
    }

    void LeaveBowlingRoom()
    {
        player_ui::CloseBowlingMenus();
        player_ui::SetBowlingHud(nullptr, nullptr, nullptr);
        G_Bowling = {};
    }

    int NearbyBowlingTerminal()
    {
        const auto& Feet = G_BaseWalk.Pose.Position;
        if (std::abs(Feet[1]-bowling::Deck) > .55f)
            return -1;
        for (int Lane=0; Lane<bowling::LaneCount; ++Lane)
        {
            const float X = bowling::LaneCenter(Lane)+bowling::TerminalOffset;
            if (std::hypot(Feet[0]-X,Feet[2]-bowling::TerminalZ) <= 1.38f)
                return Lane;
        }
        return -1;
    }

    std::string LaneLabel(int Lane)
    {
        return "Lane 0"+std::to_string(Lane+1);
    }

    std::string BowlingRules(const bowling::Settings& Setup)
    {
        return std::to_string(Setup.Frames)+" frames  |  "+std::to_string(Setup.BallWeight)+
            " lb ball  |  Bumpers "+(Setup.Bumpers ? "on" : "off");
    }

    void OpenBowlingScorecard()
    {
        if (!G_Bowling.Room || !InBowlingAlley() || !InputAvailable())
            return;
        ReleaseLook();
        if (G_Bowling.Selected < 0)
        {
            player_ui::ShowBowlingScorecard("Manhattan Lanes", "Start a game at any lane terminal.", {});
            return;
        }
        const auto& Lane = G_Bowling.Lanes[G_Bowling.Selected];
        const auto& Game = Lane.ScoreSheet;
        if (!Lane.Started)
        {
            player_ui::ShowBowlingScorecard(LaneLabel(G_Bowling.Selected).c_str(),
                "Start a game at this lane terminal.", {});
            return;
        }
        std::vector<player_ui::BowlingFrameView> Frames;
        for (int I=0; I<Game.Length; ++I)
        {
            const auto& F = Game.Frames[I];
            std::string Marks;
            for (int J=0; J<F.Count; ++J)
            {
                if (J > 0)
                    Marks += "  ";
                const int Pins = F.Rolls[J];
                Marks += Game.IsSpare(I,J) ? "/" : Pins == bowling::PinCount ? "X" :
                    Pins == 0 ? "-" : std::to_string(Pins);
            }
            Frames.push_back({Marks, Game.Cumulative(I)});
        }
        const auto Detail = BowlingRules(Lane.Options)+(Game.Finished ? "  |  Final score " : "  |  Score ")+
            std::to_string(Game.Score());
        player_ui::ShowBowlingScorecard(LaneLabel(G_Bowling.Selected).c_str(),Detail.c_str(),Frames);
    }

    void ChooseBowlingTerminal(unsigned Choice);

    void ShowBowlingTerminal()
    {
        const auto Title = LaneLabel(G_Bowling.Terminal);
        if (!G_Bowling.SettingUp)
        {
            const auto& Lane = G_Bowling.Lanes[G_Bowling.Terminal];
            const auto Detail = BowlingRules(Lane.Options);
            player_ui::ShowBowlingSetup(Title.c_str(), Detail.c_str(),
                {"Resume game", "Set up a new game", "Walk away"}, ChooseBowlingTerminal);
            return;
        }
        const auto& Setup = G_Bowling.Draft;
        const std::string Frames = Setup.Frames == 10 ? "Game length  |  10 frames" : "Game length  |  5 frames";
        const std::string Bumpers = Setup.Bumpers ? "Bumpers  |  On" : "Bumpers  |  Off";
        const std::string Weight = "Ball weight  |  "+std::to_string(Setup.BallWeight)+" lb";
        player_ui::ShowBowlingSetup(Title.c_str(), "Singles ten-pin. Select a setting to cycle it. Esc walks away.",
            {"Start game", Frames.c_str(), Bumpers.c_str(), Weight.c_str()}, ChooseBowlingTerminal);
    }

    void ChooseBowlingTerminal(unsigned Choice)
    {
        if (!G_Bowling.Room || G_Bowling.Terminal < 0 || !InBowlingAlley())
        {
            player_ui::CloseBowlingMenus();
            return;
        }
        auto& Lane = G_Bowling.Lanes[G_Bowling.Terminal];
        if (Choice == 0)
        {
            if (G_Bowling.SettingUp)
                Lane.Start(G_Bowling.Draft);
            G_Bowling.Selected = G_Bowling.Terminal;
            G_Bowling.Armed = true;
            ReleaseLook();
            G_BaseWalk.VelocityX = G_BaseWalk.VelocityZ = 0.f;
            player_ui::CloseBowlingMenus();
            return;
        }
        if (!G_Bowling.SettingUp)
        {
            if (Choice == 2)
            {
                player_ui::CloseBowlingMenus();
                return;
            }
            G_Bowling.SettingUp = true;
        }
        else if (Choice == 1)
            G_Bowling.Draft.Frames = G_Bowling.Draft.Frames == 10 ? 5 : 10;
        else if (Choice == 2)
            G_Bowling.Draft.Bumpers = !G_Bowling.Draft.Bumpers;
        else if (Choice == 3)
            G_Bowling.Draft.BallWeight = G_Bowling.Draft.BallWeight == 16 ? 10 : G_Bowling.Draft.BallWeight+3;
        ShowBowlingTerminal();
    }

    void InteractBowlingTerminal(int Index)
    {
        const auto& Lane = G_Bowling.Lanes[Index];
        G_Bowling.Terminal = G_Bowling.Selected = Index;
        G_Bowling.Draft = Lane.Options;
        G_Bowling.SettingUp = !Lane.Started || Lane.ScoreSheet.Finished;
        ReleaseLook();
        ShowBowlingTerminal();
    }

    void PresentBowlingHud()
    {
        std::string Status = "Manhattan Lanes";
        const int Terminal = NearbyBowlingTerminal();
        std::string Detail = Terminal >= 0 ? "[E] "+LaneLabel(Terminal)+" terminal" : "Walk up to a lane terminal to bowl";
        if (G_Bowling.Selected >= 0)
        {
            const auto& Lane = G_Bowling.Lanes[G_Bowling.Selected];
            const auto& Game = Lane.ScoreSheet;
            Status = LaneLabel(G_Bowling.Selected);
            if (Lane.Started)
            {
                Status += Game.Finished ? "   |   Final score "+std::to_string(Game.Score()) :
                    "   |   Frame "+std::to_string(Game.Index+1)+"/"+std::to_string(Game.Length)+
                    "   |   Ball "+std::to_string(Game.Frames[Game.Index].Count+1)+
                    "   |   Score "+std::to_string(Game.Score());
                if (Lane.Last == bowling::Result::Strike)
                    Status += "   |   Strike";
                else if (Lane.Last == bowling::Result::Spare)
                    Status += "   |   Spare";
                else if (Lane.Last == bowling::Result::Gutter)
                    Status += "   |   Gutter";
                else if (Lane.Last == bowling::Result::Pins)
                    Status += "   |   "+std::to_string(Lane.LastPins)+" pins";
            }
            if (G_Bowling.Armed)
            {
                if (Lane.State == bowling::Phase::Rolling)
                    Detail = "Ball rolling   |   "+std::to_string(Lane.Standing())+" standing";
                else if (Game.Finished)
                    Detail = "[E] Back to walking";
                else
                {
                    const std::string Aim = std::abs(Lane.Aim) < .045f ? "Center" :
                        std::string(Lane.Aim>0 ? "L " : "R ")+std::to_string(static_cast<int>(std::abs(Lane.Aim)*100.f+.5f));
                    Detail = "A/D Aim "+Aim+"   |   W/S Power "+std::to_string(static_cast<int>(Lane.Power*100.f+.5f))+
                        "%   |   Space Roll   |   E Walk away";
                }
            }
        }
        player_ui::SetBowlingHud(Status.c_str(), Detail.c_str(), OpenBowlingScorecard);
    }

    void PoseBowlingProp(FObjectProp* Prop, float (&Transform)[12], bool Visible)
    {
        if (!Prop)
            return;
        Prop->bVisible = Visible ? 1 : 0;
        void* const Instance = Prop->GetEngineInstance();
        if (!Visible || !Instance || Instance == kRoomObjectNoInstance)
            return;
        DALib::Engine->SetInstanceMatrix(Instance,Transform);
        DALib::Engine->UpdateInstance(Instance,0,nullptr);
    }

    void PresentBowlingProps()
    {
        if (G_Bowling.Armed)
        {
            const auto& Lane = G_Bowling.Lanes[G_Bowling.Selected];
            const float GuideZ = 11.0f;
            const float GuideX = bowling::LaneCenter(G_Bowling.Selected)+Lane.Aim*GuideZ/bowling::PinFront;
            float Guide[12] = {1,0,0, 0,1,0, 0,0,1, GuideX,bowling::Deck+.003f,GuideZ};
            PoseBowlingProp(G_Bowling.AimGuide,Guide,
                Lane.State == bowling::Phase::Ready && !Lane.ScoreSheet.Finished);
        }
        else if (G_Bowling.AimGuide)
            G_Bowling.AimGuide->bVisible = 0;
        for (int I=0; I<bowling::LaneCount; ++I)
        {
            const auto& Lane = G_Bowling.Lanes[I];
            const float Center = bowling::LaneCenter(I);
            const float C = std::cos(Lane.Angle), S = std::sin(Lane.Angle);
            float Ball[12] = {1,0,0, 0,C,-S, 0,S,C, Center+Lane.BallX,Lane.BallY,Lane.BallZ};
            PoseBowlingProp(G_Bowling.Balls[I],Ball,Lane.Started && !Lane.ScoreSheet.Finished);
            for (int J=0; J<bowling::PinCount; ++J)
            {
                const auto& Pin = Lane.Pins[J];
                const float Cos = std::cos(Pin.Fall), Sin = std::sin(Pin.Fall);
                const float X = Pin.NZ, Z = -Pin.NX, T = 1.f-Cos;
                float Pose[12] = {Cos+X*X*T,-Z*Sin,X*Z*T,
                    Z*Sin,Cos,-X*Sin, X*Z*T,X*Sin,Cos+Z*Z*T,
                    Center+Pin.X,bowling::Deck,Pin.Z};
                PoseBowlingProp(G_Bowling.Pins[I][J],Pose,!Pin.Cleared);
            }
        }
    }

    constexpr char ApartmentRoomName[] = "Apartment";
    constexpr const char* ApartmentRooms[] = {"Living room","Kitchen","Bedroom","Bathroom","Workroom"};
    constexpr const char* ApartmentSets[] = {
        "ph_living_furniture","ph_living_decor","ph_kitchen_furniture","ph_kitchen_decor",
        "ph_bedroom_furniture","ph_bedroom_decor","ph_bath_furniture","ph_bath_decor",
        "ph_work_furniture","ph_work_decor"};
    static_assert(std::size(ApartmentSets) == apartment::Sets);

    enum class ApartmentPage { Home, Room, Lighting, Color, Brightness };
    struct FApartmentRuntime
    {
        FRoomRuntime* Room = nullptr;
        apartment::Settings Choices;
        std::array<FObjectProp*,apartment::Sets> Props{};
        FGfScriptSequence* Guests = nullptr;
        std::string Profile;
        ApartmentPage Page = ApartmentPage::Home;
        unsigned RoomIndex = 0;
        bool LightingOnly = false;
    } G_Apartment;

    bool InApartment()
    {
        const unsigned Base = GetClientLocationCurrentBase();
        return SinglePlayer() && Base == CreateID("Li01_01_Base") &&
            GetClientLocationCurrentRoom() == MakeLocationID(Base,ApartmentRoomName);
    }

    std::string ApartmentProfile()
    {
        std::uint32_t Key = 2166136261u;
        if (const wchar_t* Name = GetPlayerCharacterNameRetail())
        {
            for (; *Name; ++Name)
            {
                Key ^= static_cast<std::uint32_t>(*Name);
                Key *= 16777619u;
            }
        }
        const char* Prefix = G_Apartment.LightingOnly ? "newark-lounge-" : "penthouse-";
        return std::string("../DATA_EXTRA/")+Prefix+std::to_string(Key)+".cfg";
    }

    bool SaveApartment()
    {
        const std::string Temp = G_Apartment.Profile+".tmp";
        FILE* File = std::fopen(Temp.c_str(),"wb");
        if (!File)
            return false;
        const bool Written = G_Apartment.Choices.Write(File);
        const bool Closed = std::fclose(File) == 0;
        if (Written && Closed && MoveFileExA(Temp.c_str(),G_Apartment.Profile.c_str(),MOVEFILE_REPLACE_EXISTING))
            return true;
        DeleteFileA(Temp.c_str());
        return false;
    }

    bool LoadRoomWalkMesh(FWalkRoomCollision& Collision, const char* Name)
    {
        char Path[MAX_PATH];
        const std::string Relative = std::string("BASES\\WALK\\")+Name+".wcol";
        GetFileSysPath(Path,Relative.c_str(),DALib::Data);
        if (Collision.Load(Path))
            return true;
        FDUMP(0x100002,"Walk Mode collision could not load %s",Relative.c_str());
        return false;
    }

    bool BuildApartmentCollision(FWalkRoomCollision& Collision, const apartment::Settings& Choices)
    {
        if (!LoadRoomWalkMesh(Collision,ApartmentRoomName))
            return false;
        for (unsigned Index=0; Index<apartment::Sets; ++Index)
        {
            if (!Choices.Contains(Index))
                continue;
            FWalkRoomCollision Furniture;
            if (!LoadRoomWalkMesh(Furniture,ApartmentSets[Index]))
                return false;
            Collision.Append(Furniture);
        }
        return true;
    }

    void PresentApartmentGuests(bool Show)
    {
        if (!Show)
        {
            if (G_Apartment.Guests)
            {
                G_GfScriptManager.DestroySequence(G_Apartment.Guests);
                G_Apartment.Guests = nullptr;
            }
            return;
        }
        if (G_Apartment.Guests)
            return;

        constexpr char ScriptPath[] = "Scripts\\Bases\\mx_penthouse_guests.thn";
        IScriptEngine* const Engine = ThornScriptLoad(ScriptPath);
        if (!Engine)
            return;

        Csys Frame;
        Frame.set_identity();
        auto* const Guests = G_GfScriptManager.CreateSequence(G_Apartment.Room, 0);
        Guests->AddScript(ScriptPath, 0, &Frame, Engine);
        Guests->bLoop = 1;
        Guests->bLetterbox = 0;
        Guests->bRestoreCamera = 0;
        Guests->bRestorePlayer = 0;
        Guests->bHoldTime = 0;
        Guests->Play();
        G_Apartment.Guests = Guests;
    }

    void PresentApartmentSet(unsigned Index)
    {
        auto* const Prop = G_Apartment.Props[Index];
        if (!Prop)
            return;
        void* const Instance = Prop->GetEngineInstance();
        if (!Instance || Instance == kRoomObjectNoInstance)
            return;
        const bool Show = G_Apartment.Choices.Contains(Index);
        // bVisible also controls lighting. Move disabled sets outside the room so they cannot draw.
        float Position[3] = {0.f, Show ? 0.f : -170.f, 0.f};
        Prop->bVisible = Show ? 1 : 0;
        DALib::Engine->SetInstancePosition(Instance,Position);
        DALib::Engine->UpdateInstance(Instance,0,nullptr);
        if (Index == 0)
            PresentApartmentGuests(Show);
    }

    void ApplyApartmentLighting()
    {
        float Ambient[3], Diffuse[3];
        G_Apartment.Choices.Light(Ambient,Diffuse);
        RoomControlSetLightTint(G_Apartment.Room,0,Ambient,Diffuse);
    }

    void AttachApartment(FRoomRuntime* Room)
    {
        G_Apartment = {};
        G_Apartment.Room = Room;
        G_Apartment.LightingOnly = InNewarkObservationRoom();
        G_Apartment.Profile = ApartmentProfile();
        if (FILE* File = std::fopen(G_Apartment.Profile.c_str(),"rb"))
        {
            apartment::Settings::Read(File,G_Apartment.Choices);
            std::fclose(File);
        }
        if (G_Apartment.LightingOnly)
        {
            ApplyApartmentLighting();
            return;
        }
        for (unsigned Index=0; Index<apartment::Sets; ++Index)
            G_Apartment.Props[Index] = RoomControlFindProp(Room,ApartmentSets[Index]);
        FWalkRoomCollision Next;
        if (!BuildApartmentCollision(Next,G_Apartment.Choices))
        {
            G_Apartment.Choices.Fitted = 0;
            LoadRoomWalkMesh(Next,ApartmentRoomName);
        }
        G_WalkCollision = std::move(Next);
        G_WalkCollisionRoom = GetClientLocationCurrentRoom();
        for (unsigned Index=0; Index<apartment::Sets; ++Index)
            PresentApartmentSet(Index);
        ApplyApartmentLighting();
    }

    bool NearApartmentConsole()
    {
        const auto& Feet = G_BaseWalk.Pose.Position;
        if (G_Apartment.LightingOnly)
            return G_Apartment.Room == G_BaseWalk.Room && G_Apartment.Room &&
                !G_BaseWalk.Jump.Airborne && std::abs(Feet[1]) < .4f &&
                std::hypot(Feet[0]-2.6f, Feet[2]-15.1f) <= 1.65f;
        return G_Apartment.Room && G_Apartment.Room == G_BaseWalk.Room &&
            !G_BaseWalk.Jump.Airborne && std::abs(Feet[1])<.40f &&
            std::hypot(Feet[0]+1.12f,Feet[2]+8.56f)<=1.52f;
    }

    void ChooseApartmentOption(unsigned Choice);

    void ShowApartmentMenu(const char* Notice = nullptr)
    {
        const auto& Choices = G_Apartment.Choices;
        switch (G_Apartment.Page)
        {
        case ApartmentPage::Home:
            player_ui::ShowApartmentConsole("Penthouse 84", "Select a room to furnish or adjust the apartment lighting.",
                {"Living room","Kitchen","Bedroom","Bathroom","Workroom","Light controls","Exit"}, ChooseApartmentOption);
            break;
        case ApartmentPage::Room:
        {
            const auto Fit = Choices.RoomFit(G_Apartment.RoomIndex);
            player_ui::ShowApartmentConsole(ApartmentRooms[G_Apartment.RoomIndex],
                Notice ? Notice : "Choose this room's layout.",
                {Fit == apartment::Fit::Furniture ? "Furniture only  [Current]" : "Furniture only",
                 Fit == apartment::Fit::Decorated ? "Furniture & decorations  [Current]" : "Furniture & decorations",
                 Fit == apartment::Fit::Empty ? "Empty room  [Current]" : "Empty room","Back","Exit"},
                ChooseApartmentOption);
            break;
        }
        case ApartmentPage::Lighting:
        {
            const std::string Color = std::string("Color  |  ")+apartment::Colors[Choices.Color].Name;
            const std::string Brightness = "Brightness  |  "+std::to_string(apartment::Levels[Choices.Level])+"%";
            if (G_Apartment.LightingOnly)
            {
                player_ui::ShowApartmentConsole("Observation lounge lighting",
                    Notice ? Notice : "Adjust the lounge lighting for viewing.",
                    {Choices.LightsOn ? "Turn lights off" : "Turn lights on",Color.c_str(),Brightness.c_str(),"Exit"},
                    ChooseApartmentOption);
                break;
            }
            player_ui::ShowApartmentConsole("Light controls", Notice ? Notice : "Controls the entire apartment.",
                {Choices.LightsOn ? "Turn lights off" : "Turn lights on",Color.c_str(),Brightness.c_str(),"Back","Exit"},
                ChooseApartmentOption);
            break;
        }
        case ApartmentPage::Color:
            player_ui::ShowApartmentConsole("Light color", "Choose an interior light color.",
                {"Cold white","Warm white","Red","Orange","Green","Blue","Yellow","Purple","Back"},
                ChooseApartmentOption);
            break;
        case ApartmentPage::Brightness:
            player_ui::ShowApartmentConsole("Light brightness", "Choose an interior light level.",
                {"25%","50%","75%","100%","Back","Exit"}, ChooseApartmentOption);
            break;
        }
    }

    void ChooseApartmentOption(unsigned Choice)
    {
        if (!NearApartmentConsole() || !(InApartment() || InNewarkObservationRoom()))
        {
            player_ui::CloseApartmentConsole();
            return;
        }
        bool Changed = false;
        switch (G_Apartment.Page)
        {
        case ApartmentPage::Home:
            if (Choice < std::size(ApartmentRooms))
            {
                G_Apartment.RoomIndex = Choice;
                G_Apartment.Page = ApartmentPage::Room;
            }
            else if (Choice == std::size(ApartmentRooms))
                G_Apartment.Page = ApartmentPage::Lighting;
            else
            {
                player_ui::CloseApartmentConsole();
                return;
            }
            break;
        case ApartmentPage::Room:
            if (Choice < 3)
            {
                constexpr apartment::Fit Layouts[] = {apartment::Fit::Furniture,
                    apartment::Fit::Decorated,apartment::Fit::Empty};
                const unsigned Room = G_Apartment.RoomIndex;
                auto Next = G_Apartment.Choices;
                Next.SetRoomFit(Room,Layouts[Choice]);
                if (Next.Fitted == G_Apartment.Choices.Fitted)
                    break;
                const unsigned Base = 2*Room;
                FWalkRoomCollision Geometry;
                if ((Next.Contains(Base) && !G_Apartment.Props[Base]) ||
                    (Next.Contains(Base+1) && !G_Apartment.Props[Base+1]) ||
                    !BuildApartmentCollision(Geometry,Next))
                {
                    ShowApartmentMenu("This layout could not be loaded.");
                    return;
                }
                G_Apartment.Choices = Next;
                G_WalkCollision = std::move(Geometry);
                PresentApartmentSet(Base);
                PresentApartmentSet(Base+1);
                Changed = true;
            }
            else if (Choice == 3)
                G_Apartment.Page = ApartmentPage::Home;
            else
            {
                player_ui::CloseApartmentConsole();
                return;
            }
            break;
        case ApartmentPage::Lighting:
            if (Choice == 0)
            {
                G_Apartment.Choices.LightsOn = !G_Apartment.Choices.LightsOn;
                Changed = true;
            }
            else if (Choice == 1)
                G_Apartment.Page = ApartmentPage::Color;
            else if (Choice == 2)
                G_Apartment.Page = ApartmentPage::Brightness;
            else if (Choice == 3 && !G_Apartment.LightingOnly)
                G_Apartment.Page = ApartmentPage::Home;
            else
            {
                player_ui::CloseApartmentConsole();
                return;
            }
            break;
        case ApartmentPage::Color:
            if (Choice < std::size(apartment::Colors))
            {
                G_Apartment.Choices.Color = Choice;
                Changed = true;
            }
            G_Apartment.Page = ApartmentPage::Lighting;
            break;
        case ApartmentPage::Brightness:
            if (Choice > std::size(apartment::Levels))
            {
                player_ui::CloseApartmentConsole();
                return;
            }
            if (Choice < std::size(apartment::Levels))
            {
                G_Apartment.Choices.Level = Choice;
                Changed = true;
            }
            G_Apartment.Page = ApartmentPage::Lighting;
            break;
        }
        if (Changed && G_Apartment.Page == ApartmentPage::Lighting)
            ApplyApartmentLighting();
        ShowApartmentMenu(Changed && !SaveApartment() ? "Could not save changes for this character." : nullptr);
    }

    void LeaveApartment()
    {
        PresentApartmentGuests(false);
        player_ui::CloseApartmentConsole();
        player_ui::SetWalkInteractionHint(nullptr);
        G_Apartment = {};
    }

#include "liberty_building.inl"

    int TournamentMap()
    {
        if (!SinglePlayer())
            return -1;
        const unsigned base = GetClientLocationCurrentBase();
        const unsigned room = GetClientLocationCurrentRoom();
        for (unsigned map=0; map<std::size(tournament::Arenas); ++map)
            if (base==CreateID(tournament::Arenas[map].Base) &&
                room==MakeLocationID(base,tournament::Arenas[map].Room))
                return static_cast<int>(map);
        return -1;
    }

    void LoadWalkCollision()
    {
        const unsigned Room = GetClientLocationCurrentRoom();
        if (G_WalkCollisionRoom == Room)
            return;
        G_WalkCollisionRoom = Room;
        G_WalkCollision.Clear();
        if (InLiberty())
        {
            AttachLiberty(G_BaseWalk.Room);
            return;
        }
        const unsigned Base = GetClientLocationCurrentBase();
        if (InNewarkObservationRoom())
        {
            LoadRoomWalkMesh(G_WalkCollision, NewarkObservationRoom);
            return;
        }
        if (const int map=TournamentMap(); map>=0)
        {
            LoadRoomWalkMesh(G_WalkCollision,tournament::Arenas[map].Room);
            return;
        }
        if (Base != CreateID("Li01_01_Base"))
            return;
        constexpr const char* Rooms[] = {"Cityscape","Bar","Trader","Equipment","ShipDealer","Market",SkateparkRoom,BowlingRoomName,ApartmentRoomName,SkylineRoomName};
        for (const char* Name : Rooms)
        {
            if (Room != MakeLocationID(Base,Name))
                continue;
            LoadRoomWalkMesh(G_WalkCollision,Name);
            return;
        }
    }
    float G_BaseWalkInterfaceDrawOpacity = 1.0f;

    enum class EDialoguePage { Choices, Waiting, Result, Admission, AdmissionWaiting, Bowling, Skyline, Tournament };
    struct FBartenderDialogue
    {
        EDialoguePage Page = EDialoguePage::Choices;
        Credits Delta = 0;
        Credits Expected = 0;
        ULONGLONG ReplyDeadline = 0;
    } G_BartenderDialogue;

    constexpr Credits TestAmount = 2000;
    constexpr Credits SkateparkFee = 10000;
    constexpr char BartenderName[] = "Bartender";
    constexpr float TalkDistance = 2.25f;

    bool IsBase()
    {
        return g_client.current_state == GetGameflowState();
    }

    bool RoomAvailable(FRoomRuntime* Room)
    {
        return IsBase() && Room != nullptr && RoomControlGetField1338(Room) == 0 &&
               GetLetterboxTarget() == 0.0f && GetLetterboxAmount() == 0.0f &&
               GetFadeTarget() == 0.0f && GetFadeLevel() == 0.0f;
    }

    bool WorldAvailable(FRoomRuntime* Room, FCharacterObject* Player)
    {
        return RoomAvailable(Room) && Player != nullptr &&
               Player->Lod.Instance != nullptr && Player->ScriptState == 0;
    }

    bool InputAvailable()
    {
        return IsBase() && ClientInputIsActive() && GetForegroundWindow() == g_client.window &&
               G_ModalCaptureCount == 0 && HudGetInputFocus() == nullptr &&
               !Win3DAnyCaptured() && !IsClientServerTickPaused() &&
               !player_ui::CapturesInput();
    }

    void ReleaseTournamentInput();
    void ShowTournamentMaps();

    void ReleaseLook()
    {
        ReleaseTournamentInput();
        if (G_BaseWalk.bLooking)
        {
            SetClientSoftwareCursor(G_BaseWalk.CursorX, G_BaseWalk.CursorY);
            SetClientMouseCursorDrawFlag(G_BaseWalk.SavedCursorFlag);
            G_BaseWalk.bLooking = false;
        }
        G_BaseWalk.bConsumeLookEvents = false;
        G_BaseWalk.InterfaceFade.Tick(0.0f, false);
        std::memset(G_BaseWalk.bKeys, 0, sizeof(G_BaseWalk.bKeys));
        G_Liberty.FreeUp = G_Liberty.FreeDown = false;
    }

    bool CanTalkToBartender()
    {
        if (!SinglePlayer() || !G_BaseWalk.bEnabled || G_BaseWalk.Jump.Airborne ||
            !WorldAvailable(G_BaseWalk.Room, G_BaseWalk.Player) || G_Server == nullptr)
            return false;
        const unsigned Base = GetClientLocationCurrentBase();
        if (Base != CreateID("Li01_01_Base") ||
            GetClientLocationCurrentRoom() != MakeLocationID(Base, "Bar") ||
            GetClientCurrentLocationRuntime() != G_BaseWalk.Room)
            return false;

        // Bartender is role 1. Use the live room fixture, including its current position.
        auto* const Bartender = RoomControlFindCharacterByRole(G_BaseWalk.Room, 1);
        if (Bartender == nullptr || Bartender->Lod.Instance == nullptr)
            return false;
        void* const Instance = Bartender->GetEngineInstance();
        if (Instance == nullptr || Instance == reinterpret_cast<void*>(static_cast<intptr_t>(-1)))
            return false;
        const float* const Position = DALib::Engine->GetInstancePosition(Instance);
        if (Position == nullptr)
            return false;
        const float DX = Position[0] - G_BaseWalk.Pose.Position[0];
        const float DY = Position[1] - G_BaseWalk.Pose.Position[1];
        const float DZ = Position[2] - G_BaseWalk.Pose.Position[2];
        // The instance is at the bartender's hips. A separate height check keeps the
        // horizontal interaction range consistent across the counter.
        return std::abs(DY) <= 1.65f && DX * DX + DZ * DZ <= TalkDistance * TalkDistance;
    }

    void ChooseBartenderDialogue(unsigned Choice);

    bool ShowBartenderChoices()
    {
        if (G_BartenderDialogue.Page == EDialoguePage::AdmissionWaiting)
            return player_ui::ShowDialogue(BartenderName, "I'm checking your payment.", {}, ChooseBartenderDialogue);
        G_BartenderDialogue = {};
        return player_ui::ShowDialogue(BartenderName, "What can I do for you?",
            {"Add $2,000", "Remove $2,000", "Ask about the skatepark", "Ask about bowling", "Go to Skyline Bar", "UnFreelancer Tournament", "Exit dialogue"},
            ChooseBartenderDialogue);
    }

    void ShowBartenderResult(const char* Line)
    {
        G_BartenderDialogue.Page = EDialoguePage::Result;
        player_ui::ShowDialogue("Bartender", Line,
            {"Do it again", "Return to last menu", "Exit dialogue"}, ChooseBartenderDialogue);
    }

    void ApplyBartenderCredits()
    {
        const Credits Cash = GetPlayerCreditsRetail();
        const Credits Delta = G_BartenderDialogue.Delta;
        if (Delta < 0 && Cash < TestAmount)
        {
            ShowBartenderResult("You don't have $2,000 to spare.");
            return;
        }
        if (Delta > 0 && Cash > MaxCredits - TestAmount)
        {
            ShowBartenderResult("Your account can't hold another $2,000.");
            return;
        }

        G_BartenderDialogue.Page = EDialoguePage::Waiting;
        G_BartenderDialogue.Expected = Cash + Delta;
        G_BartenderDialogue.ReplyDeadline = GetTickCount64() + 5000;
        player_ui::ShowDialogue("Bartender", "Let me check your account.", {}, ChooseBartenderDialogue);
        if (Delta > 0)
            ReqPlayerGainCashRetail(TestAmount);
        else
            ReqPlayerSpendCashRetail(TestAmount);
    }

    void ShowSkateAdmission(const char* Line)
    {
        G_BartenderDialogue.Page = EDialoguePage::Admission;
        player_ui::ShowDialogue(BartenderName, Line, {"Pay $10,000 and enter", "Decline"},
            ChooseBartenderDialogue);
    }

    void PaySkateAdmission()
    {
        if (!BaseDataList_get()->get_unloaded_room_data(SkateparkLocation()))
        {
            ShowSkateAdmission("The pad is closed at the moment.");
            return;
        }
        const Credits Cash = GetPlayerCreditsRetail();
        if (Cash < SkateparkFee)
        {
            ShowSkateAdmission("You'll need $10,000 for entry.");
            return;
        }
        G_BartenderDialogue.Page = EDialoguePage::AdmissionWaiting;
        G_BartenderDialogue.Expected = Cash - SkateparkFee;
        G_BartenderDialogue.ReplyDeadline = GetTickCount64() + 5000;
        player_ui::ShowDialogue(BartenderName, "I'm checking your payment.", {}, ChooseBartenderDialogue);
        ReqPlayerSpendCashRetail(SkateparkFee);
    }

    void ShowBowlingDirections(const char* Line)
    {
        G_BartenderDialogue.Page = EDialoguePage::Bowling;
        player_ui::ShowDialogue(BartenderName,Line,{"Go to Manhattan Lanes", "Back"},ChooseBartenderDialogue);
    }

    bool EnterBartenderRoom(unsigned Room)
    {
        if (!BaseDataList_get()->get_unloaded_room_data(Room))
            return false;
        G_BartenderDialogue = {};
        player_ui::CloseDialogue();
        ReleaseLook();
        SetFadeImmediate(1.f);
        QueueClientLocationChange(Room,0.f,true);
        return true;
    }

    void ChooseBartenderDialogue(unsigned Choice)
    {
        if (!CanTalkToBartender())
        {
            player_ui::CloseDialogue();
            return;
        }
        switch (G_BartenderDialogue.Page)
        {
        case EDialoguePage::Choices:
            if (Choice == 2)
                ShowSkateAdmission("They turned an old Manhattan launch pad into a skatepark. Entry is $10,000. Want in?");
            else if (Choice == 3)
                ShowBowlingDirections("Manhattan Lanes has three ten-pin lanes. Pick a terminal when you get there. Want to go?");
            else if (Choice == 4)
            {
                G_BartenderDialogue.Page = EDialoguePage::Skyline;
                player_ui::ShowDialogue(BartenderName, "Take the lift at the launchpad. The lounge is on the top floor.",
                    {"Take the lift", "Back"}, ChooseBartenderDialogue);
            }
            else if (Choice == 5)
                ShowTournamentMaps();
            else if (Choice == 6)
                player_ui::CloseDialogue();
            else if (Choice < 2)
            {
                G_BartenderDialogue.Delta = Choice == 0 ? TestAmount : -TestAmount;
                ApplyBartenderCredits();
            }
            break;
        case EDialoguePage::Result:
            if (Choice == 0)
                ApplyBartenderCredits();
            else if (Choice == 1)
                ShowBartenderChoices();
            else if (Choice == 2)
                player_ui::CloseDialogue();
            break;
        case EDialoguePage::Admission:
            if (Choice == 0)
                PaySkateAdmission();
            else if (Choice == 1)
                ShowBartenderChoices();
            break;
        case EDialoguePage::Bowling:
            if (Choice == 1)
                ShowBartenderChoices();
            else if (Choice == 0)
            {
                if (!EnterBartenderRoom(BowlingLocation()))
                    ShowBowlingDirections("The lanes are closed at the moment.");
            }
            break;
        case EDialoguePage::Skyline:
            if (Choice == 1)
                ShowBartenderChoices();
            else if (Choice == 0 && !EnterBartenderRoom(MakeLocationID(CreateID("Li01_01_Base"),SkylineRoomName)))
                player_ui::ShowDialogue(BartenderName, "The lift is closed at the moment.",
                    {"Try again", "Back"}, ChooseBartenderDialogue);
            break;
        default:
            break;
        }
    }

    void UpdateBartenderDialogue()
    {
        if (G_BartenderDialogue.Page == EDialoguePage::AdmissionWaiting)
        {
            if (GetPlayerCreditsRetail() == G_BartenderDialogue.Expected)
            {
                G_BartenderDialogue = {};
                player_ui::CloseDialogue();
                if (GetClientLocationCurrentBase() == CreateID("Li01_01_Base"))
                {
                    ReleaseLook();
                    SetFadeImmediate(1.f);
                    QueueClientLocationChange(SkateparkLocation(), 0.f, true);
                }
            }
            else if (GetTickCount64() >= G_BartenderDialogue.ReplyDeadline)
            {
                G_BartenderDialogue = {};
                if (player_ui::DialogueIsOpen() && CanTalkToBartender())
                    ShowSkateAdmission("I haven't received confirmation. Check your balance before trying again.");
            }
            return;
        }
        if (!player_ui::DialogueIsOpen())
            return;
        if (!CanTalkToBartender())
        {
            player_ui::CloseDialogue();
            return;
        }
        if (G_BartenderDialogue.Page != EDialoguePage::Waiting)
            return;
        const Credits Cash = GetPlayerCreditsRetail();
        if (Cash == G_BartenderDialogue.Expected)
        {
            const std::string Line = std::string(G_BartenderDialogue.Delta > 0 ?
                "I added $2,000. Your balance is $" : "I removed $2,000. Your balance is $") +
                std::to_string(Cash) + ".";
            ShowBartenderResult(Line.c_str());
        }
        else if (GetTickCount64() >= G_BartenderDialogue.ReplyDeadline)
        {
            ShowBartenderResult("I did not get confirmation. Check your balance before trying again.");
        }
    }

    void ReleaseMotion(int& Handle, unsigned& Script)
    {
        if (G_BaseWalk.Player != nullptr && Handle != -1)
        {
            DALib::Deform->DestroyHandle(G_BaseWalk.Deformable, Handle);
            G_BaseWalk.Player->RemoveMotionHandle(Handle);
        }
        if (Script != 0)
            GetCharacterInfoDb()->ReleaseScript(Script);
        Handle = -1;
        Script = 0;
    }

    void StopMotion()
    {
        ReleaseMotion(G_BaseWalk.MotionHandle,G_BaseWalk.MotionId);
        ReleaseMotion(G_BaseWalk.OutgoingMotion,G_BaseWalk.OutgoingScript);
        G_BaseWalk.MotionKind = -1;
        G_BaseWalk.BlendRemaining = 0.f;
    }

    void ReleasePlayer(bool bRestore, bool bResumeOwnScript = false)
    {
        ReleaseLook();
        player_ui::SetWalkInteractionHint(nullptr);
        G_BaseWalk.Jump = {};
        if (G_BaseWalk.Player == nullptr)
            return;
        StopMotion();
        FCharacterObject* const Player = G_BaseWalk.Player;
        if (bRestore && Player->Lod.Instance == G_BaseWalk.Deformable)
        {
            DALib::Deform->SetPosePos(Player->Lod.Instance, G_BaseWalk.SavedPosition);
            DALib::Deform->SetPoseOri(Player->Lod.Instance, G_BaseWalk.SavedOrientation);
            Player->SetFloat1C(G_BaseWalk.SavedHeight);
            // SetPosePos applies animation floor offsets. Restore the exact root as well.
            DALib::Engine->SetInstancePosition(Player->GetEngineInstance(), G_BaseWalk.SavedPosition);
            DALib::Engine->UpdateInstance(Player->GetEngineInstance(), 0, nullptr);
        }
        if (bRestore)
        {
            FRoomCamera* const Camera = GetRoomRuntimeRoomCamera(G_BaseWalk.Room);
            if (Camera != nullptr)
            {
                Camera->SetTransform(G_BaseWalk.SavedCamera);
                RoomCameraSetHalfFovX(Camera, G_BaseWalk.SavedHalfFov);
                RoomCameraSetZNear(Camera, G_BaseWalk.SavedNear);
            }
        }
        if ((bRestore || bResumeOwnScript) && !G_BaseWalk.bOwnPlayer &&
            Player->Lod.Instance == G_BaseWalk.Deformable && Player->ScriptState == 0 &&
            Player->OwnScript == nullptr)
        {
            Player->SetOwnScript(G_BaseWalk.SavedScript.empty() ? nullptr :
                                   G_BaseWalk.SavedScript.c_str(), 0);
            Player->bNoUpdate = G_BaseWalk.bSavedNoUpdate ? 1 : 0;
        }
        bool const bDeletePlayer = G_BaseWalk.bOwnPlayer;
        G_BaseWalk.bOwnPlayer = false;
        G_BaseWalk.Player = nullptr;
        G_BaseWalk.Deformable = nullptr;
        G_BaseWalk.Room = nullptr;
        if (bDeletePlayer)
            delete Player;
    }

    void SuspendPlayer(bool bSameRoom)
    {
        bool const bCameraTaken = RoomControlGetField1338(G_BaseWalk.Room) != 0 ||
            GetLetterboxTarget() != 0.0f || GetLetterboxAmount() != 0.0f ||
            G_BaseWalk.Player->ScriptState != 0;
        // A same-room fade must retain the classic view for the next toggle-off. A script
        // or camera track has already installed its own view, so leave that view alone.
        ReleasePlayer(bSameRoom && !bCameraTaken, true);
    }

    void ApplyPose()
    {
        auto* const Player = G_BaseWalk.Player;
        auto& Feet = G_BaseWalk.Pose.Position;
        void* const Instance = Player->GetEngineInstance();
        float Orientation[9];
        auto RenderPose = G_BaseWalk.Pose;
        if (G_SkateRoom == G_BaseWalk.Room && G_BaseWalk.bUseCollision)
        {
            RenderPose.Position[1] += FSkateRun::DeckHeight;
            RenderPose.Yaw += 1.05f + G_Skate.TrickRotation(ESkateTrick::Spin);
        }
        RenderPose.CharacterOrientation(Orientation);
        const float Floor = RenderPose.Position[1];
        if (G_BaseWalk.bUseCollision && std::abs(Player->Float1C-Floor) > .0001f)
            Player->SetFloat1C(Floor);

        DALib::Deform->SetPosePos(G_BaseWalk.Deformable, RenderPose.Position);
        // The deformable adds the animation's hip height to its floor reference. Preserve
        // that root Y while enforcing the controller's horizontal position after the mixer.
        const float RootY = G_BaseWalk.bUseCollision
            ? DALib::Engine->GetInstancePosition(Instance)[1] : Feet[1];
        DALib::Deform->SetPoseOri(G_BaseWalk.Deformable, Orientation);
        float Root[3] = {Feet[0],RootY,Feet[2]};
        DALib::Engine->SetInstancePosition(Instance,Root);
        Player->bPoseDirty = 1;
    }

    void SetMotion(int Kind)
    {
        if (Kind == G_BaseWalk.MotionKind)
            return;
        char const* const Names[3] = {
            "Sc_MLBODY_STND_IDLE_000LV_xa_04",
            "Sc_MLBODY_WLKG_000LV_XA_01",
            "Sc_MLBODY_RNNG_CYCL_000LV_XD_00"};
        // These locomotion clips have matching end poses, unlike the stand-to-move
        // transitions. Match their stride cadence to the controller's world speed.
        float const Rates[3] = {1.0f, 1.525f, 0.9556f};
        FCharacterInfoDb* const Db = GetCharacterInfoDb();
        const char* MotionName = Names[Kind];
        if (TournamentMap() >= 0)
        {
            if (Kind==0)
                MotionName = "Sc_MLBODY_STND_AIM_GUN_FRWD_000LV_XA_02";
            else if (Kind==1)
                MotionName = "Sc_MLBODY_WLKG_HOLD_GUN_RHAND_000LV_XA_02";
        }
        std::map<unsigned, FCharacterScript>::const_iterator const It =
            Db->Scripts.find(CreateID(MotionName));
        if (It == Db->Scripts.end())
            return;
        // Animation playback uses the resource's original spelling, unlike CreateID lookup.
        char const* const Name = It->second.Name.c_str();
        void* const Script = GetCharacterInfoDb()->AcquireScriptByName(Name);
        if (Script == reinterpret_cast<void*>(static_cast<intptr_t>(-1)))
            return;
        ReleaseMotion(G_BaseWalk.OutgoingMotion,G_BaseWalk.OutgoingScript);
        G_BaseWalk.OutgoingMotion = G_BaseWalk.MotionHandle;
        G_BaseWalk.OutgoingScript = G_BaseWalk.MotionId;
        G_BaseWalk.BlendRemaining = .18f;
        G_BaseWalk.MotionHandle = -1;
        G_BaseWalk.MotionId = CreateID(Name);
        // IAnimation2 playback flags: 2 loops; no XYZ root loop accumulation.
        DALib::Deform->Play(G_BaseWalk.Deformable, &G_BaseWalk.MotionHandle, Script,
                             const_cast<char*>(Name), AsOpaqueDword(0.0f), AsOpaqueDword(0.18f),
                             AsOpaqueDword(Rates[Kind]), AsOpaqueDword(1.0f), AsOpaqueDword(2UL),
                             AsOpaqueDword(G_BaseWalk.Pose.Yaw + 3.14159265359f), nullptr);
        if (G_BaseWalk.MotionHandle != -1)
            G_BaseWalk.Player->AddMotionHandle(G_BaseWalk.MotionHandle);
        G_BaseWalk.MotionKind = Kind;
    }

    void AdvanceMotionBlend(float Dt)
    {
        if (G_BaseWalk.OutgoingMotion == -1 && G_BaseWalk.OutgoingScript == 0)
            return;
        G_BaseWalk.BlendRemaining -= Dt;
        if (G_BaseWalk.BlendRemaining <= 0.f)
            ReleaseMotion(G_BaseWalk.OutgoingMotion, G_BaseWalk.OutgoingScript);
    }

    FCharacterObject* CreateWalkPlayer(FRoomRuntime* Room)
    {
        RoomData* const Data = GetRoomRuntimeRoomData(Room);
        CharPlaceInfo* Spawn = nullptr;
        for (unsigned Index = 0; Index < Data->CharacterPlacements.size(); ++Index)
        {
            CharPlaceInfo* const Placement = Data->CharacterPlacements[Index];
            if (Placement->CharType != 1)
                continue;
            if (Spawn == nullptr)
                Spawn = Placement;
            if (Placement->Posture == 0)
            {
                Spawn = Placement;
                break;
            }
        }
        if (Spawn == nullptr)
            return nullptr;
        CharacterProperties Props;
        GetCostumeDescriptions()->get_costume("trent", Props.Cost);
        // A private body keeps this optional avatar independent of scripted/shared PCs.
        return CreateCharacterObject(Props, Spawn, -1, Room, 0, Spawn->Frame);
    }

    bool AcquirePlayer(FRoomRuntime* Room, FCharacterObject* Player)
    {
        void* const Instance = Player->GetEngineInstance();
        if (Instance == reinterpret_cast<void*>(static_cast<intptr_t>(-1)))
            return false;
        FRoomCamera* const Camera = GetRoomRuntimeRoomCamera(Room);
        if (Camera == nullptr)
            return false;
        G_BaseWalk.Room = Room;
        G_BaseWalk.Player = Player;
        LoadWalkCollision();
        G_BaseWalk.VelocityX = G_BaseWalk.VelocityZ = 0.f;
        G_BaseWalk.CameraDistance = 3.f;
        G_BaseWalk.Deformable = Player->Lod.Instance;
        std::memcpy(G_BaseWalk.SavedPosition, DALib::Engine->GetInstancePosition(Instance),
                    sizeof(G_BaseWalk.SavedPosition));
        std::memcpy(G_BaseWalk.SavedOrientation, DALib::Engine->GetInstanceOrientation(Instance),
                    sizeof(G_BaseWalk.SavedOrientation));
        std::memcpy(G_BaseWalk.SavedCamera, Camera->Orient, sizeof(G_BaseWalk.SavedOrientation));
        std::memcpy(G_BaseWalk.SavedCamera + 9, Camera->Pos, sizeof(G_BaseWalk.SavedPosition));
        G_BaseWalk.SavedHalfFov = Camera->HalfFovXDeg;
        G_BaseWalk.SavedNear = Camera->ZNear;
        G_BaseWalk.SavedHeight = Player->Float1C;
        G_BaseWalk.SavedScript = Player->OwnScriptName != nullptr ? Player->OwnScriptName : "";
        G_BaseWalk.bSavedNoUpdate = Player->bNoUpdate != 0;
        std::memcpy(G_BaseWalk.Pose.Position, G_BaseWalk.SavedPosition, sizeof(G_BaseWalk.SavedPosition));
        G_BaseWalk.bUseCollision = false;
        G_BaseWalk.bLoggedMove = false;
        if (!G_WalkCollision.Empty())
        {
            auto& Position = G_BaseWalk.Pose.Position;
            FWalkPoint Start{Position[0],Position[1],Position[2]};
            const auto* Placement = Player->Placement;
            if (G_BaseWalk.bOwnPlayer && Placement != nullptr)
                Start = {Placement->Frame.Pos.x,Placement->Frame.Pos.y,Placement->Frame.Pos.z};
            G_BaseWalk.bUseCollision = G_WalkCollision.Place(Start);
            if (!G_BaseWalk.bUseCollision && Placement != nullptr && !G_BaseWalk.bOwnPlayer)
            {
                Start = {Placement->Frame.Pos.x,Placement->Frame.Pos.y,Placement->Frame.Pos.z};
                G_BaseWalk.bUseCollision = G_WalkCollision.Place(Start);
            }
            if (G_BaseWalk.bUseCollision)
            {
                Position[0] = Start.X;
                Position[1] = Start.Y;
                Position[2] = Start.Z;
            }
            playtest::Event("walk_spawn","room=%u grounded=%d engine=%.3f,%.3f,%.3f feet=%.3f,%.3f,%.3f",
                GetClientLocationCurrentRoom(),G_BaseWalk.bUseCollision?1:0,
                G_BaseWalk.SavedPosition[0],G_BaseWalk.SavedPosition[1],G_BaseWalk.SavedPosition[2],
                Position[0],Position[1],Position[2]);
        }
        G_BaseWalk.Pose.Yaw = std::atan2(G_BaseWalk.SavedOrientation[2], G_BaseWalk.SavedOrientation[8]);
        G_BaseWalk.Pose.CameraYaw = G_BaseWalk.Pose.Yaw;
        G_BaseWalk.Pose.Pitch = 0.18f;
        Player->SetOwnScript(nullptr, 0);
        Player->bNoUpdate = 0;
        RoomCameraSetHalfFovX(Camera, 35.0f);
        RoomCameraSetZNear(Camera, InLiberty() ? .16f : .05f);
        SetMotion(0);
        return true;
    }

#include "base_tournament_client.inl"

    class FBaseWalkButton : public NnButtonControl
    {
    public:
        FButtonMontageTile IconTile;

        void ShowToolTip() override
        {
            FToolTipHoverInfo Info;
            ToolTipHoverInit(&Info);
            Info.Ids = G_BaseWalk.bEnabled ? -100002 : -100001;
            ToolTipHoverSetCaption(&Info,
                G_BaseWalk.bEnabled ? L"Walk mode: ON" : L"Walk mode: OFF");
            for (int Index = 0; Index < 3; ++Index)
            {
                Info.WorldPos[Index] = Position[Index] + Offset[Index];
                Info.HalfExtents[Index] = HalfExtents[Index];
            }
            Info.bLive = 1;
            NnToolTipFeedHover(&Info);
        }
    };

    class FBaseWalkPanel : public WinControl
    {
    public:
        FBaseWalkButton* Button = nullptr;

        bool Create(Win3D* NewParent, void* Data) override
        {
            ClassName = "BaseWalkPanel";
            SetName("BaseWalkPanel");
            DrawLayer = 0x6c;
            DrawSubLayer = 6;
            Win3D::Create(NewParent, Data);
            float const Position[3] = {0.0f, 0.0f, -1.0f};
            float const Extents[3] = {
                FBaseWalkIconLayout::IconHalfExtent, FBaseWalkIconLayout::IconHalfExtent, 0.0f};
            Button = new FBaseWalkButton;
            if (!Button->Create(this, nullptr))
            {
                delete Button;
                Button = nullptr;
                return false;
            }
            Button->SetName("BaseWalkToggle");
            Button->Init("Interface\\NeuroNet\\Icons\\nn_playerstatus.3db", nullptr,
                "ui_select_item", nullptr, Position, nullptr, Extents, 0, 0, 0, 1, -1, 0, 0);
            if (Button->MontageTile == nullptr)
                return false;
            // Keep the shared atlas tile unchanged; only this button has a compact size.
            Button->IconTile = *Button->MontageTile;
            Button->IconTile.Scale = FBaseWalkIconLayout::IconScale;
            Button->MontageTile = &Button->IconTile;
            RefreshSelection();
            return true;
        }

        bool UpdatePlacement()
        {
            Win3D* const Found = Win3DFindByName("NavBar");
            if (Found == nullptr)
                return false;
            NavBar* const Bar = static_cast<NavBar*>(Found->AsWinControl());
            if (Bar == nullptr || Bar->ManeuverFrame == nullptr)
                return false;
            WinControl* RoomButton = nullptr;
            for (std::list<FNavBarButton>::const_iterator It = Bar->Buttons.begin();
                 It != Bar->Buttons.end(); ++It)
            {
                if (It->bRoomSwitch != 0)
                {
                    RoomButton = It->Control;
                    break;
                }
            }
            if (RoomButton == nullptr)
                return false;
            FSpaceCamera const* const Camera = Win3DGetCamera();
            void* const FrameInstance = Bar->ManeuverFrame->MeshHolder.EngineInstance;
            float FrameRadius;
            float LocalCenter[3];
            DALib::Engine->GetInstanceExtent(FrameInstance, 0, &FrameRadius, LocalCenter);
            if (FrameRadius <= 0.0f)
                return false;
            float const* const Frame = DALib::Engine->GetInstanceTransform(FrameInstance);
            float Center[3];
            for (int Row = 0; Row < 3; ++Row)
                Center[Row] = Frame[9 + Row] + Frame[Row * 3] * LocalCenter[0] +
                    Frame[Row * 3 + 1] * LocalCenter[1] + Frame[Row * 3 + 2] * LocalCenter[2];
            float const* const RoomPosition =
                DALib::Engine->GetInstancePosition(RoomButton->MeshHolder.EngineInstance);
            float const ToolbarLeft = Camera->HalfWidth +
                (Center[0] - FrameRadius) * Camera->XScale / -Center[2];
            float const ToolbarCenterY = Camera->HalfHeight +
                RoomPosition[1] * Camera->YScale / -RoomPosition[2];
            FBaseWalkIconLayout const Layout = FBaseWalkIconLayout::Calculate(
                Camera->HalfWidth, Camera->HalfHeight, Camera->XScale, Camera->YScale,
                ToolbarLeft, ToolbarCenterY);
            std::memcpy(Button->Offset, Layout.ButtonPosition, sizeof(Button->Offset));
            std::memcpy(Button->HalfExtents, Layout.HalfExtents, sizeof(Button->HalfExtents));
            SetPosition(Position);
            return true;
        }

        void RefreshSelection()
        {
            Button->SetProperty(0xc, G_BaseWalk.bEnabled ? 1 : 0, 0);
        }

        intptr_t SetProperty(int Message, uintptr_t A, uintptr_t B) override
        {
            if (Message == 0x26 && A == reinterpret_cast<uintptr_t>(Button))
            {
                ReleasePlayer(true);
                G_BaseWalk.bEnabled = !G_BaseWalk.bEnabled;
                G_BaseWalk.bWaitingForRelease = false;
                RefreshSelection();
                return 1;
            }
            return WinControl::SetProperty(Message, A, B);
        }
    };

    FBaseWalkPanel* G_BaseWalkPanel = nullptr;
}

void BaseWalkTick(float DeltaSeconds)
{
    if (!IsBase())
        return;
    UpdateBartenderDialogue();
    const int arena = TournamentMap();
    const bool inArena = arena >= 0;
    if (!inArena && G_Tournament.Room)
        LeaveTournament();
    const bool Skating = InSkatepark();
    const bool AtAlley = InBowlingAlley();
    const bool AtApartment = InApartment() || InNewarkObservationRoom();
    const bool AtLiberty = InLiberty();
    if (!AtLiberty && G_Liberty.Room)
        LeaveLiberty();
    if (!AtApartment && G_Apartment.Room)
        LeaveApartment();
    if (!AtAlley && G_Bowling.Room)
        LeaveBowlingRoom();
    if (!Skating && G_SkateRoom)
    {
        G_SkateRoom = nullptr;
        G_Skate = {};
        player_ui::SetSkateHud(nullptr);
    }
    if (inArena || Skating || AtAlley || AtApartment || AtLiberty)
        G_BaseWalk.bEnabled = true;
    G_BaseWalk.InterfaceFade.Tick(DeltaSeconds, G_BaseWalk.bLooking);
    if (G_BaseWalkPanel == nullptr)
    {
        G_BaseWalkPanel = new FBaseWalkPanel;
        if (!G_BaseWalkPanel->Create(nullptr, nullptr))
        {
            Win3DDeleteTree(G_BaseWalkPanel);
            G_BaseWalkPanel = nullptr;
        }
    }
    if (G_BaseWalkPanel != nullptr)
    {
        bool const bPlaced = G_BaseWalkPanel->UpdatePlacement();
        G_BaseWalkPanel->SetHiddenWithChildren(inArena || Skating || AtAlley || AtApartment || AtLiberty || !bPlaced || G_ModalCaptureCount != 0 ||
            GetLetterboxAmount() != 0.0f ||
            (GetClientMouseCursorDrawFlag() == 0 && !BaseWalkShouldDrawInterface()));
    }
    if (!G_BaseWalk.bEnabled)
        return;
    FRoomRuntime* const Room = static_cast<FRoomRuntime*>(GetClientCurrentLocationRuntime());
    FCharacterObject* Player = Room != nullptr ? RoomControlPlayerCharacter(Room) : nullptr;
    if (Player == nullptr && G_BaseWalk.Room == Room && G_BaseWalk.bOwnPlayer)
        Player = G_BaseWalk.Player;
    bool bAvailable = WorldAvailable(Room, Player);
    if (G_BaseWalk.Player != nullptr && (Room != G_BaseWalk.Room || Player != G_BaseWalk.Player ||
        Player->Lod.Instance != G_BaseWalk.Deformable || !bAvailable))
    {
        SuspendPlayer(Room == G_BaseWalk.Room);
        Player = Room != nullptr ? RoomControlPlayerCharacter(Room) : nullptr;
        bAvailable = WorldAvailable(Room, Player);
    }
    if (G_BaseWalk.bWaitingForRelease || !RoomAvailable(Room))
    {
        player_ui::SetWalkInteractionHint(nullptr);
        return;
    }
    if (AtApartment && G_Apartment.Room != Room)
        AttachApartment(Room);
    if (Player == nullptr)
    {
        Player = CreateWalkPlayer(Room);
        G_BaseWalk.bOwnPlayer = Player != nullptr;
        bAvailable = WorldAvailable(Room, Player);
    }
    if (!bAvailable || (G_BaseWalk.Player == nullptr && !AcquirePlayer(Room, Player)))
    {
        if (G_BaseWalk.bOwnPlayer)
        {
            G_BaseWalk.bOwnPlayer = false;
            delete Player;
        }
        return;
    }
    if (inArena && G_Tournament.Room != Room)
        AttachTournament(Room,static_cast<unsigned>(arena));
    const bool bHasInput = InputAvailable();
    const auto& local = G_Tournament.Match.Actors[0];
    const bool canMove = (bHasInput || !AtLiberty) && (!inArena || (G_Tournament.Ready && !G_Tournament.Leaving &&
        local.Alive() && G_Tournament.Match.Winner < 0));
    if (!bHasInput)
        ReleaseLook();
    if (!bHasInput || !canMove)
        G_BaseWalk.VelocityX = G_BaseWalk.VelocityZ = 0.f;
    const float Forward = canMove ? static_cast<float>(G_BaseWalk.bKeys[0])-G_BaseWalk.bKeys[1] : 0.f;
    const float Strafe = canMove ? static_cast<float>(G_BaseWalk.bKeys[3])-G_BaseWalk.bKeys[2] : 0.f;
    const float Dt = std::clamp(DeltaSeconds,0.f,.075f);
    G_BaseWalk.FrameSeconds = Dt;
    if (AtLiberty)
    {
        TickLiberty(Dt);
        if (!G_Liberty.Ready || !G_BaseWalk.bUseCollision)
            return;
        if (G_Liberty.FreeCamera)
        {
            TickLibertyFreeCamera(Dt,bHasInput);
            AdvanceMotionBlend(Dt);
            SetMotion(0);
            ApplyPose();
            player_ui::SetWalkInteractionHint(bHasInput ?
                "Free camera | WASD move, Q/E height, Shift fast, F6 return" : nullptr);
            return;
        }
    }
    if (AtAlley)
    {
        if (G_Bowling.Room != Room)
            AttachBowlingRoom(Room);
        if (!IsClientServerTickPaused() && !player_ui::CapturesInput())
        {
            for (auto& Lane : G_Bowling.Lanes)
                Lane.Tick(Dt);
        }
        if (G_Bowling.Armed)
        {
            auto& Lane = G_Bowling.Lanes[G_Bowling.Selected];
            auto& Pose = G_BaseWalk.Pose;
            Pose.Position[0] = bowling::LaneCenter(G_Bowling.Selected);
            Pose.Position[1] = .026f;
            Pose.Position[2] = bowling::ApproachZ;
            Pose.Yaw = Pose.CameraYaw = 0.f;
            Pose.Pitch = .15f;
            if (bHasInput && Lane.State == bowling::Phase::Ready && !Lane.ScoreSheet.Finished)
            {
                Lane.Aim = std::clamp(Lane.Aim-Strafe*.83f*Dt,-1.45f,1.45f);
                Lane.Power = std::clamp(Lane.Power+Forward*.63f*Dt,.24f,1.f);
            }
            AdvanceMotionBlend(Dt);
            SetMotion(0);
            ApplyPose();
            PresentBowlingHud();
            return;
        }
    }
    if (Skating && G_BaseWalk.bUseCollision)
    {
        if (G_SkateRoom != Room)
        {
            G_SkateRoom = Room;
            G_Skate = {};
            // The park lane runs along +Z from its authored spawn.
            G_BaseWalk.Pose.CameraYaw = 0.f;
        }
        auto& Pose = G_BaseWalk.Pose;
        const FWalkPoint Before{Pose.Position[0], Pose.Position[1], Pose.Position[2]};
        const auto Next = G_Skate.Tick(Before, G_BaseWalk.bKeys[0], G_BaseWalk.bKeys[1], Strafe,
            bHasInput ? Dt : 0.f, G_WalkCollision);
        Pose.Position[0] = Next.X;
        Pose.Position[1] = Next.Y;
        Pose.Position[2] = Next.Z;
        Pose.Yaw = G_Skate.Heading;
        if (!G_BaseWalk.bLooking)
            Pose.CameraYaw += std::remainder(Pose.Yaw-Pose.CameraYaw, FSkateRun::Tau) *
                (1.f-std::exp(-7.f*Dt));
        AdvanceMotionBlend(Dt);
        SetMotion(0);
        ApplyPose();
        PresentSkateHud();
        return;
    }
    const float Input = std::hypot(Forward,Strafe);
    const bool Run = G_BaseWalk.bKeys[4];
    const float TargetSpeed = Input > 0.f ? (inArena ? (Run ? 6.0f : 3.65f) : (Run ? 4.2f : 1.65f))/Input : 0.f;
    auto& Pose = G_BaseWalk.Pose;
    const float Sin = std::sin(Pose.CameraYaw), Cos = std::cos(Pose.CameraYaw);
    const float TargetX = (Sin*Forward-Cos*Strafe)*TargetSpeed;
    const float TargetZ = (Cos*Forward+Sin*Strafe)*TargetSpeed;
    const float Blend = 1.f-std::exp(-(Input > 0.f ? 14.f : 22.f)*Dt);
    G_BaseWalk.VelocityX += (TargetX-G_BaseWalk.VelocityX)*Blend;
    G_BaseWalk.VelocityZ += (TargetZ-G_BaseWalk.VelocityZ)*Blend;

    const FWalkPoint Before{Pose.Position[0],Pose.Position[1],Pose.Position[2]};
    const float StepX = G_BaseWalk.VelocityX*Dt, StepZ = G_BaseWalk.VelocityZ*Dt;
    FWalkPoint After;
    if (G_BaseWalk.Jump.Airborne)
        After = G_BaseWalk.Jump.Tick(Before, StepX, StepZ,
            IsClientServerTickPaused() ? 0.f : Dt, G_WalkCollision);
    else
        After = G_BaseWalk.bUseCollision && Dt > 0.f
            ? G_WalkCollision.Move(Before, StepX, StepZ)
            : FWalkPoint{Before.X + StepX, Before.Y, Before.Z + StepZ};
    if (Input > 0.f && !G_BaseWalk.bLoggedMove)
    {
        G_BaseWalk.bLoggedMove = true;
        playtest::Event("walk_move","room=%u dt=%.4f collision=%d request=%.5f,%.5f actual=%.5f,%.5f",
            GetClientLocationCurrentRoom(),Dt,G_BaseWalk.bUseCollision?1:0,
            StepX,StepZ,After.X-Before.X,After.Z-Before.Z);
    }
    const float DX = After.X-Before.X, DZ = After.Z-Before.Z;
    const float Speed = Dt > 0.f ? std::hypot(DX,DZ)/Dt : 0.f;
    if (inArena)
        Pose.Yaw = Pose.CameraYaw;
    else if (Speed > .12f)
    {
        const float TargetYaw = std::atan2(DX,DZ);
        const float Turn = std::remainder(TargetYaw-Pose.Yaw,6.28318530718f);
        Pose.Yaw += std::clamp(Turn,-12.f*Dt,12.f*Dt);
    }
    Pose.Position[0] = After.X;
    Pose.Position[1] = After.Y;
    Pose.Position[2] = After.Z;
    AdvanceMotionBlend(Dt);
    SetMotion(G_BaseWalk.Jump.Airborne || Speed < .14f ? 0 : Speed < (inArena ? 4.2f : 2.75f) ? 1 : 2);
    if (inArena && !G_Tournament.Leaving)
        TickTournament(Dt,bHasInput,Speed);
    ApplyPose();
    if (inArena)
        return;
    if (AtAlley)
        PresentBowlingHud();
    else if (AtLiberty)
        LibertyHint(bHasInput);
    else if (AtApartment)
        player_ui::SetWalkInteractionHint(bHasInput && NearApartmentConsole() ?
            (G_Apartment.LightingOnly ? "Lounge light controls" : "Apartment console") : nullptr);
    else
        player_ui::SetWalkInteractionHint(bHasInput && CanTalkToBartender()
            ? BartenderName : nullptr);
}

void BaseWalkAfterWorldUpdate()
{
    if (G_BaseWalk.Player == nullptr)
        return;
    if (!WorldAvailable(G_BaseWalk.Room, G_BaseWalk.Player))
    {
        SuspendPlayer(true);
        return;
    }
    ApplyPose();
    // Refresh world matrices after overriding the animated root, before drawing/hotspot picks.
    DALib::Engine->UpdateInstance(G_BaseWalk.Player->GetEngineInstance(), 0, nullptr);
    const bool Skating = G_SkateRoom == G_BaseWalk.Room && G_BaseWalk.bUseCollision;
    if (Skating)
        PresentSkateboard();
    const bool AtAlley = G_Bowling.Room == G_BaseWalk.Room;
    if (AtAlley)
        PresentBowlingProps();
    float Transform[12];
    if (G_Tournament.Room == G_BaseWalk.Room)
    {
        TournamentCamera(Transform);
        GetRoomRuntimeRoomCamera(G_BaseWalk.Room)->SetTransform(Transform);
        PresentTournamentWorld(Transform);
        return;
    }
    auto Pose = G_BaseWalk.Pose;
    if (G_Liberty.Room && G_Liberty.Room == G_BaseWalk.Room && G_Liberty.FreeCamera)
    {
        G_Liberty.FreeView.CameraTransform(Transform,0.f);
        GetRoomRuntimeRoomCamera(G_BaseWalk.Room)->SetTransform(Transform);
        return;
    }
    if (G_Liberty.Room && G_Liberty.Room == G_BaseWalk.Room && G_Liberty.FirstPerson)
    {
        Pose.Position[1] += .28f;
        Pose.CameraTransform(Transform,0.f);
        GetRoomRuntimeRoomCamera(G_BaseWalk.Room)->SetTransform(Transform);
        return;
    }
    if (Skating)
        Pose.Position[1] += .40f;
    if (AtAlley && G_Bowling.Armed)
    {
        Pose.Position[0] += .54f;
        Pose.Position[1] += .13f;
    }
    Pose.CameraTransform(Transform,0.f);
    const float Desired = Skating ? 4.6f : 3.f;
    const float Allowed = G_BaseWalk.bUseCollision ? G_WalkCollision.CameraDistance(
        {Transform[9],Transform[10],Transform[11]}, {Transform[2],Transform[5],Transform[8]},Desired) : Desired;
    G_BaseWalk.CameraDistance = (std::min)(Allowed,
        G_BaseWalk.CameraDistance + 7.f*G_BaseWalk.FrameSeconds);
    Pose.CameraTransform(Transform,G_BaseWalk.CameraDistance);
    GetRoomRuntimeRoomCamera(G_BaseWalk.Room)->SetTransform(Transform);
}

void BaseWalkBeforeInteraction()
{
    if (G_BaseWalk.Player != nullptr)
        ReleasePlayer(true);
    G_BaseWalk.bWaitingForRelease = G_BaseWalk.bEnabled;
}

bool BaseWalkHandleKey(unsigned Message, unsigned Key, unsigned Flags)
{
    if (!G_BaseWalk.bEnabled || !IsBase())
        return false;
    if (Message == WM_KEYUP || Message == WM_SYSKEYUP)
    {
        char const Keys[4] = {'W', 'S', 'A', 'D'};
        for (int Index = 0; Index < 4; ++Index)
            if (Key == static_cast<unsigned>(Keys[Index]))
                G_BaseWalk.bKeys[Index] = false;
        if (Key == VK_SHIFT)
            G_BaseWalk.bKeys[4] = false;
        if (Key == 'Q')
            G_Liberty.FreeDown = false;
        if (Key == 'E')
            G_Liberty.FreeUp = false;
    }
    if (G_BaseWalk.Player == nullptr || !InputAvailable())
        return false;
    bool const bDown = Message == WM_KEYDOWN;
    if (!bDown && Message != WM_KEYUP)
        return false;
    const bool bFirstPress = bDown && (Flags & ((1u << 30) | (1u << 29))) == 0;
    if (G_Tournament.Room)
    {
        switch (Key)
        {
        case 'V':
            if (bFirstPress)
                G_Tournament.FirstPerson = !G_Tournament.FirstPerson;
            return true;
        case '1':
        case '2':
            if (bFirstPress)
            {
                auto& actor = G_Tournament.Match.Actors[0];
                actor.Gun = Key-'1';
            }
            return true;
        case 'R':
            if (bFirstPress && G_Tournament.Match.Winner<0)
                tour::Match::Reload(G_Tournament.Match.Actors[0]);
            return true;
        case VK_ESCAPE:
        case VK_TAB:
            if (bFirstPress)
                ShowTournamentMenu();
            return true;
        case VK_SPACE:
            if (bFirstPress && G_Tournament.Match.Actors[0].Alive())
                G_BaseWalk.Jump.Start();
            return true;
        case 'W':
        case 'A':
        case 'S':
        case 'D':
        case VK_SHIFT:
            break;
        default:
            return Key != VK_F12 && Key != VK_F10;
        }
    }
    if (G_Bowling.Room && G_Bowling.Room == G_BaseWalk.Room)
    {
        if (Key == 'B')
        {
            if (bFirstPress)
                OpenBowlingScorecard();
            return true;
        }
        if (Key == 'E')
        {
            if (bFirstPress)
            {
                if (G_Bowling.Armed)
                {
                    G_Bowling.Armed = false;
                    ReleaseLook();
                }
                else if (const int Terminal = NearbyBowlingTerminal(); Terminal >= 0 && !G_BaseWalk.Jump.Airborne)
                    InteractBowlingTerminal(Terminal);
            }
            return true;
        }
        if (G_Bowling.Armed && Key == VK_SPACE)
        {
            if (bFirstPress)
                G_Bowling.Lanes[G_Bowling.Selected].Deliver();
            return true;
        }
    }
    if (G_SkateRoom == G_BaseWalk.Room && G_BaseWalk.bUseCollision)
    {
        if (Key == VK_SPACE || Key == 'Q' || Key == 'F')
        {
            if (bFirstPress)
            {
                if (Key == VK_SPACE)
                    G_Skate.Ollie();
                else
                    G_Skate.StartTrick(Key == 'Q' ? ESkateTrick::Kickflip : ESkateTrick::Spin);
            }
            return true;
        }
    }
    if (G_Liberty.Room && G_Liberty.Room == G_BaseWalk.Room)
    {
        if (Key == VK_F6)
        {
            if (bFirstPress)
                LibertyToggleFreeCamera();
            return true;
        }
        if (G_Liberty.FreeCamera && (Key == 'Q' || Key == 'E' || Key == VK_SPACE || Key == 'V'))
        {
            if (Key == 'Q')
                G_Liberty.FreeDown = bDown;
            if (Key == 'E')
                G_Liberty.FreeUp = bDown;
            return true;
        }
        if (Key == 'E' || Key == 'V')
        {
            if (bFirstPress && Key == 'E')
                UseLiberty();
            if (bFirstPress && Key == 'V')
                G_Liberty.FirstPerson = !G_Liberty.FirstPerson;
            return true;
        }
        if (Key == VK_SPACE && (!G_Liberty.Ready ||
            (LibertyInside() && G_Liberty.Lift.State != liberty::Phase::Open)))
            return true;
    }
    if (Key == VK_SPACE && G_BaseWalk.bUseCollision)
    {
        if (bFirstPress)
            G_BaseWalk.Jump.Start();
        return true;
    }
    if (Key == 'E' && NearApartmentConsole())
    {
        if (bFirstPress)
        {
            ReleaseLook();
            G_Apartment.Page = G_Apartment.LightingOnly ? ApartmentPage::Lighting : ApartmentPage::Home;
            ShowApartmentMenu();
        }
        return true;
    }
    if (Key == 'E' && CanTalkToBartender())
    {
        if (bFirstPress)
        {
            ReleaseLook();
            return ShowBartenderChoices();
        }
        return true;
    }
    char const Keys[4] = {'W', 'S', 'A', 'D'};
    for (int Index = 0; Index < 4; ++Index)
    {
        if (Key != static_cast<unsigned>(Keys[Index]))
            continue;
        G_BaseWalk.bKeys[Index] = bDown;
        return true;
    }
    if (Key == VK_SHIFT)
    {
        G_BaseWalk.bKeys[4] = bDown;
        return true;
    }
    return false;
}

bool BaseWalkConsumeMouseEvent(FMouseEvent const& Event)
{
    if ((G_Tournament.Room && !player_ui::CapturesInput()) ||
        G_BaseWalk.bLooking || G_BaseWalk.bConsumeLookEvents)
        return true;
    if (!InSkatepark() && !InBowlingAlley() && !InApartment() && !InNewarkObservationRoom() && G_BaseWalk.bEnabled && Event.ButtonIndex == 0 && Event.bMove == 0 &&
        Event.Record.Byte18 != 0 && Win3DGetHover() != nullptr &&
        (G_BaseWalkPanel == nullptr || !Win3DGetHover()->IsDescendantOf(G_BaseWalkPanel)))
    {
        BaseWalkBeforeInteraction();
    }
    return false;
}

bool BaseWalkMouseFrame(bool bRead, int DeltaX, int DeltaY, int CursorX, int CursorY)
{
    bool const bWasLooking = G_BaseWalk.bLooking;
    unsigned const Buttons = bRead ? GetClientMouseButtons() : 0;
    if (G_Tournament.Room && !G_Tournament.Leaving && G_BaseWalk.Player && InputAvailable() &&
        RoomAvailable(G_BaseWalk.Room))
    {
        if (!bWasLooking)
        {
            G_BaseWalk.CursorX = CursorX;
            G_BaseWalk.CursorY = CursorY;
            G_BaseWalk.SavedCursorFlag = GetClientMouseCursorDrawFlag();
            ReleaseHoveredHotspot();
            G_BaseWalk.bLooking = true;
        }
        if (bRead && bWasLooking && G_Tournament.Match.Actors[0].Alive())
            G_BaseWalk.Pose.Look(static_cast<float>(DeltaX),static_cast<float>(DeltaY),true);
        if (bRead && (Buttons & 1u)==0)
            G_Tournament.FireArmed = true;
        G_Tournament.Fire = bRead && G_Tournament.FireArmed && (Buttons & 1u)!=0;
        SetClientSoftwareCursor(G_BaseWalk.CursorX,G_BaseWalk.CursorY);
        SetClientMouseCursorDrawFlag(0);
        return true;
    }
    if (G_BaseWalk.bWaitingForRelease && (Buttons & 3u) == 0 &&
        InputAvailable())
        G_BaseWalk.bWaitingForRelease = false;
    bool const bAvailable = G_BaseWalk.Player != nullptr && InputAvailable() &&
        !G_Bowling.Armed && RoomAvailable(G_BaseWalk.Room) &&
        (bWasLooking || GetClientMouseCursorDrawFlag() != 0);
    bool bInteractiveTarget = false;
    if (!bWasLooking && bAvailable && (Buttons & 1u) != 0 &&
        (G_BaseWalk.MouseLook.PreviousButtons & 1u) == 0)
    {
        float Ray[3];
        Win3DUnprojectScreenRayDir(Win3DGetCamera(), static_cast<float>(CursorX),
                                 static_cast<float>(CursorY), Ray);
        int const Point[2] = {CursorX, CursorY};
        FHotspot* Hotspot = nullptr;
        bInteractiveTarget = player_ui::BowlingButtonAt(CursorX,CursorY) ||
            Win3DPick(Ray) != nullptr || FindHotspotAt(Point, &Hotspot);
    }
    EBaseWalkLookMode const Mode = G_BaseWalk.MouseLook.Update(Buttons, bAvailable, bInteractiveTarget);
    G_BaseWalk.bConsumeLookEvents = bWasLooking || Mode != EBaseWalkLookMode::None;
    if (Mode != EBaseWalkLookMode::None)
    {
        if (!G_BaseWalk.bLooking)
        {
            G_BaseWalk.CursorX = CursorX;
            G_BaseWalk.CursorY = CursorY;
            G_BaseWalk.SavedCursorFlag = GetClientMouseCursorDrawFlag();
            ReleaseHoveredHotspot();
            G_BaseWalk.bLooking = true;
        }
        // Start RMB from the current camera direction after a free LMB orbit.
        if (G_Liberty.FreeCamera && bWasLooking)
        {
            auto& View = G_Liberty.FreeView;
            View.CameraYaw = std::remainder(View.CameraYaw-static_cast<float>(DeltaX)*.004f,6.283185307f);
            View.Pitch = std::clamp(View.Pitch+static_cast<float>(DeltaY)*.004f,-1.52f,1.52f);
        }
        else if (!G_Liberty.FreeCamera)
            G_BaseWalk.Pose.Look(bWasLooking ? static_cast<float>(DeltaX) : 0.0f,
                            bWasLooking ? static_cast<float>(DeltaY) : 0.0f,
                            Mode == EBaseWalkLookMode::Steer && !InSkatepark());
        SetClientSoftwareCursor(G_BaseWalk.CursorX, G_BaseWalk.CursorY);
        SetClientMouseCursorDrawFlag(0);
        return true;
    }
    if (bWasLooking)
    {
        // Releasing either look button keeps movement keys that are still held.
        RestoreClientSoftwareCursor(G_BaseWalk.CursorX, G_BaseWalk.CursorY);
        SetClientMouseCursorDrawFlag(G_BaseWalk.SavedCursorFlag);
        G_BaseWalk.bLooking = false;
        G_BaseWalk.InterfaceFade.Tick(0.0f, false);
    }
    return bWasLooking;
}

void BaseWalkFocusLost()
{
    ReleaseLook();
}

bool BaseWalkIsLooking()
{
    return G_BaseWalk.bLooking;
}

bool BaseWalkTournamentActive()
{
    return TournamentMap()>=0;
}

bool BaseWalkHideCharacter(const FCharacterObject* character)
{
    if (G_Liberty.Room && character->Owner == G_Liberty.Room && character==G_BaseWalk.Player)
        return G_Liberty.FirstPerson && !G_Liberty.FreeCamera;
    if (!G_Tournament.Room || character->Owner != G_Tournament.Room)
        return false;
    if (character==G_BaseWalk.Player)
        return G_Tournament.CloseCamera || !G_Tournament.Match.Actors[0].Alive();
    for (int i=1; i<tour::Capacity; ++i)
        if (character==G_Tournament.Bots[i].Character)
            return !G_Tournament.Match.Actors[i].Alive();
    return false;
}

bool BaseWalkHideTournamentProp(const FObjectProp* prop)
{
    // bVisible controls room lighting. Keep hidden instances attached to their room.
    return G_Tournament.Room && !prop->bVisible && prop->Owner == G_Tournament.Room &&
        std::strncmp(prop->GetName(),"Tour",4)==0;
}

bool BaseWalkShouldDrawInterface()
{
    return !G_Tournament.Room && G_BaseWalk.bLooking && G_BaseWalk.SavedCursorFlag != 0 &&
        G_BaseWalk.InterfaceFade.Opacity() > 0.0f && RoomAvailable(G_BaseWalk.Room) &&
        !G_bNnScreenUp && G_ModalCaptureCount == 0 && !IsClientServerTickPaused() &&
        !IsClientLocationInTransition();
}

FBaseWalkInterfaceDraw::FBaseWalkInterfaceDraw() : SavedOpacity(G_BaseWalkInterfaceDrawOpacity)
{
    // Modal UI can draw while the gameflow tick is paused, before ReleaseLook runs.
    G_BaseWalkInterfaceDrawOpacity = G_BaseWalk.bLooking && InputAvailable() &&
        WorldAvailable(G_BaseWalk.Room, G_BaseWalk.Player) ?
        G_BaseWalk.InterfaceFade.Opacity() : 1.0f;
}

FBaseWalkInterfaceDraw::~FBaseWalkInterfaceDraw()
{
    G_BaseWalkInterfaceDrawOpacity = SavedOpacity;
}

float BaseWalkGetInterfaceDrawOpacity()
{
    return G_BaseWalkInterfaceDrawOpacity;
}

unsigned long BaseWalkFadeInterfaceColor(unsigned long Argb, bool bAdditive)
{
    return FBaseWalkInterfaceFade::FadeColor(Argb, G_BaseWalkInterfaceDrawOpacity, bAdditive);
}

void BaseWalkCharacterChanged(FCharacterObject* Character, bool bDestroying)
{
    if (Character != G_BaseWalk.Player)
        return;
    if (G_BaseWalk.bOwnPlayer && !bDestroying)
    {
        // Reload can replace the body. Detach its handles now; recreate after Load returns.
        ReleaseLook();
        StopMotion();
        G_BaseWalk.Deformable = nullptr;
        return;
    }
    if (bDestroying)
        G_BaseWalk.bOwnPlayer = false;
    ReleasePlayer(!bDestroying);
}

void BaseWalkCharacterScriptStarting(FCharacterObject* Character)
{
    // The private avatar is not published to the room's scripted-character slots.
    if (Character == G_BaseWalk.Player && !G_BaseWalk.bOwnPlayer)
        BaseWalkBeforeInteraction();
}

void BaseWalkRoomDestroyed(FRoomRuntime* Room)
{
    if (Room == G_Liberty.Room)
    {
        LeaveLiberty();
        G_WalkCollisionRoom = 0;
    }
    if (Room == G_Tournament.Room)
        LeaveTournament();
    if (Room == G_Apartment.Room)
        LeaveApartment();
    if (Room == G_Bowling.Room)
        LeaveBowlingRoom();
    if (Room == G_SkateRoom)
    {
        G_Skate = {};
        G_SkateRoom = nullptr;
        player_ui::SetSkateHud(nullptr);
    }
    if (Room == G_BaseWalk.Room)
    {
        player_ui::CloseDialogue();
        ReleasePlayer(false);
    }
}

void BaseWalkLeaveBase()
{
    if (G_Liberty.Room)
    {
        LeaveLiberty();
        G_WalkCollisionRoom = 0;
    }
    if (G_Tournament.Room)
        LeaveTournament();
    if (G_Apartment.Room)
        LeaveApartment();
    if (G_Bowling.Room)
        LeaveBowlingRoom();
    G_BartenderDialogue = {};
    G_Skate = {};
    G_SkateRoom = nullptr;
    player_ui::SetSkateHud(nullptr);
    player_ui::CloseDialogue();
    ReleasePlayer(false);
    G_BaseWalk.bEnabled = false;
    G_BaseWalk.bWaitingForRelease = false;
    G_BaseWalk.MouseLook = FBaseWalkMouseLook();
    if (G_BaseWalkPanel != nullptr)
    {
        Win3DDeleteTree(G_BaseWalkPanel);
        G_BaseWalkPanel = nullptr;
    }
}

#endif // FREELANCER_WALK_MODE
