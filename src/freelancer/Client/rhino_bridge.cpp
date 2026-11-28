#include "rhino_bridge.h"

#ifdef FREELANCER_WALK_MODE
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "rhino_bridge_deck.h"
#include "rhino_refit_layout.h"
#include "rhino_hauler_layout.h"
#include "rhino_meridian_layout.h"
#include "rhino_meridian_projection.h"
#include "rhino_meridian_lighting.h"
#include "render/shading.h"
#include "client_objdb.h"
#include "rhino_course.h"
#include "rhino_instrument_glyphs.h"

#include "DALib.h"
#include "character_info.h"
#include "character_select_equip.h"
#include "client_gameobj.h"
#include "client_mesh_load.h"
#include "common_id.h"
#include "common_misc.h"
#include "common_reputation.h"
#include "common_universe.h"
#include "engine/engbase.h"
#include "engine_character.h"
#include "engine_light.h"
#include "globals.h"
#include "hud_command_dispatch.h"
#include "hud_status_core.h"
#include "ids_strings.h"
#include "input_manager.h"
#include "nn_modal.h"
#include "player_behavior.h"
#include "player_spawn.h"
#include "space_camera.h"
#include "space_letterbox.h"
#include "space_scene_obj_draw.h"
#include "ui/PlayerMenus.h"
#include "win3d_render.h"
#include "win3d_immediate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string_view>
#include <windows.h>

