// Included by base_walk.cpp so the arenas share the base camera, input and room lifetime.
namespace tour = tournament;

enum class ETournamentSetting { Setup, FragLimit, Size, Own, Enemy, Pool };
constexpr int TournamentFragLimits[] = {1,5,10,15,20,25,30,40,50};

struct FTournamentProps
{
    FObjectProp *Gun = nullptr, *Rail = nullptr, *Mark = nullptr;
};

struct FTournamentEffects
{
    FObjectProp *Bolt = nullptr, *Flash = nullptr, *Impact = nullptr;
};

struct FTournamentBot
{
    FCharacterObject* Character = nullptr;
    int Motion = -1;
    unsigned Script = 0;
    int Animation = -1;
};

struct
{
    FRoomRuntime* Room = nullptr;
    tour::Setup Draft;
    tour::Match Match;
    std::array<FTournamentBot,tour::Capacity> Bots;
    std::array<FTournamentProps,tour::Capacity+1> Props;
    std::array<FTournamentEffects,tour::ShotSlots> Effects;
    bool Settings = false;
    ETournamentSetting Option = ETournamentSetting::Setup;
    bool Ready = false;
    bool FirstPerson = true;
    bool CloseCamera = true;
    bool Fire = false;
    bool FireArmed = false;
    bool Leaving = false;
    float ResultsDelay = .8f;
    float ViewBlend = 0.f, GunPhase = 0.f, GunMotion = 0.f;
} G_Tournament;

void ReleaseTournamentInput()
{
    G_Tournament.Fire = false;
    G_Tournament.FireArmed = false;
}

void ChooseTournamentSetup(unsigned Choice);

void ShowTournamentMaps()
{
    G_BartenderDialogue.Page = EDialoguePage::Tournament;
    G_Tournament.Settings = false;
    std::vector<std::string> choices;
    for (const auto& arena : tour::Arenas)
        choices.emplace_back(arena.Name);
    choices.emplace_back("Back");
    player_ui::ShowTournamentSetup("UnFreelancer Tournament","Choose an arena.",choices,ChooseTournamentSetup);
}

void ShowTournamentSetup(const char* notice = nullptr)
{
    const auto& draft = G_Tournament.Draft;
    G_Tournament.Settings = true;
    G_Tournament.Option = ETournamentSetting::Setup;
    std::vector<std::string> options{"Start match",
        draft.Teams ? "Mode  |  Team Deathmatch" : "Mode  |  Free for All",
        "Frag limit  |  "+std::to_string(draft.Frags)};
    if (draft.Teams)
    {
        options.push_back("Team size  |  "+std::to_string(draft.TeamSize)+" per side");
        options.push_back(std::string("Your team  |  ")+tour::Factions[draft.Own]);
        options.push_back(std::string("Enemy team  |  ")+tour::Factions[draft.Enemy]);
    }
    else
    {
        options.push_back("Combatants  |  "+std::to_string(draft.Players)+" including you");
        options.push_back(std::string("NPC roster  |  ")+tour::Factions[draft.Pool]);
    }
    options.emplace_back("Back to arenas");
    constexpr const char* description[] = {
        "Landing lanes, freight skids and a terminal service spine.",
        "Vent banks and a raised mechanical service route.",
        "Cargo racks, long sorting lanes and a raised loading flank.",
        "Open-air dock apron and paired gantries in Manhattan orbit."};
    const auto& arena = tour::Arenas[draft.Map];
    const std::string detail = std::string(description[draft.Map])+"  "+
        std::to_string(static_cast<int>(arena.HalfX*2))+" x "+
        std::to_string(static_cast<int>(arena.HalfZ*2))+" m";
    player_ui::ShowTournamentSetup(arena.Name,notice ? notice : detail.c_str(),options,ChooseTournamentSetup);
}

