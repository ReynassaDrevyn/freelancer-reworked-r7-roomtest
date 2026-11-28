#pragma once

#include "base_walk_collision.h"
#include "newark_tournament_room.h"

#include <array>
#include <limits>
#include <random>

namespace tournament
{
constexpr int Capacity = 12;
// Keep the stock Manhattan backdrop and leave eight native prop slots for scene use.
constexpr unsigned ShotSlotsPerWeapon = 9;
constexpr unsigned ShotSlots = ShotSlotsPerWeapon*2;
constexpr int EnemyStart = 6;
constexpr int FactionCount = 4;
constexpr int RandomFaction = FactionCount;
inline constexpr const char* Factions[] = {"Liberty", "Bretonia", "Kusari", "Rheinland", "Full random pool"};

struct Arena
{
    const char* Room;
    const char* Name;
    FWalkPoint Center;
    float HalfX, HalfZ;
    const char* Base;
    float Rise;
};

struct CostumeParts
{
    const char *Head, *Body, *Left, *Right, *Accessory;
};

#include "tournament_content.h"

struct Setup
{
    unsigned Map = 0;
    bool Teams = false;
    int Players = 8;
    int TeamSize = 4;
    int Frags = 15;
    int Own = 0;
    int Enemy = 3;
    int Pool = RandomFaction;
};

struct Weapon
{
    const char* Name;
    const char* Sound;
    int Damage;
    float Interval, Range, BoltSpeed;
    int Cells;
    float ReloadTime;
};

inline constexpr Weapon Weapons[] = {
    {"Patrol Pulse", "fire_pulse2", 22, .21f, 48.f, 116.f, 14, .95f},
    {"Foundry Arc", "rtc_fire_plasma3", 52, .54f, 35.f, 86.f, 6, 1.25f},
};

inline float Dot(FWalkPoint a, FWalkPoint b) { return a.X*b.X+a.Y*b.Y+a.Z*b.Z; }
inline float Length(FWalkPoint a) { return std::sqrt(Dot(a,a)); }
inline FWalkPoint Unit(FWalkPoint a)
{
    const float length = Length(a);
    return length > .0001f ? a*(1.f/length) : FWalkPoint{0.f,0.f,1.f};
}
inline float DistanceSquared(FWalkPoint a, FWalkPoint b)
{
    const auto delta = a-b;
    return Dot(delta,delta);
}
inline FWalkPoint Chest(FWalkPoint feet) { return feet+FWalkPoint{0.f,1.1f,0.f}; }

struct Navigation
{
    struct Node
    {
        FWalkPoint Position;
        std::array<int,4> Edges{{-1,-1,-1,-1}};
        bool Connected = false;
    };
    std::vector<Node> Nodes;

    static bool Reach(const FWalkRoomCollision& world, FWalkPoint from, FWalkPoint to)
    {
        return DistanceSquared(world.Move(from,to.X-from.X,to.Z-from.Z),to) < .009f;
    }