namespace
{
constexpr char HelmCostume[] = "li_male_elite_2";
constexpr char HelmIdle[] = "Sc_MLBODY_STND_IDLE_SMALL_000LV_xa_05";
using rhino_bridge::DeckModels;
using rhino_bridge::DeckNames;
constexpr const char* AirlockModels[]{
    "cockpits\\liberty\\models\\rhino_airlock_inner.3db",
    "cockpits\\liberty\\models\\rhino_airlock_port.3db",
    "cockpits\\liberty\\models\\rhino_airlock_starboard.3db",
    "cockpits\\liberty\\models\\rhino_airlock_ramp.3db"
};
constexpr char BoardingHullModel[] = "cockpits\\liberty\\models\\rhino_boarding_hull.cmp";
constexpr char CargoDoorModel[] = "cockpits\\liberty\\models\\rhino_cargo_doors.cmp";
constexpr char KeelHullModel[] = "cockpits\\liberty\\models\\rhino_keel_hull.cmp";
constexpr char BoardingHullMaterials[] = "ships\\liberty\\li_playerships.mat";
constexpr char CargoLiftModel[] = "cockpits\\liberty\\models\\rhino_cargo_lift.3db";
constexpr char LiftGateModel[] = "cockpits\\liberty\\models\\rhino_lift_gate.3db";
constexpr const char* BayDoorNames[]{"BayDoor01_lod1", "BayDoor02_lod1"};
constexpr const char* Categories[]{"Planet", "Station", "Jumpgate", "Jumphole", "Route Destination", "Back"};
constexpr unsigned PageSize = 6;
constexpr unsigned MovementKeys[]{'W', 'S', 'A', 'D', VK_SHIFT};
constexpr unsigned RunKey = 4;

struct NativeRhinoView
{
    FClientMeshHolder mesh;
    void* doors[std::size(BayDoorNames)]{};
};

enum class RhinoInterior { Bridge, Refit, Hauler, Meridian };
namespace hauler { const char* Hint(); }
namespace meridian { const char* Hint(); }

struct
{
    bool active = false;
    RhinoInterior interior = RhinoInterior::Bridge;
    bool looking = false;
    bool keys[sizeof(MovementKeys)/sizeof(MovementKeys[0])]{};
    unsigned shipId = 0;
    FBaseWalkPose pose;
    float stride = 0.f;
    float bob = 0.f;
    FClientMeshHolder decks[std::size(DeckModels)];
    FClientMeshHolder engineeringFan;
    FClientMeshHolder airlockParts[std::size(AirlockModels)];
    NativeRhinoView boardingHull;
    NativeRhinoView cargoDoors;
    NativeRhinoView keelHull;
    FClientMeshHolder cargoLiftModel;
    FClientMeshHolder liftGateModel;
    rhino_bridge::CargoLift cargoLift;
    rhino_bridge::Airlock airlock;
    unsigned deck = 0;
    float fanAngle = 0.f;
    unsigned displaySystem = 0;
    wchar_t systemName[128]{};
    void* helm = nullptr;
    FEngineHandle helmRoot = -1;
    int helmMotion = -1;
    bool scriptAcquired = false;
} Bridge;

struct
{
    bool dock = false;
    unsigned category = 0;
    unsigned page = 0;
    std::vector<RhinoDestination> destinations;
} CourseMenu;

IObjRW* Player()
{
    return static_cast<IObjRW*>(GetPlayerObjRW());
}

bool UiOwnsInput()
{
    return player_ui::CapturesInput() || NnMainButtonHasActivePanel() ||
           !ClientInputIsActive();
}

void DropMouse()
{
    if (Bridge.looking)
        SetClientMouseCursorDrawFlag(1);
    Bridge.looking = false;
}

void ShowHelm();
void ShowCategories();
void ShowDestinations();

void ChooseDestination(unsigned choice)
{
    const unsigned first = CourseMenu.page * PageSize;
    const unsigned end = std::min<unsigned>(first + PageSize, static_cast<unsigned>(CourseMenu.destinations.size()));
    const unsigned count = end - first;
    if (choice < count)
    {
        player_ui::CloseApartmentConsole();
        RhinoCourseStart(CourseMenu.destinations[first + choice], CourseMenu.dock);
        return;
    }
    choice -= count;
    if (first && choice == 0)
        --CourseMenu.page;
    else if (end < CourseMenu.destinations.size() && choice == (first ? 1u : 0u))
        ++CourseMenu.page;
    else
        return ShowCategories();
    ShowDestinations();
}

void ShowDestinations()
{
    const unsigned first = CourseMenu.page * PageSize;
    const unsigned end = std::min<unsigned>(first + PageSize, static_cast<unsigned>(CourseMenu.destinations.size()));
    std::vector<std::string> labels;
    for (unsigned i = first; i < end; ++i)
        labels.push_back(CourseMenu.destinations[i].name);
    if (first)
        labels.emplace_back("Previous page");
    if (end < CourseMenu.destinations.size())
        labels.emplace_back("Next page");
    labels.emplace_back("Back");
    player_ui::ShowApartmentChoices(Categories[CourseMenu.category], "Choose a destination.", labels, ChooseDestination);
}

void ShowCategories()
{
    player_ui::ShowApartmentConsole(CourseMenu.dock ? "Set Course (Dock)" : "Set Course", "Choose a destination type.",
        {Categories[0], Categories[1], Categories[2], Categories[3], Categories[4], Categories[5]},
        [](unsigned choice) {
            if (choice >= 5)
                return ShowHelm();
            CourseMenu.category = choice;
            CourseMenu.page = 0;
            CourseMenu.destinations = RhinoCourseDestinations(static_cast<RhinoDestinationKind>(choice));
            ShowDestinations();
        });
}

void ChooseHelm(unsigned choice)
{
    // Dock and Go To use the same commands as the maneuver bar's keyboard shortcuts.
    constexpr unsigned commands[]{0x79u, 0x7au};
    if (!RhinoBridgeActive())
        return;
    if (choice == 2 || choice == 3)
    {
        CourseMenu.dock = choice == 3;
        return ShowCategories();
    }

    // The open dialogue hides the game cursor, which blocks native maneuvers.
    player_ui::CloseApartmentConsole();
    if (choice < 2)
        HudPostCommand(commands[choice], 0);
}

void ShowHelm()
{
    const char* status = RhinoCourseStatus();
    player_ui::ShowApartmentConsole("Helm Officer", *status ? status : "Give a flight order or set a course.",
                                    {"Dock", "Go To", "Set Course", "Set Course (Dock)", "Exit"}, ChooseHelm);
}

bool LoadDeckModel(FClientMeshHolder& holder, const char* path)
{
    return ClientMeshHolderHasInstance(&holder) ||
           (ClientMeshHolderLoad(&holder, path, "") && ClientMeshHolderHasInstance(&holder));
}

bool LoadNativeRhino(NativeRhinoView& view, const char* path, bool needDoors)
{
    auto& mesh = view.mesh;
    if (ClientMeshHolderHasInstance(&mesh))
        return true;
    if (!ClientMeshHolderLoad(&mesh, path, BoardingHullMaterials) ||
        !ClientMeshHolderHasInstance(&mesh))
        return false;
    if (!needDoors)
        return true;

    auto* const root = mesh.EngineInstance;
    for (void* child = DALib::Engine->GetRelatedInstance(root, 0, G_InvalidEngineHandle);
         child && child != G_InvalidEngineHandle;
         child = DALib::Engine->GetRelatedInstance(root, 0, child))
    {
        FEngineName out{};
        const FEngineName* name = DALib::Engine->GetInstanceName(&out, child);
        if (!name || !name->Text)
            continue;
        for (unsigned i = 0; i < std::size(BayDoorNames); ++i)
            if (_stricmp(name->Text, BayDoorNames[i]) == 0)
                view.doors[i] = child;
    }
    if (view.doors[0] && view.doors[1])
        return true;

    ClientMeshHolderRelease(&mesh);
    std::fill(std::begin(view.doors), std::end(view.doors), nullptr);
    return false;
}

#include "rhino_refit.inl"

bool LoadDeck(unsigned deck)
{
    if (!LoadDeckModel(Bridge.decks[deck], DeckModels[deck]))
        return false;
    if (deck == rhino_bridge::CargoDeck)
    {
        LoadDeckModel(Bridge.engineeringFan, "cockpits\\liberty\\models\\rhino_engineering_fan.3db");
        return LoadNativeRhino(Bridge.boardingHull, BoardingHullModel, true) &&
               LoadNativeRhino(Bridge.cargoDoors, CargoDoorModel, true) &&
               LoadDeckModel(Bridge.cargoLiftModel, CargoLiftModel) &&
               LoadDeckModel(Bridge.liftGateModel, LiftGateModel);
    }
    if (deck == rhino_bridge::AirlockDeck)
    {
        if (!LoadNativeRhino(Bridge.keelHull, KeelHullModel, false))
            return false;
        for (unsigned i = 0; i < std::size(AirlockModels); ++i)
            if (!LoadDeckModel(Bridge.airlockParts[i], AirlockModels[i]))
                return false;
        return true;
    }
    return true;
}

void EnterDeck(unsigned deck)
{
    Bridge.deck = deck;
    Bridge.pose = {};
    const bool airlock = deck == rhino_bridge::AirlockDeck;
    Bridge.pose.Position[2] = rhino_bridge::LayoutFor(deck).aft + (airlock ? .52f : 1.18f);
    if (airlock)
        Bridge.pose.Position[1] = rhino_bridge::AirlockFloor(Bridge.pose.Position[2]);
    Bridge.pose.Pitch = .035f;
    Bridge.bob = 0;
    Bridge.stride = 0;
    std::memset(Bridge.keys, 0, sizeof(Bridge.keys));
}

void ShowDecks()
{
    player_ui::ShowApartmentConsole(Bridge.deck == rhino_bridge::AirlockDeck ? "Turbolift" : "Deck Access", DeckNames[Bridge.deck],
        {DeckNames[0], DeckNames[1], DeckNames[2], DeckNames[3], "Back"}, [](unsigned choice) {
            if (choice >= std::size(DeckNames) || choice == Bridge.deck)
                return player_ui::CloseApartmentConsole();
            if (!LoadDeck(choice))
            {
                player_ui::ShowApartmentConsole("Deck Access", "The deck could not be loaded.", {"Back"},
                                                 [](unsigned) { ShowDecks(); });
                return;
            }
            player_ui::CloseApartmentConsole();
            EnterDeck(choice);
        });
}

void ShowAirlockControl()
{
    const auto& airlock = Bridge.airlock;
    const char* doors = airlock.OuterOpen() ? "Outer doors open." :
                        (!airlock.exterior && airlock.inner == 1.f) ? "Inner door open." : "Doors cycling.";
    const char* ramp = airlock.RampReady() ? " Ramp extended." :
                       (!airlock.extendRamp && airlock.ramp == 0.f) ? " Ramp stowed." : " Ramp moving.";
    const std::string status = std::string(doors) + ramp;
    player_ui::ShowApartmentConsole("Airlock Control", status.c_str(),
        {airlock.exterior ? "Cycle to interior" : "Cycle to exterior",
         airlock.extendRamp ? "Retract ramp" : "Extend ramp", "Back"}, [](unsigned choice) {
            if (choice == 0)
                Bridge.airlock.exterior = !Bridge.airlock.exterior;
            else if (choice == 1)
                Bridge.airlock.extendRamp = !Bridge.airlock.extendRamp;
            player_ui::CloseApartmentConsole();
        });
}

const char* Interaction()
{
    if (UiOwnsInput() || IsLetterboxVisible() || G_bNnScreenUp)
        return nullptr;
    if (Bridge.interior == RhinoInterior::Hauler)
        return hauler::Hint();
    if (Bridge.interior == RhinoInterior::Meridian)
        return meridian::Hint();
    if (Bridge.interior == RhinoInterior::Refit)
        return refit::Hint();
    const float x = Bridge.pose.Position[0], z = Bridge.pose.Position[2];
    const float accessRange = Bridge.deck == rhino_bridge::AirlockDeck ? .75f : 1.55f;
    if (rhino_bridge::Near(x, z, 0.f, rhino_bridge::LayoutFor(Bridge.deck).aft + .24f, accessRange))
        return Bridge.deck == rhino_bridge::AirlockDeck ? "Turbolift" : "Deck Access";
    if (Bridge.deck == 0 && rhino_bridge::NearHelm(Bridge.pose))
        return "Helm Officer";
    if (Bridge.deck == rhino_bridge::CargoDeck)
        return Bridge.cargoLift.Hint(rhino_bridge::CargoControlAt(x, z));
    if (Bridge.deck == rhino_bridge::AirlockDeck && z > rhino_bridge::InnerDoorZ + .49f &&
        z < rhino_bridge::OuterDoorZ - .49f &&
        rhino_bridge::Near(x, z, rhino_bridge::AirlockControlX, rhino_bridge::AirlockControlZ, 1.74f))
        return "Airlock Control";
    return nullptr;
}

void DrawInstrumentText(float x, float y, std::wstring_view text, float pixel, bool heading = false)
{
    constexpr float z = 2.726f;
    // Use the same -Z-facing winding as the screen glass. Keep the lettering
    // depth-tested against the crew and consoles as the player walks past.
    Win3DBegin(kWin3DTriangles);
    if (heading)
        Win3DColor3ub(104, 161, 167);
    else
        Win3DColor3ub(156, 231, 229);
    for (wchar_t c : text)
    {
        const auto& glyph = RhinoGlyphs[(c >= 32 && c < 127) ? c - 32 : '?' - 32];
        for (int row = 0; row < 12; ++row)
            for (int column = 0; column < 8; ++column)
            {
                if (!(glyph[row] & (128 >> column)))
                    continue;
                const float left = x - column * pixel, top = y - row * pixel;
                Win3DVertex3f(left, top, z);
                Win3DVertex3f(left - pixel, top - pixel, z);
                Win3DVertex3f(left - pixel, top, z);
                Win3DVertex3f(left, top, z);
                Win3DVertex3f(left, top - pixel, z);
                Win3DVertex3f(left - pixel, top - pixel, z);
            }
        x -= pixel * 8;
    }
    Win3DEnd();
}

std::wstring_view CurrentSystemName()
{
    const unsigned id = GetPlayerStarSystemIdRetail();
    if (id != Bridge.displaySystem)
    {
        Bridge.displaySystem = 0;
        Bridge.systemName[0] = L'\0';
        const auto* const system = id ? Universe::get_system(id) : nullptr;
        if (!system)
            return L"ACQUIRING SYSTEM";
        wchar_t name[128]{};
        if ((!system->GetStridName() || !GetIdsStringWWithRawFallback(system->GetStridName(), name, 128) ||
             !name[0]) && system->GetNickname())
            MultiByteToWideChar(CP_ACP, 0, system->GetNickname(), -1, name, 128);
        wchar_t decomposed[256]{};
        const int length = FoldStringW(MAP_COMPOSITE, name, -1, decomposed, 256);
        const wchar_t* current = length ? decomposed : name;
        auto* output = Bridge.systemName;
        for (; *current && output != Bridge.systemName + 127; ++current)
            if (*current < 0x0300 || *current > 0x036f)
                *output++ = *current;
        *output = L'\0';
        if (Bridge.systemName[0])
            Bridge.displaySystem = id;
    }
    return id && Bridge.systemName[0] ? Bridge.systemName : L"ACQUIRING SYSTEM";
}

#include "rhino_hauler.inl"
#include "rhino_meridian.inl"

void DrawInstruments()
{
    auto* const ship = static_cast<CShip*>(GetPlayerShipObject());
    if (!ship)
        return;
    const Vector speed = ship->get_velocity();
    const float value = ship->is_using_tradelane() ? ship->get_tradelane_speed() :
        std::sqrt(speed.x*speed.x + speed.y*speed.y + speed.z*speed.z);
    wchar_t speedText[24]{};
    std::swprintf(speedText, 24, L"%.0f M/S", value);
    const auto systemName = CurrentSystemName();

    Win3DDisable(kWin3DTexture2D);
    Win3DDisable(kWin3DLightingCap);
    DrawInstrumentText(2.91f,1.625f,L"FLIGHT SPEED",.0085f,true);
    DrawInstrumentText(-1.17f,1.625f,L"CURRENT SYSTEM",.0085f,true);
    DrawInstrumentText(2.91f,1.455f,speedText,.017f);
    // Fit long system names on the physical display and stay below the
    // immediate renderer's shared vertex limit by submitting one line at a time.
    const size_t split = systemName.size() > 21 ? systemName.rfind(L' ', 21) : std::wstring_view::npos;
    const auto first = split != std::wstring_view::npos && split > 0 ? systemName.substr(0, split) : systemName;
    const auto second = first.size() < systemName.size() ? systemName.substr(first.size() + 1) : std::wstring_view{};
    const auto drawName = [](float y, std::wstring_view line) {
        if (!line.empty())
            DrawInstrumentText(-1.17f,y,line.substr(0,40),std::min(.014f, .2175f / std::min<size_t>(line.size(),40)));
    };
    drawName(1.455f, first);
    drawName(1.290f, second);
}

bool LoadInterior()
{
    if (!LoadDeck(0))
        return false;
    if (Bridge.helm)
        return true;
    Costume costume{};
    GetCostumeDescriptions()->get_costume(HelmCostume,costume);
    FEngineCharacterBodyDesc body(costume);
    Bridge.helm = body.CreateDeformable();
    if (!Bridge.helm || DALib::Deform->GetFirstBone(Bridge.helm,&Bridge.helmRoot) != 0 ||
        Bridge.helmRoot == -1)
        return false;
    float position[]{rhino_bridge::HelmX,0.f,rhino_bridge::HelmZ};
    float orientation[]{-1,0,0,0,1,0,0,0,-1};
    DALib::Deform->SetHeight(Bridge.helm,0.f);
    DALib::Deform->SetPosePos(Bridge.helm,position);
    DALib::Deform->SetPoseOri(Bridge.helm,orientation);
    auto* const animation = GetCharacterInfoDb()->AcquireScriptByName(HelmIdle);
    if (animation == reinterpret_cast<void*>(-1))
        return false;
    Bridge.scriptAcquired = true;
    return DALib::Deform->Play(Bridge.helm,&Bridge.helmMotion,animation,const_cast<char*>(HelmIdle),
               AsOpaqueDword(0.f),AsOpaqueDword(0.f),AsOpaqueDword(1.f),
               AsOpaqueDword(1.f),AsOpaqueDword(2UL),AsOpaqueDword(-1.f),nullptr) == 0;
}
}