void OpenTournamentSetting(ETournamentSetting option)
{
    auto& game = G_Tournament;
    game.Option = option;
    std::vector<std::string> choices;
    const char* title = "";
    switch (option)
    {
    case ETournamentSetting::FragLimit:
        title = "Frag limit";
        for (const int limit : TournamentFragLimits)
            choices.push_back(std::to_string(limit)+" frags");
        break;
    case ETournamentSetting::Size:
        title = game.Draft.Teams ? "Team size" : "Combatants";
        for (int i=game.Draft.Teams ? 1 : 2; i<=(game.Draft.Teams ? 6 : 8); ++i)
            choices.push_back(std::to_string(i)+(game.Draft.Teams ? " per team" : " including you"));
        break;
    case ETournamentSetting::Own:
    case ETournamentSetting::Enemy:
    case ETournamentSetting::Pool:
    {
        title = option==ETournamentSetting::Own ? "Your team" :
            option==ETournamentSetting::Enemy ? "Enemy team" : "NPC roster";
        const int count = option==ETournamentSetting::Pool ? tour::FactionCount+1 : tour::FactionCount;
        for (int f=0; f<count; ++f)
            choices.emplace_back(tour::Factions[f]);
        break;
    }
    default: return;
    }
    choices.emplace_back("Back");
    player_ui::ShowTournamentSetup(title,"Choose a value to return to match setup.",choices,ChooseTournamentSetup);
}

void ApplyTournamentSetting(unsigned choice)
{
    auto& game = G_Tournament;
    auto& settings = game.Draft;
    switch (game.Option)
    {
    case ETournamentSetting::FragLimit:
        if (choice<std::size(TournamentFragLimits)) settings.Frags = TournamentFragLimits[choice];
        break;
    case ETournamentSetting::Size:
        if (settings.Teams && choice<6) settings.TeamSize = static_cast<int>(choice)+1;
        if (!settings.Teams && choice<7) settings.Players = static_cast<int>(choice)+2;
        break;
    case ETournamentSetting::Own:
        if (choice<tour::FactionCount) settings.Own = static_cast<int>(choice);
        break;
    case ETournamentSetting::Enemy:
        if (choice<tour::FactionCount) settings.Enemy = static_cast<int>(choice);
        break;
    case ETournamentSetting::Pool:
        if (choice<=tour::RandomFaction) settings.Pool = static_cast<int>(choice);
        break;
    default: break;
    }
    ShowTournamentSetup();
}

void ChooseTournamentSetup(unsigned choice)
{
    if (!CanTalkToBartender())
    {
        player_ui::CloseDialogue();
        return;
    }
    auto& draft = G_Tournament.Draft;
    if (!G_Tournament.Settings)
    {
        if (choice >= std::size(tour::Arenas))
            ShowBartenderChoices();
        else
        {
            draft.Map = choice;
            ShowTournamentSetup();
        }
        return;
    }
    if (G_Tournament.Option!=ETournamentSetting::Setup)
    {
        ApplyTournamentSetting(choice);
        return;
    }
    const unsigned back = draft.Teams ? 6 : 5;
    if (choice == back)
    {
        ShowTournamentMaps();
        return;
    }
    switch (choice)
    {
    case 0:
    {
        const auto& arena = tour::Arenas[draft.Map];
        if (!EnterBartenderRoom(MakeLocationID(CreateID(arena.Base),arena.Room)))
            ShowTournamentSetup("This arena could not be loaded.");
        return;
    }
    case 1: draft.Teams = !draft.Teams; break;
    case 2: OpenTournamentSetting(ETournamentSetting::FragLimit); return;
    case 3: OpenTournamentSetting(ETournamentSetting::Size); return;
    case 4: OpenTournamentSetting(draft.Teams ? ETournamentSetting::Own : ETournamentSetting::Pool); return;
    case 5: OpenTournamentSetting(ETournamentSetting::Enemy); return;
    }
    ShowTournamentSetup();
}

void DropTournamentMotion(FTournamentBot& bot)
{
    if (bot.Motion != -1)
    {
        DALib::Deform->DestroyHandle(bot.Character->Lod.Instance,bot.Motion);
        bot.Character->RemoveMotionHandle(bot.Motion);
    }
    if (bot.Script)
        GetCharacterInfoDb()->ReleaseScript(bot.Script);
    bot.Motion = -1;
    bot.Script = 0;
}

void DropTournamentBots()
{
    for (auto& bot : G_Tournament.Bots)
    {
        DropTournamentMotion(bot);
        delete bot.Character;
        bot = {};
    }
}

