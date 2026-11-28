#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "rhino_course.h"

#ifdef FREELANCER_WALK_MODE
#include "rhino_bridge.h"
#include "character_select_equip.h"
#include "client_gameobj.h"
#include "client_objdb.h"
#include "common_archetype.h"
#include "common_behavior.h"
#include "common_cobject.h"
#include "common_id.h"
#include "common_universe.h"
#include "hud_command_dispatch.h"
#include "hud_maneuvers.h"
#include "ids_strings.h"
#include "player_behavior.h"
#include "player_spawn.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <windows.h>

namespace
{
constexpr unsigned Planet = 0x2, DockingRing = 0x20, Jumpgate = 0x40;
constexpr unsigned LaneRing = 0x80, Station = 0x100, Airlock = 0x400, Jumphole = 0x800;
constexpr unsigned Connection = Jumpgate | Jumphole | Airlock;
// Static universe IDs use 10 in their high two bits and dynamic IDs use 00.
constexpr unsigned PrivateRoute = 0xc0000000u;
constexpr int GoTo = 2, Dock = 7;

struct Waypoint
{
    Vector position;
    unsigned object;
    unsigned system;
};
static_assert(sizeof(Waypoint) == 20);

enum class Phase { Idle, Planning, Ready, Flying, Docking, EnteringLane, InLane, Jumping };
struct
{
    RhinoDestination destination;
    std::vector<Waypoint> points;
    std::size_t index = 0;
    unsigned ship = 0;
    unsigned system = 0;
    unsigned request = 0;
    unsigned laneExit = 0;
    float elapsed = 0;
    float sinceProgress = 0;
    float bestDistance = 0;
    bool dock = false;
    Phase phase = Phase::Idle;
    const char* status = "";
} Course;
RhinoDestination MapDestination;
unsigned RequestNumber = 0;

unsigned SolarType(Universe::FSystemObject const& object)
{
    auto* const arch = Archetype::GetSolar(object.ArchetypeId);
    return arch ? arch->ObjectType : 0;
}

bool IsDiscovered(unsigned id, unsigned char visit)
{
    unsigned char flags = 0;
    GetPlayerVisitFlagsRetail(id, &flags, 0, 0);
    return ((flags | visit) & 1u) != 0;
}

std::string Name(unsigned ids, const char* fallback)
{
    wchar_t wide[192]{};
    if (!ids || !GetIdsStringWWithRawFallback(ids, wide, 192) || !wide[0])
        return fallback;
    char utf8[768]{};
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8, sizeof(utf8), nullptr, nullptr);
    return utf8[0] ? utf8 : fallback;
}

bool GetSolar(unsigned system, unsigned id, Universe::FSystemObject& result)
{
    auto* const sys = Universe::get_system(system);
    if (!sys || !id)
        return false;
    const int count = sys->GetObjectCount();
    for (int i = 0; i < count; ++i)
        if (sys->GetSystemObject(i, &result) && CreateID(result.Nickname.Data) == id)
            return true;
    return false;
}

RhinoDestination Destination(Universe::FSystemObject const& entry, unsigned system)
{
    RhinoDestination result{Name(entry.IdsName, entry.Nickname.Data), entry.Pos,
                            system, CreateID(entry.Nickname.Data)};
    if (!(SolarType(entry) & Planet) || !entry.BaseId)
        return result;
    auto* const sys = Universe::get_system(system);
    Universe::FSystemObject port{};
    const int count = sys->GetObjectCount();
    for (int i = 0; i < count; ++i)
    {
        if (sys->GetSystemObject(i, &port) && port.DockWith == entry.BaseId &&
            (SolarType(port) & DockingRing))
        {
            result.object = CreateID(port.Nickname.Data);
            result.position = port.Pos;
            break;
        }
    }
    return result;
}

