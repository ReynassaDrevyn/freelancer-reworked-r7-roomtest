// Runtime specific to the isolated Liberty State Building Walk Mode room.
struct LibertyBuilding
{
    struct Storey
    {
        int Level = -1;
        FWalkRoomCollision Collision;
        std::vector<std::unique_ptr<FObjectProp>> Parts;
    };
    FRoomRuntime* Room = nullptr;
    liberty::Lift Lift;
    std::array<Storey, 9> Storeys;
    std::vector<std::unique_ptr<FObjectProp>> Exterior;
    std::unique_ptr<FObjectProp> Car, CarLeft, CarRight;
    std::array<std::array<std::unique_ptr<FObjectProp>,2>,3> Doors;
    FWalkRoomCollision Cabin, DiningDeckCollision;
    std::unique_ptr<FObjectProp> DiningDeck;
    float DiningAngle = 0;
    std::size_t StaticSize = 0;
    int Center = -1;
    int MenuGroup = -1;
    bool MenuOpen = false;
    bool FirstPerson = false;
    bool FreeCamera = false;
    bool FreeUp = false;
    bool FreeDown = false;
    FBaseWalkPose FreeView;

    bool Ready = false;
} G_Liberty;

bool InLiberty()
{
    const unsigned Base = GetClientLocationCurrentBase();
    return SinglePlayer() && Base == CreateID("Li01_01_Base") &&
        GetClientLocationCurrentRoom() == MakeLocationID(Base, "LibertyState");
}

std::unique_ptr<FObjectProp> LibertyProp(FRoomRuntime* Room, const char* Name, float Height = 0)
{
    FPropData Data;
    Data.Name = Data.Template = Name;
    Data.Type = 0;
    Data.Pos.y = Height;
    auto Prop = std::make_unique<FObjectProp>(Room, Data);
    if (Prop->GetEngineInstance() == reinterpret_cast<void*>(static_cast<intptr_t>(-1)))
        return {};
    Prop->bNoUpdate = 1;
    Prop->bFog = 0;
    return Prop;
}

void LibertyPose(FObjectProp* Prop, float X, float Height, float Z = 0)
{
    if (!Prop)
        return;
    void* const Instance = Prop->GetEngineInstance();
    float Pos[] = {X, Height, Z};
    DALib::Engine->SetInstancePosition(Instance, Pos);
    DALib::Engine->UpdateInstance(Instance, 0, nullptr);
}

bool LibertyPartPresent(const char* Name)
{
    char Path[MAX_PATH];
    sprintf_s(Path, "..\\DATA\\BASES\\LIBERTY\\LSB\\%s.3db", Name);
    return GetFileAttributesA(Path) != INVALID_FILE_ATTRIBUTES;
}

bool LoadLibertyStorey(LibertyBuilding::Storey& Slot, int Level)
{
    const float Height = liberty::Datums[Level];
    char Name[32], Path[MAX_PATH];
    sprintf_s(Name,"mx_lsb_%03d",Level);
    sprintf_s(Path,"..\\DATA_EXTRA\\LSB\\%s.wcol",Name);
    LibertyBuilding::Storey Next;
    if (!Next.Collision.Load(Path))
        return false;
    Next.Level = Level;
    auto Floor = LibertyProp(G_Liberty.Room,Name,Height);
    if (!Floor)
        return false;
    Next.Parts.push_back(std::move(Floor));
    for (int Part = 1; Part < 16; ++Part)
    {
        sprintf_s(Name,"mx_lsb_%03d_%d",Level,Part);
        if (!LibertyPartPresent(Name))
            break;
        auto Model = LibertyProp(G_Liberty.Room,Name,Height);
        if (!Model)
            return false;
        Next.Parts.push_back(std::move(Model));
    }
    Slot = std::move(Next);
    return true;
}

int LibertyLevel(float Height)
{
    const auto* End = liberty::Datums + 102;
    return static_cast<int>(std::upper_bound(liberty::Datums,End,Height+.06f)-liberty::Datums)-1;
}