bool RhinoBridgeAssigned()
{
    static const unsigned Rhino = CreateID("li_freighter");
    return SinglePlayer() && GetPlayerShipArchetypeIdRetail() == Rhino && Player();
}

bool RhinoBridgeCanSwitch()
{
    const auto* const current = GetActiveSpaceCamera();
    return IsSpaceCameraControllerReady() && RhinoBridgeAssigned() && !IsLetterboxVisible() &&
           (current == GetFirstPersonSpaceCamera() || current == GetThirdPersonSpaceCamera());
}

bool RhinoBridgeActive()
{
    return Bridge.active && GetActiveSpaceCamera() == GetFirstPersonSpaceCamera() &&
           Bridge.shipId == GetPlayerShipId() && RhinoBridgeAssigned();
}

static bool ToggleRhinoInterior(RhinoInterior interior,bool atPilot=false)
{
    if (RhinoBridgeActive() && Bridge.interior == interior)
    {
        RhinoBridgeLeave(true);
        return true;
    }
    if (!RhinoBridgeCanSwitch())
        return false;

    bool loaded = false;
    const char* name = "Bridge";
    switch (interior)
    {
    case RhinoInterior::Bridge:
        loaded = LoadInterior();
        if (!loaded && !RhinoBridgeActive())
            RhinoBridgeRelease();
        break;
    case RhinoInterior::Refit:
        name = "Rhino Refit";
        loaded = refit::Load();
        if (!loaded)
            refit::Release();
        break;
    case RhinoInterior::Hauler:
        name = "Rhino Hauler";
        loaded = hauler::Load();
        if (!loaded)
            hauler::Release();
        break;
    case RhinoInterior::Meridian:
        name = "Rhino Meridian";
        loaded = meridian::LoadDeck(rhino_meridian::Cockpit);
        break;
    }
    if (!loaded)
    {
        player_ui::ShowApartmentConsole(name,"The interior assets could not be loaded.",
            {"Exit"},[](unsigned) { player_ui::CloseApartmentConsole(); });
        return true;
    }
    player_ui::CloseApartmentConsole();
    RhinoBridgeFocusLost();
    Bridge.interior = interior;
    switch (interior)
    {
    case RhinoInterior::Bridge: EnterDeck(0); break;
    case RhinoInterior::Refit: refit::Enter(); break;
    case RhinoInterior::Hauler: hauler::Enter(); break;
    case RhinoInterior::Meridian: meridian::Enter(rhino_meridian::Cockpit,atPilot); break;
    }
    Bridge.active = true;
    Bridge.shipId = GetPlayerShipId();
    ResetMouseFlightState();
    ResetPlayerBehaviorDirection();
    RequestSpaceCameraMode("bridge");
    MouseSetCursor("Arrow",true);
    return true;
}