void LeaveTournament()
{
    if (G_Tournament.Room && GetRoomRuntimeBaseId(G_Tournament.Room)==CreateID("Li01_08_Base"))
        CloseNewarkObservation();
    DropTournamentBots();
    G_Tournament.Room = nullptr;
    G_Tournament.Ready = false;
    G_Tournament.Leaving = false;
    G_Tournament.Props = {};
    G_Tournament.Effects = {};
    G_Tournament.Match = {};
    ReleaseTournamentInput();
    player_ui::SetTournamentHud(nullptr);
    player_ui::CloseApartmentConsole();
}

FCharacterObject* CreateTournamentBot(FRoomRuntime* room, const tour::Actor& actor)
{
    const auto& parts = tour::Rosters[actor.Faction][actor.Model];
    CharacterProperties props;
    const auto* costumes = GetCostumeDescriptions();
    props.Cost.PartIds[0] = costumes->find_part_id(1,parts.Head);
    props.Cost.PartIds[1] = costumes->find_part_id(0,parts.Body);
    props.Cost.PartIds[2] = costumes->find_part_id(2,parts.Left);
    props.Cost.PartIds[3] = costumes->find_part_id(3,parts.Right);
    if (!std::all_of(std::begin(props.Cost.PartIds),std::end(props.Cost.PartIds),[](unsigned id) { return id!=0; }))
        return nullptr;
    if (const unsigned accessory = costumes->find_accessory_id(parts.Accessory))
    {
        props.Cost.AccessoryIds[0] = accessory;
        props.Cost.AccessoryCount = 1;
    }
    Csys frame;
    frame.set_identity();
    frame.Pos.x = actor.Feet.X;
    frame.Pos.y = actor.Feet.Y;
    frame.Pos.z = actor.Feet.Z;
    auto* avatar = CreateCharacterObject(props,nullptr,-1,room,0,frame);
    if (!avatar || !avatar->Lod.Instance || avatar->GetEngineInstance()==kRoomObjectNoInstance)
    {
        delete avatar;
        return nullptr;
    }
    avatar->bNoUpdate = 0;
    return avatar;
}

void ResetTournamentPlayer()
{
    const auto& actor = G_Tournament.Match.Actors[0];
    auto& pose = G_BaseWalk.Pose;
    pose.Position[0] = actor.Feet.X;
    pose.Position[1] = actor.Feet.Y;
    pose.Position[2] = actor.Feet.Z;
    pose.CameraYaw = pose.Yaw = actor.Yaw;
    pose.Pitch = 0.f;
    G_BaseWalk.Jump = {};
    G_BaseWalk.VelocityX = G_BaseWalk.VelocityZ = 0.f;
    G_Tournament.ViewBlend = G_Tournament.FirstPerson ? 0.f : 1.f;
    G_Tournament.GunMotion = G_Tournament.GunPhase = 0.f;
}

bool StartTournament()
{
    auto& game = G_Tournament;
    DropTournamentBots();
    ReleaseTournamentInput();
    game.ResultsDelay = .8f;
    if (!G_BaseWalk.bUseCollision)
    {
        playtest::Event("tournament_assets","map=%u could not ground the entry spawn",game.Draft.Map);
        return false;
    }
    game.Match.Start(game.Draft,G_WalkCollision,static_cast<unsigned>(GetTickCount64()));
    for (int i=1; i<tour::Capacity; ++i)
    {
        const auto& actor = game.Match.Actors[i];
        if (!actor.Enabled)
            continue;
        game.Bots[i].Character = CreateTournamentBot(game.Room,actor);
        if (!game.Bots[i].Character)
        {
            DropTournamentBots();
            playtest::Event("tournament_assets","could not load model faction=%d index=%d",actor.Faction,actor.Model);
            return false;
        }
    }
    ResetTournamentPlayer();
    playtest::Event("tournament_begin","map=%u mode=%s size=%d frags=%d nav=%zu",
        game.Draft.Map,game.Draft.Teams?"tdm":"ffa",game.Draft.Teams?game.Draft.TeamSize:game.Draft.Players,
        game.Draft.Frags,game.Match.Nav.Nodes.size());
    return true;
}