    void Build(const Arena& arena, const FWalkRoomCollision& world)
    {
        Nodes.clear();
        constexpr float spacing = 2.3f;
        const int cols = static_cast<int>((2*arena.HalfX-2)/spacing)+1;
        const int rows = static_cast<int>((2*arena.HalfZ-2)/spacing)+1;
        std::vector<int> grid(cols*rows,-1);
        for (int z=0; z<rows; ++z)
            for (int x=0; x<cols; ++x)
            {
                auto feet = arena.Center + FWalkPoint{(x-(cols-1)*.5f)*spacing,0.f,(z-(rows-1)*.5f)*spacing};
                if (world.ArenaSurface(feet,arena.Rise))
                {
                    grid[z*cols+x] = static_cast<int>(Nodes.size());
                    Nodes.push_back({feet});
                }
            }
        for (int z=0; z<rows; ++z)
            for (int x=0; x<cols; ++x)
            {
                const int index = grid[z*cols+x];
                if (index < 0)
                    continue;
                auto& node = Nodes[index];
                const int candidates[] = {
                    x>0 ? grid[z*cols+x-1] : -1, x+1<cols ? grid[z*cols+x+1] : -1,
                    z>0 ? grid[(z-1)*cols+x] : -1, z+1<rows ? grid[(z+1)*cols+x] : -1};
                for (unsigned i=0; i<node.Edges.size(); ++i)
                {
                    const int next = candidates[i];
                    if (next >= 0 && Reach(world,node.Position,Nodes[next].Position))
                        node.Edges[i] = next;
                }
            }

        // Isolated roof and equipment tops can look like floors from above. Admit
        // only the connected walking network built through the capsule controller.
        std::vector<bool> seen(Nodes.size(),false);
        std::vector<int> largest;
        for (int node=0; node<static_cast<int>(Nodes.size()); ++node)
        {
            if (seen[node])
                continue;
            std::vector<int> island{node};
            seen[node] = true;
            for (size_t at=0; at<island.size(); ++at)
                for (const int next : Nodes[island[at]].Edges)
                    if (next>=0 && !seen[next])
                    {
                        seen[next] = true;
                        island.push_back(next);
                    }
            if (island.size()>largest.size())
                largest = std::move(island);
        }
        for (const int node : largest)
            Nodes[node].Connected = true;
    }

    int Nearest(FWalkPoint point, const FWalkRoomCollision& world) const
    {
        float best = 36.f;
        int found = -1;
        for (size_t idx=0; idx<Nodes.size(); ++idx)
        {
            const auto target = Nodes[idx].Position;
            const float distance = DistanceSquared(target,point);
            if (Nodes[idx].Connected && distance<best && Reach(world,point,target))
            {
                best = distance;
                found = static_cast<int>(idx);
            }
        }
        return found;
    }

    std::vector<int> Route(int start, int goal) const
    {
        if (start < 0 || goal < 0 || start == goal)
            return {};
        std::vector<int> cameFrom(Nodes.size(),-1);
        std::vector<int> queue{start};
        cameFrom[start] = start;
        for (size_t i=0; i<queue.size() && cameFrom[goal]<0; ++i)
            for (const int next : Nodes[queue[i]].Edges)
                if (next >= 0 && Nodes[next].Connected && cameFrom[next] < 0)
                {
                    cameFrom[next] = queue[i];
                    queue.push_back(next);
                }
        if (cameFrom[goal] < 0)
            return {};
        std::vector<int> route;
        for (int node=goal; node!=start; node=cameFrom[node])
            route.push_back(node);
        route.push_back(start);
        std::reverse(route.begin(),route.end());
        return route;
    }
};

struct Actor
{
    bool Enabled = false;
    int Health = 0, Frags = 0, Deaths = 0;
    int Faction = 0, Model = 0;
    unsigned Gun = 0;
    FWalkPoint Feet{};
    float Yaw = 0.f, Pitch = 0.f, Speed = 0.f;
    float Cooldown = 0.f, RespawnIn = 0.f, Shield = 0.f;
    float ThinkIn = 0.f, Strafe = 1.f, SightTime = 0.f;
    float ReloadLeft = 0.f, Recoil = 0.f;
    std::array<int,2> Cells{};
    int Target = -1, ReloadGun = -1, Fragger = -1;
    std::vector<int> Path;
    bool Alive() const { return Enabled && Health > 0; }
};

struct Shot
{
    FWalkPoint From{}, To{};
    unsigned Gun = 0;
    float Age = -1.f;
    bool Impact = false;
    int Shooter = -1;
    bool SoundPlayed = false, Hit = false, Frag = false;
};

struct Match
{
    Setup Rules;
    Navigation Nav;
    std::array<Actor,Capacity> Actors;
    std::array<Shot,ShotSlots> Shots;
    std::array<unsigned,2> NextShot{};
    std::array<unsigned,Capacity> ShotSerial{};
    std::array<int,2> TeamFrags{};
    std::mt19937 Random;
    int Winner = -1;
    int LastScorer = -1, LastDown = -1;
    float Feed = 0.f, HitMarker = 0.f, Hurt = 0.f, Countdown = 2.5f;
    int HurtFrom = -1;
    bool FragMarker = false;