bool RhinoBridgeToggle()
{
    return ToggleRhinoInterior(RhinoInterior::Bridge);
}

bool RhinoRefitToggle()
{
    return ToggleRhinoInterior(RhinoInterior::Refit);
}

bool RhinoHaulerToggle()
{
    return ToggleRhinoInterior(RhinoInterior::Hauler);
}

bool RhinoMeridianToggle()
{
    return ToggleRhinoInterior(RhinoInterior::Meridian);
}

bool RhinoCockpitUpdateFlightCamera(FSpaceCamera* camera,IObjRW* ship,bool enabled)
{
    const bool hadMeridian=meridian::FlightCamera!=nullptr;
    meridian::FlightCamera=nullptr;
    hauler::FlightCamera=nullptr;
    if (enabled && meridian::SelectFlightCamera(camera,ship))
        return true;
    if (hadMeridian)
        player_ui::SetWalkInteractionHint(nullptr);
    return enabled && hauler::SelectFlightCamera(camera,ship);
}

bool RhinoCockpitDrawFlight(FSpaceCamera* camera)
{
    return meridian::DrawFlight(camera) || hauler::DrawFlight(camera);
}

void RhinoBridgeLeave(bool restoreCamera)
{
    if (!Bridge.active)
    {
        if (meridian::FlightCamera)
        {
            meridian::FlightCamera=nullptr;
            player_ui::SetWalkInteractionHint(nullptr);
        }
        return;
    }
    Bridge.active = false;
    RhinoBridgeFocusLost();
    player_ui::CloseApartmentConsole();
    player_ui::SetWalkInteractionHint(nullptr);
    if (restoreCamera && IsFirstPersonCameraCurrent())
        RequestSpaceCameraMode("player");
}