void AttachTournament(FRoomRuntime* room, unsigned map)
{
    auto& game = G_Tournament;
    game.Room = room;
    game.Draft.Map = map;
    const auto lookup = [room](const char* prefix,unsigned i) {
        auto* prop = RoomControlFindProp(room,(std::string(prefix)+std::to_string(i)).c_str());
        if (prop)
        {
            prop->bVisible = 0;
            prop->bNoUpdate = 1;
        }
        return prop;
    };
    for (unsigned i=0; i<game.Props.size(); ++i)
        game.Props[i] = {lookup("TourGun",i),lookup("TourRail",i),lookup("TourMark",i)};
    for (unsigned i=0; i<game.Effects.size(); ++i)
        game.Effects[i] = {lookup("TourBolt",i),lookup("TourFlash",i),lookup("TourImpact",i)};
    game.Ready = StartTournament();
}

std::string TournamentName(int index)
{
    if (index==0)
        return "You";
    const auto& actor = G_Tournament.Match.Actors[index];
    return std::string(tour::Factions[actor.Faction])+" "+std::to_string(index+1);
}

std::string TournamentSide(int side)
{
    const auto& rules = G_Tournament.Match.Rules;
    return std::string(tour::Factions[side==0 ? rules.Own : rules.Enemy])+
        (rules.Own==rules.Enemy ? (side==0 ? " Blue" : " Orange") : "");
}

void ExitTournament()
{
    G_Tournament.Leaving = true;
    player_ui::CloseApartmentConsole();
    player_ui::SetTournamentHud(nullptr);
    ReleaseLook();
    SetFadeImmediate(1.f);
    QueueClientLocationChange(MakeLocationID(CreateID("Li01_01_Base"),"Bar"),0.f,true);
}

void TournamentMenuChoice(unsigned choice)
{
    if (!G_Tournament.Room || G_Tournament.Leaving)
        return;
    if (choice==0)
    {
        player_ui::CloseApartmentConsole();
        if (G_Tournament.Match.Winner >= 0)
            G_Tournament.Ready = StartTournament();
    }
    else if (choice==1)
        ExitTournament();
}

void ShowTournamentMenu()
{
    if (G_Tournament.Leaving || player_ui::CapturesInput())
        return;
    ReleaseLook();
    const auto& match = G_Tournament.Match;
    if (!G_Tournament.Ready)
    {
        player_ui::ShowApartmentConsole("UnFreelancer Tournament", "The arena or a combatant could not be loaded.",
            {"Return to Manhattan Bar"},[](unsigned) { ExitTournament(); });
        return;
    }
    std::string title = "Match scoreboard";
    std::string summary = tour::Arenas[match.Rules.Map].Name;
    if (match.Rules.Teams)
        summary += "  |  "+TournamentSide(0)+" "+std::to_string(match.TeamFrags[0])+"  /  "+
                 TournamentSide(1)+" "+std::to_string(match.TeamFrags[1]);
    else
        summary += "  |  Free for All";
    if (match.Winner>=0)
        title = (match.Rules.Teams ? TournamentSide(match.Winner) : TournamentName(match.Winner))+
            (match.Winner==0 && !match.Rules.Teams ? " win" : " wins");
    std::vector<int> rank;
    for (int i=0; i<tour::Capacity; ++i)
        if (match.Actors[i].Enabled)
            rank.push_back(i);
    std::stable_sort(rank.begin(),rank.end(),[&](int a,int b) {
        const auto& x = match.Actors[a];
        const auto& y = match.Actors[b];
        return x.Frags!=y.Frags ? x.Frags>y.Frags : x.Deaths<y.Deaths;
    });
    std::vector<player_ui::TournamentScoreRow> rows;
    for (const int slot : rank)
    {
        std::string name = TournamentName(slot);
        if (match.Rules.Teams)
            name += tour::Match::Team(slot)==0 ? "  /  Blue" : "  /  Orange";
        rows.push_back({name,match.Actors[slot].Frags,match.Actors[slot].Deaths,slot==0});
    }
    player_ui::ShowTournamentScoreboard(title.c_str(),summary.c_str(),rows,
        {match.Winner>=0 ? "Rematch" : "Resume","Return to Manhattan Bar"},TournamentMenuChoice);
}