    static int Team(int actor) { return actor>=EnemyStart ? 1 : 0; }
    bool Hostile(int a, int b) const { return a!=b && (!Rules.Teams || Team(a)!=Team(b)); }
    float Noise(float radius) { return std::uniform_real_distribution<float>(-radius,radius)(Random); }

    void Start(Setup setup, const FWalkRoomCollision& world, unsigned seed)
    {
        *this = Match{};
        Rules = setup;
        Random.seed(seed);
        Nav.Build(Arenas[Rules.Map],world);
        std::vector<std::pair<int,int>> choices;
        std::array<std::vector<int>,FactionCount> rosters;
        for (int f=0; f<FactionCount; ++f)
        {
            for (int model=0; model<static_cast<int>(Rosters[f].size()); ++model)
            {
                rosters[f].push_back(model);
                choices.emplace_back(f,model);
            }
            std::shuffle(rosters[f].begin(),rosters[f].end(),Random);
        }
        std::shuffle(choices.begin(),choices.end(),Random);
        for (int i=0; i<Capacity; ++i)
        {
            auto& actor = Actors[i];
            const int side = Team(i);
            const int position = i%EnemyStart;
            actor.Enabled = Rules.Teams ? position<Rules.TeamSize : i<Rules.Players;
            if (!actor.Enabled)
                continue;
            actor.Gun = i%2;
            actor.Faction = Rules.Teams ? (side==0 ? Rules.Own : Rules.Enemy) : Rules.Pool;
            if (Rules.Teams && Rules.Own == Rules.Enemy)
                actor.Model = rosters[actor.Faction][i%rosters[actor.Faction].size()];
            else if (actor.Faction == RandomFaction)
            {
                actor.Faction = choices[i].first;
                actor.Model = choices[i].second;
            }
            else
                actor.Model = rosters[actor.Faction][(Rules.Teams ? position : i)%rosters[actor.Faction].size()];
            Spawn(i,world,true);
        }
    }

    bool Spawn(int i, const FWalkRoomCollision& world, bool initial = false)
    {
        auto& actor = Actors[i];
        const auto& arena = Arenas[Rules.Map];
        float best = -10000.f;
        FWalkPoint spawn{};
        for (int side=0; side<2; ++side)
        {
            if (Rules.Teams && side!=Team(i))
                continue;
            for (int slot=0; slot<9; ++slot)
            {
                const float x = (side==0 ? -1.f : 1.f)*(arena.HalfX-3.6f-(slot%3)*4.f);
                const float z = (slot/3-1)*arena.HalfZ*.65f + (slot%3-1)*1.55f;
                auto p = arena.Center+FWalkPoint{x,0.f,z};
                if (!world.ArenaSurface(p,arena.Rise) || Nav.Nearest(p,world)<0)
                    continue;
                float distance = 1800.f, exposure = 0.f;
                bool open = true;
                for (int j=0; j<Capacity; ++j)
                {
                    if (j==i || !Actors[j].Alive())
                        continue;
                    const float gap = DistanceSquared(p,Actors[j].Feet);
                    open &= gap > 1.44f;
                    if (!Hostile(i,j))
                        continue;
                    distance = (std::min)(distance,gap);
                    if (!initial && gap<625.f)
                    {
                        const auto offset = Chest(Actors[j].Feet)-Chest(p);
                        const float length = Length(offset);
                        if (world.RayDistance(Chest(p),Unit(offset),length)>=length-.02f)
                            exposure += 16.f+(25.f-length)*3.4f;
                    }
                }
                // Shelter near a lane matters more than an exposed point a few units farther away.
                const float score = (std::min)(distance,400.f)-exposure+Noise(5.f);
                if (open && score > best)
                {
                    best = score;
                    spawn = p;
                }
            }
        }
        if (best == -10000.f)
        {
            actor.RespawnIn = .22f;
            return false;
        }
        actor.Feet = spawn;
        actor.Yaw = std::atan2(arena.Center.X-spawn.X,arena.Center.Z-spawn.Z);
        actor.Pitch = 0.f;
        actor.Speed = 0.f;
        actor.Health = 100;
        actor.Cooldown = initial ? .25f+std::abs(Noise(.65f)) : .45f;
        actor.RespawnIn = 0.f;
        actor.Shield = initial ? .4f : i==0 ? 2.f : 1.3f;
        actor.ThinkIn = 0.f;
        actor.SightTime = 0.f;
        actor.Recoil = 0.f;
        actor.ReloadGun = -1;
        actor.ReloadLeft = 0.f;
        actor.Cells = {Weapons[0].Cells,Weapons[1].Cells};
        actor.Fragger = -1;
        actor.Target = -1;
        actor.Path.clear();
        return true;
    }