bool InSameLane(unsigned system, unsigned entrance, unsigned exit)
{
    Universe::FSystemObject ring{};
    if (entrance == exit || !GetSolar(system, entrance, ring) || !(SolarType(ring) & LaneRing))
        return false;
    const unsigned next = ring.NextRing.Data[0] ? CreateID(ring.NextRing.Data) : 0;
    const unsigned previous = ring.PrevRing.Data[0] ? CreateID(ring.PrevRing.Data) : 0;
    for (unsigned id : {next, previous})
    {
        const bool forwards = id == next;
        for (unsigned steps = 0; id && steps < 100; ++steps)
        {
            if (id == exit)
                return true;
            if (!GetSolar(system, id, ring))
                break;
            const char* link = forwards ? ring.NextRing.Data : ring.PrevRing.Data;
            id = *link ? CreateID(link) : 0;
        }
    }
    return false;
}

void Finish(const char* status)
{
    Course = {};
    Course.status = status;
}

void Enter(Phase phase)
{
    Course.phase = phase;
    Course.elapsed = 0;
    Course.sinceProgress = 0;
    Course.bestDistance = INFINITY;
}

bool SelectTarget(CShip* ship, unsigned id)
{
    FSpaceCommand command{};
    command.Id = 0x1c;
    command.ObjectId = id;
    command.SubObjectId = SUBOBJ_ID_NONE;
    command.Byte26 = 1;
    SpaceSendCommand(&command);
    auto* const target = ship->get_target();
    return target && target->get_id() == id;
}

void Request(IObjRW* player)
{
    Course.system = GetPlayerStarSystemIdRetail();
    Course.request = PrivateRoute | (++RequestNumber & 0x3fffffffu);
    Course.points.clear();
    Course.index = 0;
    Enter(Phase::Planning);
    Course.status = "Plotting course.";
    RequestBestPathRetail(player->get_position(), Course.destination.position,
                          Course.destination.object, Course.destination.system, Course.request);
}

float Distance(Vector const& a, Vector const& b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x*x + y*y + z*z);
}

float ArrivalRange(IObjRW* target, unsigned type)
{
    if (!target)
        return 170;
    if (type == LaneRing)
        return 820;
    float radius = 0;
    Vector center{};
    target->get_physical_radius(radius, center);
    const float factor = (type & 0x30000u) ? 5.f : (type & 0x140000u) ? 2.f :
                         (type & 0xfu) ? .5f : 1.f;
    return std::max(100.f, factor * radius) + 70;
}

void Advance(std::size_t count = 1)
{
    Course.index += count;
    Enter(Phase::Ready);
}
}

std::vector<RhinoDestination> RhinoCourseDestinations(RhinoDestinationKind kind)
{
    if (kind == RhinoDestinationKind::Route)
    {
        const int count = GetPlayerWaypointCountRetail();
        auto const* const tail = GetPlayerWaypointRetail(count - 1);
        if (!tail)
            return {};
        // A long native route can be truncated in the waypoint array. Keep F6's actual endpoint.
        const bool knownMapRoute = MapDestination.system && (count >= 99 ||
            (tail->SystemId == MapDestination.system && tail->ObjectId == MapDestination.object &&
             Distance(tail->Pos, MapDestination.position) < 5));
        RhinoDestination dest = knownMapRoute ? MapDestination :
            RhinoDestination{"Map waypoint", tail->Pos, tail->SystemId, tail->ObjectId};
        const auto* const sys = Universe::get_system(dest.system);
        if (!sys || !IsDiscovered(dest.system, sys->GetVisit()))
            return {};
        Universe::FSystemObject entry{};
        if (dest.object)
        {
            if (!GetSolar(dest.system, dest.object, entry) || !IsDiscovered(dest.object, entry.Visit))
                return {};
            dest = Destination(entry, dest.system);
        }
        if (dest.system != GetPlayerStarSystemIdRetail())
            dest.name += " - " + Name(sys->GetStridName(), sys->GetNickname());
        return {std::move(dest)};
    }

    const unsigned system = GetPlayerStarSystemIdRetail();
    auto* const sys = Universe::get_system(system);
    std::vector<RhinoDestination> destinations;
    if (!sys)
        return destinations;
    const int count = sys->GetObjectCount();
    for (int i = 0; i < count; ++i)
    {
        Universe::FSystemObject entry{};
        if (!sys->GetSystemObject(i, &entry) || !entry.IdsName)
            continue;
        const unsigned type = SolarType(entry);
        const bool matches =
            (kind == RhinoDestinationKind::Planet && (type & Planet)) ||
            (kind == RhinoDestinationKind::Station && ((type & Station) ||
                (entry.DockWith && !(type & (Planet | DockingRing | LaneRing | Connection))))) ||
            (kind == RhinoDestinationKind::Jumpgate && (type & Jumpgate)) ||
            (kind == RhinoDestinationKind::Jumphole && (type & Jumphole));
        if (matches && IsDiscovered(CreateID(entry.Nickname.Data), entry.Visit))
            destinations.push_back(Destination(entry, system));
    }
    std::sort(destinations.begin(), destinations.end(), [](auto const& left, auto const& right) {
        return left.name < right.name;
    });
    return destinations;
}