void PresentTournamentHud()
{
    const auto& match = G_Tournament.Match;
    const auto& player = match.Actors[0];
    if (!G_Tournament.Ready || G_Tournament.Leaving || player_ui::CapturesInput())
    {
        player_ui::SetTournamentHud(nullptr);
        return;
    }
    const auto& gun = tour::Weapons[player.Gun];
    player_ui::TournamentHudView hud;
    if (match.Rules.Teams)
        hud.Score = TournamentSide(0)+" "+std::to_string(match.TeamFrags[0])+"  /  "+
            std::to_string(match.TeamFrags[1])+" "+TournamentSide(1);
    else
    {
        const auto leader = std::max_element(match.Actors.begin(),match.Actors.end(),
            [](const auto& a,const auto& b) {return a.Frags<b.Frags;});
        hud.Score = "FRAGS "+std::to_string(player.Frags)+"  /  DEATHS "+std::to_string(player.Deaths)+
            "  |  LEADER "+std::to_string(leader->Frags);
    }
    hud.Score += "  |  LIMIT "+std::to_string(match.Rules.Frags);
    hud.Weapon = gun.Name;
    hud.Health = (std::max)(0,player.Health);
    hud.Cells = player.Cells[player.Gun];
    hud.Capacity = gun.Cells;
    hud.Reloading = player.ReloadGun==static_cast<int>(player.Gun);
    hud.Charge = hud.Reloading
        ? static_cast<int>(100.f*std::clamp(1.f-player.ReloadLeft/gun.ReloadTime,0.f,1.f))
        : 100*hud.Cells/hud.Capacity;
    hud.Protected = player.Alive() && player.Shield>0.f && match.Countdown<=0.f;
    hud.Reticle = player.Alive() && match.Winner<0;
    hud.Hit = match.HitMarker>0.f;
    hud.Frag = hud.Hit && match.FragMarker;
    hud.Hurt = match.Hurt>0.f;
    if (hud.Hurt && match.HurtFrom>=0)
    {
        const auto delta = match.Actors[match.HurtFrom].Feet-player.Feet;
        const float where = std::remainder(std::atan2(delta.X,delta.Z)-G_BaseWalk.Pose.CameraYaw,6.2831853f);
        hud.DamageSector = std::abs(where)<.7854f ? 1 : std::abs(where)>2.3562f ? 3 : where>0.f ? 4 : 2;
    }
    if (match.Feed>0.f)
        hud.Feed = TournamentName(match.LastScorer)+" tagged "+TournamentName(match.LastDown);
    if (match.Winner>=0)
        hud.Center = "Match complete";
    else if (match.Countdown>0.f)
        hud.Center = "Get ready  "+std::to_string(static_cast<int>(std::ceil(match.Countdown)));
    else if (!player.Alive())
    {
        if (player.Fragger>=0)
            hud.Center = "Tagged by "+TournamentName(player.Fragger)+"  /  ";
        hud.Center += "Respawn in "+std::to_string((std::max)(1,static_cast<int>(std::ceil(player.RespawnIn))));
    }
    player_ui::SetTournamentHud(&hud);
}

void TournamentCamera(float (&transform)[12])
{
    auto pose = G_BaseWalk.Pose;
    pose.Position[1] += .25f;
    pose.CameraTransform(transform,0.f);
    auto& game = G_Tournament;
    const float blend = game.ViewBlend;
    game.CloseCamera = true;
    if (blend>.01f)
    {
        const FWalkPoint pivot{transform[9],transform[10],transform[11]};
        const FWalkPoint offset{
            blend*(transform[2]*2.65f+transform[0]*.57f),
            blend*(transform[5]*2.65f+.27f),
            blend*(transform[8]*2.65f+transform[6]*.57f)};
        const float desired = tour::Length(offset);
        const auto dir = tour::Unit(offset);
        const float reach = G_WalkCollision.CameraDistance(pivot,dir,desired);
        game.CloseCamera = reach < .65f;
        const auto eye = pivot+dir*reach;
        transform[9] = eye.X;
        transform[10] = eye.Y;
        transform[11] = eye.Z;
    }
}

FWalkPoint Aim(const FBaseWalkPose& pose)
{
    const float h = std::cos(pose.Pitch);
    return {std::sin(pose.CameraYaw)*h,-std::sin(pose.Pitch),std::cos(pose.CameraYaw)*h};
}