    // Return the distance along the ray to the upright arena avatar.
    static float HitAvatar(FWalkPoint origin, FWalkPoint aim, FWalkPoint feet, float limit)
    {
        const float dx = origin.X-feet.X, dz = origin.Z-feet.Z;
        const float a = aim.X*aim.X+aim.Z*aim.Z;
        const float b = dx*aim.X+dz*aim.Z;
        const float c = dx*dx+dz*dz-.33f*.33f;
        const float disc = b*b-a*c;
        if (disc < 0.f || (a < .00001f && c > 0.f))
            return limit;
        float entry = a > .00001f ? (-b-std::sqrt(disc))/a : 0.f;
        float exit = a > .00001f ? (-b+std::sqrt(disc))/a : limit;
        const float height = origin.Y-feet.Y;
        if (std::abs(aim.Y) < .00001f)
        {
            if (height<.06f || height>1.78f)
                return limit;
        }
        else
        {
            const float low = (.06f-height)/aim.Y, high = (1.78f-height)/aim.Y;
            entry = (std::max)(entry,(std::min)(low,high));
            exit = (std::min)(exit,(std::max)(low,high));
        }
        entry = (std::max)(entry,.015f);
        return entry<=exit && entry<limit ? entry : limit;
    }

    void Score(int shooter, int target)
    {
        auto& attacker = Actors[shooter];
        auto& defeated = Actors[target];
        defeated.Health = 0;
        defeated.RespawnIn = 2.f;
        defeated.Fragger = shooter;
        ++defeated.Deaths;
        ++attacker.Frags;
        const int frags = Rules.Teams ? ++TeamFrags[Team(shooter)] : attacker.Frags;
        if (frags >= Rules.Frags)
            Winner = Rules.Teams ? Team(shooter) : shooter;
        LastScorer = shooter;
        LastDown = target;
        Feed = 3.f;
    }

    static bool Reload(Actor& actor)
    {
        const auto& gun = Weapons[actor.Gun];
        if (!actor.Alive() || actor.ReloadGun>=0 || actor.Cells[actor.Gun]==gun.Cells)
            return false;
        actor.ReloadGun = static_cast<int>(actor.Gun);
        actor.ReloadLeft = gun.ReloadTime;
        return true;
    }