bool LibertyPlaceFloors(int Center, int Destination = -1)
{
    auto& B = G_Liberty;
    const int Low = std::max(0,Center-1), High = std::min(101,Center+1);
    const auto& Eye = B.FreeView.Position;
    const int CameraLevel = B.FreeCamera && std::max(std::abs(Eye[0]),std::abs(Eye[2])) < 45.f
        ? std::clamp(LibertyLevel(Eye[1]+1.35f),0,101) : -1;
    auto Needed = [=](int Level) {
        return (Level >= Low && Level <= High) || Level == Destination ||
            (CameraLevel >= 0 && std::abs(Level-CameraLevel) <= 1) ||
            (Destination > 0 && Level == Destination-1) ||
            (Destination >= 0 && Destination < 101 && Level == Destination+1);
    };
    for (auto& Slot : B.Storeys)
        if (Slot.Level >= 0 && !Needed(Slot.Level))
            Slot = {};
    const auto Load = [&](int Level) {
        if (Level < 0 || Level > 101)
            return true;
        for (const auto& Slot : B.Storeys)
            if (Slot.Level == Level)
                return true;
        for (auto& Slot : B.Storeys)
            if (Slot.Level < 0)
                return LoadLibertyStorey(Slot, Level);
        return false;
    };
    for (int Level = Low; Level <= High; ++Level)
        if (!Load(Level))
            return false;
    if (Destination >= 0 && (!Load(Destination-1) || !Load(Destination) || !Load(Destination+1)))
        return false;
    if (CameraLevel >= 0 && (!Load(CameraLevel-1) || !Load(CameraLevel) || !Load(CameraLevel+1)))
        return false;
    if (B.Center == Center)
        return true;
    G_WalkCollision.Clear();
    for (const auto& Slot : B.Storeys)
        if (Slot.Level >= Low && Slot.Level <= High)
            G_WalkCollision.Append(Slot.Collision);
    B.StaticSize = G_WalkCollision.Size();
    B.Center = Center;
    return true;
}

void AddLibertyGate(float Height, float Open, float Z)
{
    for (int Sign : {-1,1})
    {
        const float Edge = -.5f + Sign * Open * .83f;
        const float Outer = Edge + Sign * .81f;
        G_WalkCollision.AddQuad({Edge,Height,Z},{Outer,Height,Z},
            {Outer,Height+2.26f,Z},{Edge,Height+2.26f,Z});
    }
}

void UpdateLibertyDoors()
{
    auto& B = G_Liberty;
    const auto& Lift = B.Lift;
    G_WalkCollision.Truncate(B.StaticSize);
    G_WalkCollision.AppendTranslated(B.Cabin,{0,Lift.Height,0});
    LibertyPose(B.Car.get(),0,Lift.Height);
    LibertyPose(B.CarLeft.get(),-.83f*Lift.Door,Lift.Height,-.092f);
    LibertyPose(B.CarRight.get(),.83f*Lift.Door,Lift.Height,-.092f);
    AddLibertyGate(Lift.Height,Lift.Door,9.903f);
    for (int I=0; I<3; ++I)
    {
        const int Floor = B.Center+I-1;
        const bool Valid = Floor >= 0 && Floor < 102;
        const float Y = Valid ? liberty::Datums[Floor] : -200.f;
        const float Open = Valid && Lift.Serves(Floor) ? Lift.Door : 0.f;
        LibertyPose(B.Doors[I][0].get(),-.83f*Open,Y);
        LibertyPose(B.Doors[I][1].get(),.83f*Open,Y);
        if (Valid)
            AddLibertyGate(Y,Open,9.996f);
    }
}

bool AttachLiberty(FRoomRuntime* Room)
{
    auto& B = G_Liberty;
    B.Room = Room;
    B.Car = LibertyProp(Room,"mx_lsb_car");
    B.CarLeft = LibertyProp(Room,"mx_lsb_left");
    B.CarRight = LibertyProp(Room,"mx_lsb_right");
    if (!B.Car || !B.CarLeft || !B.CarRight)
        return false;
    for (auto& Pair : B.Doors)
    {
        Pair[0] = LibertyProp(Room,"mx_lsb_left");
        Pair[1] = LibertyProp(Room,"mx_lsb_right");
        if (!Pair[0] || !Pair[1])
            return false;
    }
    auto Shaft = LibertyProp(Room,"mx_lsb_shaft");
    if (!Shaft)
        return false;
    B.Exterior.push_back(std::move(Shaft));
    for (int Band=0; Band<5; ++Band)
    {
        for (int Part=0; Part<16; ++Part)
        {
            char Name[48];
            sprintf_s(Name,"mx_lsb_facade_%d_%d",Band,Part);
            if (!LibertyPartPresent(Name))
                break;
            auto Model = LibertyProp(Room,Name);
            if (!Model)
                return false;
            B.Exterior.push_back(std::move(Model));
        }
    }
    B.DiningDeck = LibertyProp(Room,"mx_lsb_rotunda",liberty::Datums[80]);
    if (!B.DiningDeck || !B.DiningDeckCollision.Load("..\\DATA_EXTRA\\LSB\\mx_lsb_rotunda.wcol"))
        return false;
    LibertyPose(B.DiningDeck.get(),0,liberty::Datums[80],24);
    if (!B.Cabin.Load("..\\DATA_EXTRA\\LSB\\mx_lsb_car.wcol") || !LibertyPlaceFloors(0))
        return false;
    UpdateLibertyDoors();
    B.Ready = true;
    return true;
}