void RhinoBridgeFocusLost()
{
    DropMouse();
    std::memset(Bridge.keys, 0, sizeof(Bridge.keys));
}

void RhinoBridgeRelease()
{
    RhinoBridgeLeave(false);
    if (Bridge.helmMotion != -1)
        DALib::Deform->DestroyHandle(Bridge.helm,Bridge.helmMotion);
    if (Bridge.scriptAcquired)
        GetCharacterInfoDb()->ReleaseScript(CreateID(HelmIdle));
    if (Bridge.helm)
        DALib::Deform->Destroy(Bridge.helm);
    Bridge.helm = nullptr;
    Bridge.helmMotion = -1;
    Bridge.helmRoot = -1;
    Bridge.scriptAcquired = false;
    for (auto& deck : Bridge.decks)
        ClientMeshHolderRelease(&deck);
    ClientMeshHolderRelease(&Bridge.engineeringFan);
    for (auto& part : Bridge.airlockParts)
        ClientMeshHolderRelease(&part);
    for (NativeRhinoView* view : {&Bridge.boardingHull, &Bridge.cargoDoors, &Bridge.keelHull})
    {
        ClientMeshHolderRelease(&view->mesh);
        std::fill(std::begin(view->doors), std::end(view->doors), nullptr);
    }
    ClientMeshHolderRelease(&Bridge.cargoLiftModel);
    ClientMeshHolderRelease(&Bridge.liftGateModel);
    Bridge.cargoLift = {};
    Bridge.airlock = {};
    refit::Release();
    hauler::Release();
    meridian::Release();
    Bridge.interior = RhinoInterior::Bridge;
    Bridge.fanAngle = 0.f;
    Bridge.displaySystem = 0;
    Bridge.systemName[0] = L'\0';
}