    bool Fire(int shooter, FWalkPoint muzzle, FWalkPoint direction, const FWalkRoomCollision& world)
    {
        auto& attacker = Actors[shooter];
        if (Countdown > 0.f || Winner >= 0 || !attacker.Alive() || attacker.Cooldown > 0.f)
            return false;
        const auto& gun = Weapons[attacker.Gun];
        if (attacker.ReloadGun==static_cast<int>(attacker.Gun) || attacker.Cells[attacker.Gun]==0)
        {
            Reload(attacker);
            return false;
        }
        --attacker.Cells[attacker.Gun];
        attacker.Shield = 0.f;
        attacker.Recoil = 1.f;
        attacker.Cooldown = gun.Interval*(shooter==0 ? 1.f : 1.7f+std::abs(Noise(1.1f)));
        float nearest = world.RayDistance(muzzle,direction,gun.Range);
        int target = -1;
        for (int i=0; i<Capacity; ++i)
        {
            if (i==shooter || !Actors[i].Alive())
                continue;
            const float impact = HitAvatar(muzzle,direction,Actors[i].Feet,nearest);
            if (impact < nearest)
            {
                nearest = impact;
                target = i;
            }
        }

        const auto shot = (NextShot[attacker.Gun]++%ShotSlotsPerWeapon)*2+attacker.Gun;
        ShotSerial[shooter] = static_cast<unsigned>(shot);
        Shots[shot] = {muzzle,muzzle+direction*nearest,attacker.Gun,0.f,nearest<gun.Range,shooter,false};
        if (target < 0 || !Hostile(shooter,target) || Actors[target].Shield > 0.f)
            return true;
        auto& defeated = Actors[target];
        const int damage = attacker.Gun==1 && nearest>16.f ? 43 : gun.Damage;
        defeated.Health -= shooter==0 ? damage : static_cast<int>(damage*.55f);
        if (target==0)
        {
            Hurt = .30f;
            HurtFrom = shooter;
        }
        const bool frag = defeated.Health<=0;
        if (shooter==0)
        {
            HitMarker = frag ? .26f : .19f;
            FragMarker = frag;
        }
        Shots[shot].Hit = true;
        Shots[shot].Frag = frag;
        if (frag)
            Score(shooter,target);
        return true;
    }

    void Think(int index, const FWalkRoomCollision& world)
    {
        auto& bot = Actors[index];
        bot.ThinkIn = .30f+std::abs(Noise(.25f));
        const int previous = bot.Target;
        bot.Target = -1;
        float best = std::numeric_limits<float>::infinity();
        for (int i=0; i<Capacity; ++i)
        {
            const auto& other = Actors[i];
            if (!other.Alive() || !Hostile(index,i))
                continue;
            const auto delta = Chest(other.Feet)-Chest(bot.Feet);
            const float distance = Length(delta);
            const bool visible = world.RayDistance(Chest(bot.Feet),Unit(delta),distance) >= distance-.015f;
            const float rank = distance+(visible ? 0.f : 9.f)+(other.Shield>0.f ? 16.f : 0.f)
                -(i==previous ? 2.f : 0.f);
            if (rank < best)
            {
                best = rank;
                bot.Target = i;
            }
        }
        if (bot.Target!=previous)
            bot.SightTime = 0.f;
        bot.Path.clear();
        if (bot.Target >= 0)
        {
            const auto feet = Actors[bot.Target].Feet;
            if (DistanceSquared(bot.Feet,feet)>100.f || !Navigation::Reach(world,bot.Feet,feet))
                bot.Path = Nav.Route(Nav.Nearest(bot.Feet,world),Nav.Nearest(feet,world));
        }
        if (Noise(1.f) > .45f)
            bot.Strafe = -bot.Strafe;
    }