void LeaveLiberty()
{
    if (G_Liberty.MenuOpen)
        player_ui::CloseApartmentConsole();
    player_ui::SetWalkInteractionHint(nullptr);
    G_Liberty = {};
}

bool LibertyInside()
{
    auto const& B = G_Liberty;
    const auto* Pos = G_BaseWalk.Pose.Position;
    return std::abs(Pos[1]-B.Lift.Height)<.18f && Pos[0]>-2.20f && Pos[0]<1.20f &&
        Pos[2]>3.72f && Pos[2]<9.62f;
}

bool LibertyAtCall()
{
    const auto* Pos = G_BaseWalk.Pose.Position;
    return std::abs(Pos[0]-.62f)<2.0f && Pos[2]>=10.08f && Pos[2]<12.04f &&
        !G_BaseWalk.Jump.Airborne;
}

void LibertyMenu();

void LibertySelect(unsigned Choice)
{
    auto& B = G_Liberty;
    if (!LibertyInside() || !B.Ready || (B.MenuGroup < 0 && Choice >= 6))
    {
        player_ui::CloseApartmentConsole();
        B.MenuOpen = false;
        return;
    }
    if (B.MenuGroup < 0)
        B.MenuGroup = static_cast<int>(Choice);
    else
    {
        const unsigned Count = B.MenuGroup == 5 ? 2 : 20;
        if (Choice >= Count)
            B.MenuGroup = -1;
        else
        {
            const int Stop = B.MenuGroup * 20 + static_cast<int>(Choice);
            if (Stop == static_cast<int>(B.Lift.Level) ||
                (LibertyPlaceFloors(B.Center, Stop) && B.Lift.Request(Stop)))
            {
                player_ui::CloseApartmentConsole();
                B.MenuOpen = false;
                return;
            }
        }
    }
    LibertyMenu();
}

void LibertyMenu()
{
    auto& B = G_Liberty;
    if (B.MenuGroup < 0)
    {
        B.MenuOpen = player_ui::ShowApartmentConsole("Liberty State Building","Select a floor range",
            {"00-19","20-39","40-59","60-79","80-99","100 and roof","Close"},LibertySelect);
        return;
    }
    const int First = B.MenuGroup * 20;
    const int Count = B.MenuGroup == 5 ? 2 : 20;
    const auto Begin = liberty::FloorNames + First;
    std::vector<std::string> Stops(Begin,Begin+Count);
    B.MenuOpen = player_ui::ShowScrollableApartmentChoices("Passenger elevator","Select a stop",Stops,LibertySelect);
}

void UseLiberty()
{
    auto& B = G_Liberty;
    if (!B.Ready)
        return;
    if (LibertyInside() && B.Lift.State == liberty::Phase::Open && !G_BaseWalk.Jump.Airborne)
    {
        ReleaseLook();
        B.MenuGroup = -1;
        LibertyMenu();
    }
    else if (LibertyAtCall())
    {
        const int Floor = std::max(0,LibertyLevel(G_BaseWalk.Pose.Position[1]));
        B.Lift.Request(Floor);
    }
}

void TickLibertyDiningDeck(float Dt)
{
    auto& B = G_Liberty;
    const FWalkPoint Origin{0,liberty::Datums[80],24};
    auto& Pose = G_BaseWalk.Pose;
    auto* Pos = Pose.Position;
    const FWalkPoint Local{Pos[0]-Origin.X,Pos[1]-Origin.Y,Pos[2]-Origin.Z};
    if (std::abs(B.Center-80)>1)
        return;
    const float Rotation = !IsClientServerTickPaused() && !player_ui::CapturesInput() ? .046f*Dt : 0.f;
    B.DiningAngle = std::remainder(B.DiningAngle+Rotation,6.283185307f);
    if (std::abs(Local.Y-.074f)<.055f && std::hypot(Local.X,Local.Z)<5.98f)
    {
        const auto New = FWalkRoomCollision::RotateAroundUp(Local,Rotation)+Origin;
        Pos[0] = New.X;
        Pos[2] = New.Z;
        Pose.Yaw += Rotation;
        Pose.CameraYaw += Rotation;
    }
    const float C=std::cos(B.DiningAngle), S=std::sin(B.DiningAngle);
    float Transform[]{C,0,-S,0,1,0,S,0,C,Origin.X,Origin.Y,Origin.Z};
    void* const Instance = B.DiningDeck->GetEngineInstance();
    DALib::Engine->SetInstanceMatrix(Instance,Transform);
    DALib::Engine->UpdateInstance(Instance,0,nullptr);
    G_WalkCollision.AppendYawed(B.DiningDeckCollision,Origin,B.DiningAngle);
}