FWalkPoint TournamentGunPoint(const tour::Actor& actor, FCharacterObject* avatar)
{
    const FWalkPoint right{-std::cos(actor.Yaw),0.f,std::sin(actor.Yaw)};
    const FWalkPoint forward{std::sin(actor.Yaw),0.f,std::cos(actor.Yaw)};
    const auto fallback = actor.Feet+FWalkPoint{0.f,1.23f,0.f}+right*.29f+forward*.40f;
    if (avatar && actor.Alive())
    {
        const auto hand = avatar->FindPart("RHand");
        if (hand != -1)
        {
            const auto* position = DALib::Engine->GetInstancePosition(reinterpret_cast<void*>(hand));
            if (position)
            {
                const FWalkPoint grip{position[0],position[1],position[2]};
                if (tour::DistanceSquared(grip,fallback)<1.f)
                    return grip+forward*.105f;
            }
        }
    }
    return fallback;
}

void TournamentFxPose(FObjectProp* prop, FWalkPoint position, FWalkPoint dir, bool visible, bool stockGun = false)
{
    const FWalkPoint right = tour::Unit({dir.Z,0.f,-dir.X});
    const FWalkPoint up{-dir.Y*right.Z,dir.Z*right.X-dir.X*right.Z,dir.Y*right.X};
    const auto y = stockGun ? dir*(-1.f) : up;
    const auto z = stockGun ? up : dir;
    float transform[12] = {right.X,y.X,z.X,right.Y,y.Y,z.Y,right.Z,y.Z,z.Z,
                           position.X,position.Y,position.Z};
    PoseBowlingProp(prop,transform,visible);
}

FWalkPoint PlayerGunPoint(const float (&camera)[12])
{
    const auto& player = G_Tournament.Match.Actors[0];
    if (!G_Tournament.CloseCamera)
        return TournamentGunPoint(player,G_BaseWalk.Player);
    const FWalkPoint eye{camera[9],camera[10],camera[11]};
    const FWalkPoint right{camera[0],camera[3],camera[6]};
    const FWalkPoint up{camera[1],camera[4],camera[7]};
    const FWalkPoint forward{-camera[2],-camera[5],-camera[8]};
    const auto& game = G_Tournament;
    const float bob = std::sin(game.GunPhase)*game.GunMotion*.012f;
    const float depth = G_WalkCollision.RayDistance(eye,forward,.47f);
    const float reload = player.ReloadGun==static_cast<int>(player.Gun) ? .075f : 0.f;
    return eye+right*(.208f+bob*.5f)-up*(.148f-bob+reload)+forward*((std::max)(.21f,depth-.08f)
        -player.Recoil*(player.Gun==0 ? .026f : .055f));
}

void PlayTournamentShot(int shooter, const tour::Shot& shot)
{
    const ID_String id{CreateID(tour::Weapons[shot.Gun].Sound)};
    auto* arch = LookupClientSoundArch(&id);
    if (!arch)
        return;
    if (shooter==0)
    {
        PlayClientSoundArch(arch,nullptr,nullptr,0);
        return;
    }
    const auto range = tour::Length(shot.From-tour::Chest(G_Tournament.Match.Actors[0].Feet));
    if (range>23.f)
        return;
    unsigned key[6] = {0,2,0,0,0,0};
    const float data[4] = {shot.From.X,shot.From.Y,shot.From.Z,-9.f};
    std::memcpy(key+2,data,sizeof(data));
    PlayClientSoundArch(arch,key,nullptr,0);
}