bool RhinoBridgeUpdateCamera(FSpaceCamera* camera, IObjRW* ship, float seconds)
{
    if (!RhinoBridgeActive() || ship != Player())
        return false;
    const float dt = std::fmin(seconds,.055f);
    if (UiOwnsInput())
    {
        RhinoBridgeFocusLost();
    }
    if (Bridge.looking)
        SetClientMouseCursorDrawFlag(0);
    const float forward = float(Bridge.keys[0])-float(Bridge.keys[1]);
    const float strafe = float(Bridge.keys[3])-float(Bridge.keys[2]);
    const bool running = Bridge.keys[RunKey];
    const bool airlock = Bridge.interior == RhinoInterior::Bridge && Bridge.deck == rhino_bridge::AirlockDeck;
    if (airlock)
        Bridge.airlock.Tick(dt);
    const bool cargo = Bridge.interior == RhinoInterior::Bridge && Bridge.deck == rhino_bridge::CargoDeck;
    if (cargo)
        Bridge.cargoLift.Tick(dt);
    bool moved = false;
    switch (Bridge.interior)
    {
    case RhinoInterior::Hauler:
        moved = hauler::Step(forward,strafe,dt,running);
        break;
    case RhinoInterior::Meridian:
        moved = meridian::Step(forward,strafe,dt,running);
        break;
    case RhinoInterior::Refit:
        moved = refit::Step(forward,strafe,dt,running);
        break;
    case RhinoInterior::Bridge:
        moved = rhino_bridge::Step(Bridge.pose,forward,strafe,dt,Bridge.deck,running,
                                   &Bridge.airlock,&Bridge.cargoLift);
        break;
    }
    if (cargo)
        Bridge.pose.Position[1] = rhino_bridge::CargoLiftFootprint(Bridge.pose.Position[2]) ?
                                 Bridge.cargoLift.height : 0.f;
    if (airlock)
        Bridge.pose.Position[1] = rhino_bridge::AirlockFloor(Bridge.pose.Position[2]);
    Bridge.stride += moved ? dt * (running ? 17.f : 12.f) : 0.f;
    const float height = moved ? std::sin(Bridge.stride) * (running ? .037f : .027f) : 0.f;
    Bridge.bob += (height - Bridge.bob) * std::fmin(1.f,dt*14.f);
    if (cargo)
        Bridge.fanAngle = std::fmod(Bridge.fanAngle + dt * 2.7f, 6.2831853f);
    player_ui::SetWalkInteractionHint(Interaction());

    // Match the world-space exterior camera to the independent local cabin pass.
    float local[12], frame[12], world[12];
    Bridge.pose.CameraTransform(local,0.f);
    if (Bridge.interior == RhinoInterior::Hauler)
        local[10] = rhino_hauler::Floor + rhino_hauler::EyeHeight + Bridge.bob;
    else if (Bridge.interior == RhinoInterior::Refit)
        refit::SetEye(local);
    else if (Bridge.interior == RhinoInterior::Meridian)
        meridian::SetEye(local);
    else
    {
        local[10] = Bridge.pose.Position[1] + 1.69f + Bridge.bob + rhino_bridge::DeckShipFloors[Bridge.deck];
        if (airlock)
            local[11] += rhino_bridge::AirlockShipForward;
    }
    const auto& shipFrame = ship->get_transform();
    std::memcpy(frame,&shipFrame.Rotation.E[0][0],9*sizeof(float));
    const auto& pos = ship->get_position();
    frame[9] = pos.x;
    frame[10] = pos.y;
    frame[11] = pos.z;
    rhino_bridge::ToShipFrame(frame,local,world);
    std::memcpy(camera->World,world,9*sizeof(float));
    std::memcpy(camera->WorldPos,world+9,3*sizeof(float));
    camera->bViewDirty = 1;
    if (Bridge.interior == RhinoInterior::Bridge && Bridge.deck == 0)
    {
        auto* const helmRoot = reinterpret_cast<void*>(Bridge.helmRoot);
        DALib::Anim->MixerWalk(static_cast<std::uintptr_t>(Bridge.helmRoot),dt);
        DALib::Engine->UpdateInstance(helmRoot,0,AsOpaqueDword(dt));
    }
    return true;
}