void TickLiberty(float Dt)
{
    auto& B = G_Liberty;
    auto* Pos = G_BaseWalk.Pose.Position;
    auto& Lift = B.Lift;
    if (!B.Ready)
        return;
    const float Was = Lift.Height;
    const bool AtDoor = Pos[0]>-1.44f && Pos[0]<.43f && Pos[2]>9.61f && Pos[2]<10.22f &&
        std::abs(Pos[1]-Was)<.40f;
    const bool Inside = LibertyInside();
    if (!IsClientServerTickPaused() && !player_ui::CapturesInput())
        Lift.Tick(Dt,liberty::Datums,Inside,AtDoor);
    if (Lift.Rider && Lift.Height != Was)
    {
        Pos[1] += Lift.Height-Was;
        G_BaseWalk.Jump = {};
    }
    int Level = std::clamp(LibertyLevel(Pos[1]),0,101);
    if (Lift.Rider && Lift.State==liberty::Phase::Moving)
        Level = B.Center;
    const int Target = Lift.Rider || Lift.State==liberty::Phase::Closing ?
        static_cast<int>(Lift.Target) : -1;
    if (LibertyPlaceFloors(Level,Target))
    {
        UpdateLibertyDoors();
        TickLibertyDiningDeck(Dt);
    }
    else
        B.Ready = false;
}

void LibertyToggleFreeCamera()
{
    auto& B = G_Liberty;
    if (!B.Ready || G_BaseWalk.Jump.Airborne)
        return;
    if (!B.FreeCamera)
    {
        B.FreeView = G_BaseWalk.Pose;
        B.FreeView.Position[1] += .28f;
    }
    B.FreeCamera = !B.FreeCamera;
    B.FreeUp = B.FreeDown = false;
    G_BaseWalk.VelocityX = G_BaseWalk.VelocityZ = 0;
}

void TickLibertyFreeCamera(float Dt, bool HasInput)
{
    if (!HasInput)
        return;
    auto& B = G_Liberty;
    auto& View = B.FreeView;
    const auto& Keys = G_BaseWalk.bKeys;
    const float Forward = static_cast<float>(Keys[0])-Keys[1];
    const float Strafe = static_cast<float>(Keys[3])-Keys[2];
    const float Rise = static_cast<float>(B.FreeUp)-B.FreeDown;
    const float Scale = Dt*(Keys[4] ? 66.f : 13.f) /
        std::max(1.f,std::sqrt(Forward*Forward+Strafe*Strafe+Rise*Rise));
    const float Sin = std::sin(View.CameraYaw), Cos = std::cos(View.CameraYaw);
    const float Pitch = std::cos(View.Pitch);
    View.Position[0] = std::clamp(View.Position[0]+Scale*(Sin*Forward*Pitch-Cos*Strafe),-990.f,990.f);
    View.Position[2] = std::clamp(View.Position[2]+Scale*(Cos*Forward*Pitch+Sin*Strafe),-990.f,990.f);
    View.Position[1] = std::clamp(View.Position[1]+Scale*(Rise-std::sin(View.Pitch)*Forward),
                                 -3.f,liberty::Datums[101]+225.f);
}

void LibertyHint(bool CanUse)
{
    if (!G_Liberty.Ready)
    {
        player_ui::SetWalkInteractionHint(nullptr);
        return;
    }
    if (!CanUse)
        player_ui::SetWalkInteractionHint(nullptr);
    else if (LibertyInside() && G_Liberty.Lift.State == liberty::Phase::Open)
        player_ui::SetWalkInteractionHint("Select elevator floor");
    else if (LibertyAtCall() && G_Liberty.Lift.State == liberty::Phase::Open)
        player_ui::SetWalkInteractionHint(LibertyLevel(G_BaseWalk.Pose.Position[1]) ==
            static_cast<int>(G_Liberty.Lift.Level) ? "Elevator at this level" : "Call elevator");
    else
        player_ui::SetWalkInteractionHint(nullptr);
}