void TickTournament(float dt, bool input, float speed)
{
    auto& game = G_Tournament;
    auto& match = game.Match;
    auto& player = match.Actors[0];
    if (!game.Ready)
    {
        ShowTournamentMenu();
        return;
    }
    if (!input)
    {
        PresentTournamentHud();
        return;
    }
    const bool aliveBefore = player.Alive();
    auto& pose = G_BaseWalk.Pose;
    if (aliveBefore)
    {
        player.Feet = {pose.Position[0],pose.Position[1],pose.Position[2]};
        player.Yaw = pose.CameraYaw;
        player.Pitch = pose.Pitch;
    }
    match.Tick(dt,G_WalkCollision);
    if (!aliveBefore && player.Alive())
        ResetTournamentPlayer();
    if (!player.Alive())
    {
        if (player.Fragger>=0)
        {
            const auto toward = match.Actors[player.Fragger].Feet-player.Feet;
            if (tour::Length(toward)>.7f)
            {
                const float yaw = std::atan2(toward.X,toward.Z);
                pose.CameraYaw += std::remainder(yaw-pose.CameraYaw,6.2831853f)*(1.f-std::exp(-5.f*dt));
            }
        }
        pose.Pitch *= std::exp(-7.f*dt);
    }
    const float targetView = game.FirstPerson && player.Alive() ? 0.f : 1.f;
    game.ViewBlend += (targetView-game.ViewBlend)*(1.f-std::exp(-15.f*dt));
    game.GunPhase = std::remainder(game.GunPhase+speed*1.65f*dt,6.2831853f);
    game.GunMotion += ((std::min)(1.f,speed/3.4f)-game.GunMotion)*(1.f-std::exp(-13.f*dt));
    if (game.Fire && player.Alive() && match.Winner<0)
    {
        float camera[12];
        TournamentCamera(camera);
        const auto ray = Aim(pose);
        const FWalkPoint eye{camera[9],camera[10],camera[11]};
        float range = G_WalkCollision.RayDistance(eye,ray,tour::Weapons[player.Gun].Range);
        for (int i=1; i<tour::Capacity; ++i)
            if (match.Actors[i].Alive())
                range = tour::Match::HitAvatar(eye,ray,match.Actors[i].Feet,range);
        // Resolve parallax from the arena avatar. A shoulder camera cannot fire around cover.
        const auto physicalOrigin = tour::Chest(player.Feet)+FWalkPoint{0.f,.41f,0.f};
        const auto direction = tour::Unit(eye+ray*range-physicalOrigin);
        if (match.Fire(0,physicalOrigin,direction,G_WalkCollision))
        {
            auto& shot = match.Shots[match.ShotSerial[0]];
            const FWalkPoint up{camera[1],camera[4],camera[7]};
            const auto visualMuzzle = PlayerGunPoint(camera)+ray*.14f+up*.045f;
            if (tour::Dot(shot.To-visualMuzzle,ray)>.10f)
                shot.From = visualMuzzle;
            playtest::Event("tournament_player_shot","gun=%u hit=%d frag=%d cells=%d",
                player.Gun,shot.Hit?1:0,shot.Frag?1:0,player.Cells[player.Gun]);
        }
    }
    for (auto& shot : match.Shots)
        if (shot.Shooter>=0 && !shot.SoundPlayed)
        {
            shot.SoundPlayed = true;
            PlayTournamentShot(shot.Shooter,shot);
        }
    if (match.Winner>=0)
    {
        game.ResultsDelay -= dt;
        if (game.ResultsDelay <= 0.f)
        {
            playtest::Event("tournament_result","map=%u mode=%s winner=%d user_frags=%d user_deaths=%d",
                match.Rules.Map,match.Rules.Teams?"tdm":"ffa",match.Winner,player.Frags,player.Deaths);
            ShowTournamentMenu();
            game.ResultsDelay = 99999.f;
        }
    }
    PresentTournamentHud();
}