void RhinoRememberMapDestination(Vector const& position, unsigned system, unsigned object)
{
    MapDestination = {"Map waypoint", position, system, object};
}

void RhinoCourseStart(RhinoDestination const& destination, bool dock)
{
    auto* const player = static_cast<IObjRW*>(GetPlayerObjRW());
    if (!player || !RhinoBridgeAssigned())
        return;
    Course = {};
    Course.destination = destination;
    Course.dock = dock;
    Course.ship = GetPlayerShipId();
    Request(player);
}

void RhinoCourseCancel()
{
    if (Course.phase != Phase::Idle)
        Finish("Course cancelled.");
}

void RhinoCourseReset()
{
    Course = {};
    MapDestination = {};
}

const char* RhinoCourseStatus() { return Course.status; }

bool RhinoCourseReceive(unsigned char const* data, unsigned size)
{
    unsigned cookie = 0;
    if (!data || size < sizeof(cookie))
        return false;
    std::memcpy(&cookie, data, sizeof(cookie));
    if ((cookie & PrivateRoute) != PrivateRoute)
        return false;
    if (Course.phase != Phase::Planning || cookie != Course.request)
        return true;
    int count = 0;
    if (size >= 12)
        std::memcpy(&count, data + 4, sizeof(count));
    if (size < 12 || count < 0 || unsigned(count) > (size - 12) / sizeof(Waypoint) ||
        (data[8] && Course.system != Course.destination.system))
    {
        Finish("No route available.");
        return true;
    }
    Course.points.resize(count);
    if (count)
        std::memcpy(Course.points.data(), data + 12, count * sizeof(Waypoint));

    const Waypoint destination{Course.destination.position, Course.destination.object, Course.destination.system};
    if (!Course.points.empty() && Course.points.back().system == destination.system &&
        Distance(Course.points.back().position, destination.position) < 5)
        Course.points.back() = destination;
    else if (Course.system == destination.system ||
             (!Course.points.empty() && Course.points.back().system == destination.system))
        Course.points.push_back(destination);
    if (Course.points.empty())
        Finish("No route available.");
    else
        Enter(Phase::Ready);
    return true;
}