namespace
{
void DrawNativeRhino(FSpaceCamera& cabin, NativeRhinoView& view, bool airlock)
{
    auto& hull = view.mesh;
    const float orientation[]{-1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, -1.f};
    const float position[]{0.f, airlock ? -rhino_bridge::AirlockShipFloor : -rhino_bridge::BoardingShipFloor,
                           airlock ? -rhino_bridge::AirlockShipForward : 0.f};
    const float angle = airlock ? 0.f : Bridge.cargoLift.DoorAngle();
    ClientMeshHolderSetOrientation(&hull, orientation);
    ClientMeshHolderSetPosition(&hull, position);
    for (void* door : view.doors)
        if (door)
            DALib::Engine->SetJointParams(door, 0, &angle);
    ClientMeshHolderUpdate(&hull);
    ClientMeshHolderRender(&hull, &cabin, 0x100);
}

void DrawCargoLift(FSpaceCamera& cabin)
{
    const float position[]{0.f, Bridge.cargoLift.height, 0.f};
    auto& lift = Bridge.cargoLiftModel;
    ClientMeshHolderSetPosition(&lift, position);
    ClientMeshHolderUpdate(&lift);
    ClientMeshHolderRender(&lift, &cabin, 0x100);
    if (!Bridge.cargoLift.AtDeck())
    {
        auto& gate = Bridge.liftGateModel;
        const float lower[3]{};
        ClientMeshHolderSetPosition(&gate, lower);
        ClientMeshHolderUpdate(&gate);
        ClientMeshHolderRender(&gate, &cabin, 0x100);
        if (Bridge.cargoLift.height > .10f)
        {
            ClientMeshHolderSetPosition(&gate, position);
            ClientMeshHolderUpdate(&gate);
            ClientMeshHolderRender(&gate, &cabin, 0x100);
        }
    }
}

void DrawAirlockParts(FSpaceCamera& cabin)
{
    const auto& airlock = Bridge.airlock;
    const float poses[][3]{
        {0.f, 1.96f * airlock.inner, 0.f},
        {-rhino_bridge::DoorHalfWidth * airlock.outer, 0.f, 0.f},
        { rhino_bridge::DoorHalfWidth * airlock.outer, 0.f, 0.f},
        {0.f, -.71f * std::min(1.f, (1.f-airlock.ramp)*5.f),
         -rhino_bridge::RampLength * (1.f-airlock.ramp)}
    };
    for (unsigned i = 0; i < std::size(AirlockModels); ++i)
    {
        const bool outerLeaf = i == 1 || i == 2;
        if ((i == 0 && airlock.inner == 1.f) || (i == 3 && airlock.ramp == 0.f) ||
            (outerLeaf && airlock.outer == 1.f))
            continue;
        auto& part = Bridge.airlockParts[i];
        if (outerLeaf)
        {
            // Each leaf telescopes toward its fixed jamb so it fits the tapered keel.
            const float remaining = 1.f - airlock.outer;
            const float orientation[]{remaining, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f};
            ClientMeshHolderSetOrientation(&part, orientation);
        }
        ClientMeshHolderSetPosition(&part, poses[i]);
        ClientMeshHolderUpdate(&part);
        ClientMeshHolderRender(&part, &cabin, 0x100);
    }
}
}

void RhinoBridgeDraw(FSpaceCamera* external)
{
    FSpaceCamera cabin;
    SpaceCameraConstruct(&cabin);
    SpaceCameraSetViewport(&cabin,external->GetViewport());
    // Copy the stored 4:3 base angle so the same Hor+ formula is applied to both cameras.
    SpaceCameraSetHalfFovX(&cabin,external->HalfFovXDeg);
    const bool alternate = Bridge.interior != RhinoInterior::Bridge;
    SpaceCameraSetNearFar(&cabin,alternate ? .025f : .075f,
                         alternate || Bridge.deck == rhino_bridge::AirlockDeck ? 65.f : 36.f);
    float local[12];
    Bridge.pose.CameraTransform(local,0.f);
    if (Bridge.interior == RhinoInterior::Hauler)
        local[10] = rhino_hauler::Floor + rhino_hauler::EyeHeight + Bridge.bob;
    else if (Bridge.interior == RhinoInterior::Refit)
        refit::SetEye(local);
    else if (Bridge.interior == RhinoInterior::Meridian)
        meridian::SetEye(local);
    else
        local[10] = Bridge.pose.Position[1] + 1.69f + Bridge.bob;
    std::memcpy(cabin.World,local,9*sizeof(float));
    std::memcpy(cabin.WorldPos,local+9,3*sizeof(float));
    cabin.bViewDirty = 1;
    unsigned char oldAmbient[3];
    EngineLightGetAmbientRgbBytes(oldAmbient);
    EngineLightClearRegisteredList();
    const unsigned char ambient[]{218,226,230};
    EngineLightSetAmbientRgbBytes(ambient);
    Win3DApplyCamera(&cabin);
    DALib::Pipeline->SetDepthRange(.75f,1.f);
    if (alternate)
    {
        if (Bridge.interior == RhinoInterior::Hauler)
            hauler::Draw(cabin);
        else if (Bridge.interior == RhinoInterior::Meridian)
            meridian::Draw(cabin);
        else
            refit::Draw(cabin);
        DALib::Pipeline->SetDepthRange(0.f,.75f);
        EngineLightSetAmbientRgbBytes(oldAmbient);
        Win3DApplyCamera(external);
        return;
    }
    const bool airlock = Bridge.deck == rhino_bridge::AirlockDeck;
    if (airlock && Bridge.pose.Position[2] > rhino_bridge::InnerDoorZ)
        DrawNativeRhino(cabin, Bridge.keelHull, true);
    if (Bridge.deck == rhino_bridge::CargoDeck)
    {
        const bool roof = rhino_bridge::ViewFromCargoRoof(Bridge.pose.Position[2], Bridge.cargoLift.height);
        DrawNativeRhino(cabin, roof ? Bridge.boardingHull : Bridge.cargoDoors, false);
    }
    ClientMeshHolderRender(&Bridge.decks[Bridge.deck],&cabin,0x100);
    if (airlock)
        DrawAirlockParts(cabin);
    if (Bridge.deck == rhino_bridge::CargoDeck)
    {
        DrawCargoLift(cabin);
        if (ClientMeshHolderHasInstance(&Bridge.engineeringFan))
        {
            const float s = std::sin(Bridge.fanAngle), c = std::cos(Bridge.fanAngle);
            const float rotation[]{1.f,0.f,0.f, 0.f,c,-s, 0.f,s,c};
            ClientMeshHolderSetOrientation(&Bridge.engineeringFan, rotation);
            ClientMeshHolderSetPosition(&Bridge.engineeringFan, rhino_bridge::EngineeringFanPosition);
            ClientMeshHolderUpdate(&Bridge.engineeringFan);
            ClientMeshHolderRender(&Bridge.engineeringFan, &cabin, 0x100);
        }
    }
    if (Bridge.deck == 0)
    {
        int drawnLod = 0;
        // Draw LOD 0 for the body, head and both hands.
        int lods[]{0,0,0,0};
        DALib::Deform->SetLod(Bridge.helm,0.f,lods);
        DALib::Deform->Draw(Bridge.helm,&cabin,lods,nullptr,&drawnLod,0);
        Win3DApplyCamera(&cabin);
        DrawInstruments();
    }
    DALib::Pipeline->SetDepthRange(0.f,.75f);
    EngineLightSetAmbientRgbBytes(oldAmbient);
    Win3DApplyCamera(external);
}