void PoseTournamentBot(int index, const tour::Actor& actor)
{
    auto& bot = G_Tournament.Bots[index];
    auto* avatar = bot.Character;
    if (!avatar || !actor.Alive())
        return;
    const bool moving = actor.Speed>.52f;
    const bool aiming = actor.SightTime>.12f && actor.ReloadGun<0 && (!moving || actor.Recoil>.25f);
    const int animation = aiming ? 2 : moving ? 1 : 0;
    if (bot.Script==0 || animation!=bot.Animation)
    {
        DropTournamentMotion(bot);
        bot.Animation = animation;
        const auto& parts = tour::Rosters[actor.Faction][actor.Model];
        const bool female = std::strstr(parts.Body,"_female_") != nullptr;
        const char* names[2][3] = {
            {"Sc_MLBODY_STND_IDLE_000LV_xa_04","Sc_MLBODY_WLKG_HOLD_GUN_RHAND_000LV_XA_02",
             "Sc_MLBODY_STND_AIM_GUN_FRWD_000LV_XA_02"},
            {"Sc_FMBODY_STND_HOLD_GUN_RHAND_000LV_XA_03","Sc_FMBODY_WLKG_HOLD_GUN_RHAND_000LV_XA_01",
             "Sc_FMBODY_STND_AIM_GUN_FRWD_000LV_XA_01"}};
        auto* db = GetCharacterInfoDb();
        const auto script = db->Scripts.find(CreateID(names[female][animation]));
        if (script!=db->Scripts.end())
        {
            bot.Script = script->first;
            void* anim = db->AcquireScript(bot.Script);
            if (anim!=reinterpret_cast<void*>(static_cast<intptr_t>(-1)))
            {
                const auto* name = script->second.Name.c_str();
                DALib::Deform->Play(avatar->Lod.Instance,&bot.Motion,anim,const_cast<char*>(name),
                    AsOpaqueDword(0.f),AsOpaqueDword(.10f),AsOpaqueDword(animation==1?1.55f:1.f),
                    AsOpaqueDword(1.f),AsOpaqueDword(2UL),AsOpaqueDword(actor.Yaw+3.14159265f),nullptr);
                if (bot.Motion!=-1)
                    avatar->AddMotionHandle(bot.Motion);
            }
        }
    }
    FBaseWalkPose pose;
    pose.Yaw = actor.Yaw;
    float orientation[9];
    pose.CharacterOrientation(orientation);
    float feet[3] = {actor.Feet.X,actor.Feet.Y,actor.Feet.Z};
    if (std::abs(avatar->Float1C-feet[1])>.0001f)
        avatar->SetFloat1C(feet[1]);
    DALib::Deform->SetPosePos(avatar->Lod.Instance,feet);
    DALib::Deform->SetPoseOri(avatar->Lod.Instance,orientation);
    void* instance = avatar->GetEngineInstance();
    feet[1] = DALib::Engine->GetInstancePosition(instance)[1];
    DALib::Engine->SetInstancePosition(instance,feet);
    DALib::Engine->UpdateInstance(instance,0,nullptr);
    avatar->bPoseDirty = 1;
}

void PresentTournamentWorld(const float (&camera)[12])
{
    const auto& game = G_Tournament;
    const auto& match = game.Match;
    for (unsigned slot=0; slot<game.Props.size(); ++slot)
    {
        const unsigned actorIndex = slot==tour::Capacity ? 0 : slot;
        const auto& actor = match.Actors[actorIndex];
        const auto& props = game.Props[slot];
        const unsigned kind = slot==tour::Capacity ? 1 : slot%2;
        FBaseWalkPose pose;
        pose.CameraYaw = actor.Yaw;
        pose.Pitch = actor.Pitch;
        auto dir = Aim(pose);
        if (actor.ReloadGun==static_cast<int>(actor.Gun))
            dir = tour::Unit(dir+FWalkPoint{0.f,-.31f,0.f});
        if (actorIndex!=0 && game.Ready)
            PoseTournamentBot(actorIndex,actor);
        const auto gunPoint = actorIndex==0 ? PlayerGunPoint(camera) :
            TournamentGunPoint(actor,game.Bots[actorIndex].Character);
        const bool gunVisible = game.Ready && actor.Alive() && actor.Gun==kind;
        TournamentFxPose(props.Gun,gunPoint,dir,gunVisible,true);
        TournamentFxPose(props.Rail,gunPoint,dir,gunVisible);
        TournamentFxPose(props.Mark,actor.Feet+FWalkPoint{0.f,2.04f,0.f},{0.f,0.f,1.f},
            game.Ready && match.Rules.Teams && actor.Alive());
    }
    for (unsigned slot=0; slot<game.Effects.size(); ++slot)
    {
        const auto& shot = match.Shots[slot];
        const auto& props = game.Effects[slot];
        const unsigned kind = slot%2;
        const auto flight = shot.To-shot.From;
        const auto beam = tour::Unit(flight);
        const float distance = tour::Length(flight);
        const float duration = distance/tour::Weapons[kind].BoltSpeed;
        const bool effect = game.Ready && shot.Age>=0.f;
        TournamentFxPose(props.Flash,shot.From,beam,effect && shot.Age<.033f);
        TournamentFxPose(props.Bolt,shot.From+beam*(shot.Age*tour::Weapons[kind].BoltSpeed),beam,
            effect && shot.Age<duration && distance>.50f);
        TournamentFxPose(props.Impact,shot.To-beam*.065f,beam,
            effect && shot.Impact && shot.Age>=duration && shot.Age<duration+(shot.Frag ? .21f : .11f));
    }
}