    void MoveBot(int index, float dt, const FWalkRoomCollision& world)
    {
        auto& bot = Actors[index];
        bot.ThinkIn -= dt;
        if (bot.ThinkIn <= 0.f || bot.Target < 0 || !Actors[bot.Target].Alive())
            Think(index,world);
        if (bot.Target < 0)
            return;

        const auto target = Actors[bot.Target].Feet;
        const auto delta = Chest(target)-Chest(bot.Feet);
        const auto aim = Unit(delta);
        const float distance = Length(delta);
        const auto from = Chest(bot.Feet);
        const bool visible = world.RayDistance(from,aim,distance) >= distance-.015f;
        FWalkPoint step{};
        bot.SightTime = visible ? bot.SightTime+dt : 0.f;
        const bool pursueRoute = !bot.Path.empty() && std::abs(target.Y-bot.Feet.Y)>.7f;
        if (visible && !pursueRoute)
        {
            const float advance = distance>13.f ? .82f : distance<6.8f ? -.83f : .04f;
            step = {aim.X*advance+aim.Z*bot.Strafe*.68f,0.f,aim.Z*advance-aim.X*bot.Strafe*.68f};
            if (bot.SightTime>.16f && bot.Cooldown<.13f && distance>4.f && distance<30.f)
                step = step*.20f;
        }
        else
        {
            while (!bot.Path.empty() && DistanceSquared(bot.Feet,Nav.Nodes[bot.Path.front()].Position)<.24f)
                bot.Path.erase(bot.Path.begin());
            const auto goal = bot.Path.empty() ? target : Nav.Nodes[bot.Path.front()].Position;
            const auto offset = goal-bot.Feet;
            step = Unit({offset.X,0.f,offset.Z});
        }

        for (int j=0; j<Capacity; ++j)
        {
            if (j==index || !Actors[j].Alive())
                continue;
            const auto offset = bot.Feet-Actors[j].Feet;
            const float radius = std::hypot(offset.X,offset.Z);
            if (radius > .01f && radius < 1.2f)
                step = step+FWalkPoint{offset.X,0.f,offset.Z}*((1.2f-radius)/radius);
        }

        const auto next = world.Move(bot.Feet,step.X*dt*3.7f,step.Z*dt*3.7f);
        bot.Speed = dt>0.f ? Length(next-bot.Feet)/dt : 0.f;
        if (bot.Speed<.12f && bot.ThinkIn<.28f)
        {
            bot.Strafe = -bot.Strafe;
            bot.ThinkIn = 0.f;
        }
        const auto face = visible ? aim : step;
        const float targetYaw = std::atan2(face.X,face.Z);
        const float remaining = std::remainder(targetYaw-bot.Yaw,6.2831853f);
        bot.Yaw += std::clamp(remaining,-8.f*dt,8.f*dt);
        bot.Pitch = visible ? -std::asin(aim.Y) : 0.f;
        const auto& victim = Actors[bot.Target];
        if (visible && bot.SightTime > .24f && std::abs(remaining)<.25f && distance<30.f &&
            bot.Cooldown<=0.f && victim.Shield <= 0.f)
        {
            const float spread = .24f+distance*.021f+bot.Speed*.04f;
            const auto shot = Unit(Chest(target)+FWalkPoint{Noise(spread),Noise(spread),Noise(spread)}-from);
            Fire(index,from,shot,world);
        }
        bot.Feet = next;
    }

    void Tick(float dt, const FWalkRoomCollision& world)
    {
        for (auto& shot : Shots)
            if (shot.Age >= 0.f)
                shot.Age += dt;
        Feed = (std::max)(0.f,Feed-dt);
        HitMarker = (std::max)(0.f,HitMarker-dt);
        Hurt = (std::max)(0.f,Hurt-dt);
        if (Countdown > 0.f)
        {
            Countdown = (std::max)(0.f,Countdown-dt);
            return;
        }
        if (Winner >= 0)
            return;
        for (int i=0; i<Capacity; ++i)
        {
            auto& actor = Actors[i];
            if (!actor.Enabled)
                continue;
            actor.Cooldown -= dt;
            actor.Shield = (std::max)(0.f,actor.Shield-dt);
            actor.Recoil *= std::exp(-15.f*dt);
            if (actor.ReloadGun>=0)
            {
                actor.ReloadLeft -= dt;
                if (actor.ReloadLeft<=0.f)
                {
                    const int gun = actor.ReloadGun;
                    actor.Cells[gun] = Weapons[gun].Cells;
                    actor.ReloadGun = -1;
                }
            }
            if (!actor.Alive())
            {
                actor.RespawnIn -= dt;
                if (actor.RespawnIn <= 0.f)
                    Spawn(i,world);
            }
            if (i!=0 && actor.Alive())
                MoveBot(i,dt,world);
            if (Winner >= 0)
                break;
        }
    }
};
}