bool RhinoBridgeKey(unsigned message, unsigned key, unsigned flags)
{
    if (message != WM_KEYDOWN && message != WM_KEYUP)
        return false;
    const bool down = message == WM_KEYDOWN;
    if (!RhinoBridgeActive())
    {
        if (!down || key!='E' || (flags & (1u<<30)) || UiOwnsInput() ||
            !meridian::FlightReady(GetActiveSpaceCamera()))
            return false;
        return ToggleRhinoInterior(RhinoInterior::Meridian,true);
    }
    for (unsigned i=0; i!=sizeof(MovementKeys)/sizeof(MovementKeys[0]); ++i)
    {
        if (key != MovementKeys[i])
            continue;
        const bool inputAvailable = !UiOwnsInput();
        Bridge.keys[i] = down && inputAvailable;
        return inputAvailable;
    }
    if (UiOwnsInput())
        return false;
    if (key == 'E')
    {
        const char* interaction = Interaction();
        if (down && (flags & (1u<<30)) == 0 && interaction)
        {
            RhinoBridgeFocusLost();
            if (Bridge.interior == RhinoInterior::Hauler)
            {
                RhinoBridgeLeave(false);
                RequestSpaceCameraMode("first_person");
            }
            else if (Bridge.interior == RhinoInterior::Refit)
                refit::Use();
            else if (Bridge.interior == RhinoInterior::Meridian)
                meridian::Use();
            else if (std::strcmp(interaction, "Deck Access") == 0 || std::strcmp(interaction, "Turbolift") == 0)
                ShowDecks();
            else if (Bridge.deck == rhino_bridge::CargoDeck)
                Bridge.cargoLift.Use(rhino_bridge::CargoControlAt(Bridge.pose.Position[0],
                                                                 Bridge.pose.Position[2]));
            else if (Bridge.deck == rhino_bridge::AirlockDeck)
                ShowAirlockControl();
            else
                ShowHelm();
        }
        return true;
    }
    if (key == VK_ESCAPE && down)
    {
        RhinoBridgeLeave(true);
        return true;
    }
    // Function keys, including F6, stay in the normal NeuroNet key map.
    return key == VK_SPACE || key == VK_TAB || key == 'X' ||
           (key >= VK_LEFT && key <= VK_DOWN);
}

bool RhinoBridgeMouseFrame(bool read, int dx, int dy, int x, int y)
{
    if (!RhinoBridgeActive() || !read || UiOwnsInput() || (GetClientMouseButtons() & 2u) == 0)
    {
        DropMouse();
        return false;
    }
    if (!Bridge.looking)
    {
        Bridge.looking = true;
        SetClientMouseCursorDrawFlag(0);
        return true;
    }
    const float pitch = Bridge.pose.Pitch + static_cast<float>(dy) * .004f;
    Bridge.pose.Look(static_cast<float>(dx),static_cast<float>(dy),true);
    Bridge.pose.Pitch = std::clamp(pitch, -1.47f, 1.1f);
    RestoreClientSoftwareCursor(x,y);
    return true;
}

bool RhinoBridgeConsumeMouse(FMouseEvent const& event)
{
    return RhinoBridgeActive() && !UiOwnsInput() &&
           (Bridge.looking || (event.Record.Key != 0 && event.ButtonIndex == 1));
}
#endif