void RhinoCourseUpdate(float seconds)
{
    if (Course.phase == Phase::Idle)
        return;
    auto* const player = static_cast<IObjRW*>(GetPlayerObjRW());
    auto* const ship = static_cast<CShip*>(GetPlayerShipObject());
    if (!player || !ship || Course.ship != GetPlayerShipId())
        return Finish("Course ended.");
    auto* const hud = GetHudManeuvers();
    auto* const behavior = ship->get_behavior_interface();
    if (!hud || !behavior)
        return Finish("Autopilot unavailable.");
    const unsigned system = GetPlayerStarSystemIdRetail();
    Course.elapsed += seconds;
    if (Course.phase == Phase::Planning)
    {
        if (Course.elapsed > 12)
            Finish("Route planner did not respond.");
        return;
    }
    // The player ship survives a system switch. Wait until its native jump action completes.
    const auto* const clientShip = static_cast<FClientShipGameobj*>(player);
    if (system != Course.system)
    {
        if (Course.phase == Phase::Jumping && Course.dock && Course.system == Course.destination.system &&
            Course.index + 1 == Course.points.size())
            return Finish("Jump destination reached.");
        Course.system = system;
        while (Course.index < Course.points.size() && Course.points[Course.index].system != system)
            ++Course.index;
        Enter(Phase::Ready);
    }
    if (ship->is_using_tradelane())
    {
        if (Course.phase == Phase::EnteringLane)
            Enter(Phase::InLane);
        return;
    }
    if (clientShip->Field_0x158 != 0 || ship->is_control_excluded(4))
        return;
    if (Course.phase == Phase::InLane)
    {
        const auto& exit = Course.points[Course.index + 1];
        if (Distance(player->get_position(), exit.position) > 4500)
            return Request(player);
        Advance(2);
        return;
    }
    if (Course.index >= Course.points.size() || Course.points[Course.index].system != system)
    {
        if (Course.index >= Course.points.size() && system == Course.destination.system)
            Finish("Destination reached.");
        else
            Request(player);
        return;
    }

    const Waypoint& point = Course.points[Course.index];
    auto* const object = point.object ? ClientObjDb_FindObject(point.object, 0) : nullptr;
    const bool last = Course.index + 1 == Course.points.size();
    const bool final = last && point.system == Course.destination.system;
    if (point.object && !object)
    {
        if (Course.elapsed > 8)
            Finish("Waypoint contact unavailable.");
        return;
    }
    unsigned type = 0;
    if (object)
        object->get_type(type);
    const float distance = Distance(player->get_position(), object ? object->get_position() : point.position);
    const float arrival = ArrivalRange(object, type);
    if (Course.phase != Phase::Ready)
    {
        if (Course.phase == Phase::Flying && distance <= arrival)
            return Advance();
        const int expected = Course.phase == Phase::Flying ? GoTo : Dock;
        if (Course.elapsed > 1.5f && behavior->CurrentBehaviorIndex != expected)
            return Finish("Autopilot disengaged.");
        if (distance + 20 < Course.bestDistance)
        {
            Course.bestDistance = distance;
            Course.sinceProgress = 0;
        }
        else if ((Course.sinceProgress += seconds) > (expected == Dock ? 120.f : 75.f))
        {
            hud->RequestManeuver(-1, false);
            Finish("Course held. Check the next waypoint.");
        }
        return;
    }

    const bool lane = (type & LaneRing) && !last && Course.points[Course.index + 1].system == system &&
        InSameLane(system, point.object, Course.points[Course.index + 1].object);
    const bool dock = object && (lane || (!final && (type & Connection)) ||
        (final && Course.dock && (object->has_dock_hardpoints() || (type & Connection))));
    if (!dock && distance <= arrival)
        return Advance();
    if (object && !SelectTarget(ship, point.object))
        return Finish("Could not select the next contact.");

    bool accepted = false;
    if (lane)
    {
        Course.laneExit = Course.points[Course.index + 1].object;
        accepted = behavior->external_player_evaluate(Dock) != EvalSkip &&
            hud->RequestManeuver(Dock, false, Course.laneExit);
    }
    else if (object)
    {
        accepted = behavior->external_player_evaluate(dock ? Dock : GoTo) != EvalSkip &&
            hud->RequestManeuver(dock ? Dock : GoTo, false);
    }
    else
    {
        IDirectiveInfo info{};
        info.Kind = 1;
        info.BehaviorId = GoTo;
        pub::AI::DirectiveGotoOp order;
        order.Field_0C = 1;
        order.Field_58 = 0;
        order.Field_50 = 105;
        order.Destination = point.position;
        accepted = behavior->set_current_directive(info, &order);
    }
    if (!accepted)
        return Finish(dock ? "Docking refused at the next waypoint." : "Autopilot could not engage.");
    Enter(lane ? Phase::EnteringLane : !dock ? Phase::Flying :
          (type & Connection) ? Phase::Jumping : Phase::Docking);
    Course.status = lane ? "Entering trade lane." : dock ? "Docking approach." : "Following course.";
}
#endif
