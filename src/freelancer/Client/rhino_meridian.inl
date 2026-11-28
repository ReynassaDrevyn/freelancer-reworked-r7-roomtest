// Included in rhino_bridge.cpp after the shared cabin rendering helpers.
namespace meridian
{
using namespace rhino_meridian;

constexpr const char* DeckNames[]{"01 Cockpit","02 Cargo Bay","03 Crew Quarters","04 Operations and Engineering"};
constexpr const char* DeckPaths[]{
    "cockpits\\liberty\\models\\meridian_cockpit.3db",
    "cockpits\\liberty\\models\\meridian_cargo.3db",
    "cockpits\\liberty\\models\\meridian_crew.3db",
    "cockpits\\liberty\\models\\meridian_operations.3db"
};
FClientMeshHolder Decks[DeckCount];
FClientMeshHolder Canopy, Platform, CargoExterior;
FClientMeshHolder Rotors[2];
NativeRhinoView CargoDoors;
CargoState Freight;
Deck CurrentDeck=Cockpit;
FSpaceCamera* FlightCamera=nullptr;
unsigned FlightShip=0;
float MachineAngle=0.f;
float ProjectionAngle=0.f;

Hologram Projection;
void* TargetInstance=nullptr;
unsigned TargetId=0;

bool LoadDeck(Deck deck)
{
    if (!LoadDeckModel(Decks[deck],DeckPaths[deck]))
        return false;
    switch (deck)
    {
    case Cockpit:
        return LoadDeckModel(Canopy,"cockpits\\liberty\\models\\meridian_canopy.3db");
    case Cargo:
        return LoadDeckModel(CargoExterior,"cockpits\\liberty\\models\\meridian_cargo_shell.3db") &&
               LoadNativeRhino(CargoDoors,"cockpits\\liberty\\models\\refit_native_doors.cmp",true) &&
               LoadDeckModel(Platform,"cockpits\\liberty\\models\\meridian_platform.3db");
    case Operations:
        for (auto& rotor : Rotors)
            if (!LoadDeckModel(rotor,"cockpits\\liberty\\models\\meridian_rotor.3db"))
                return false;
        return true;
    default:
        return true;
    }
}

void Release()
{
    for (auto& model : Decks)
        ClientMeshHolderRelease(&model);
    for (auto& rotor : Rotors)
        ClientMeshHolderRelease(&rotor);
    for (auto* part : {&Canopy,&Platform,&CargoExterior})
        ClientMeshHolderRelease(part);
    ClientMeshHolderRelease(&CargoDoors.mesh);
    std::fill(std::begin(CargoDoors.doors),std::end(CargoDoors.doors),nullptr);
    Projection.Clear();
    Projection.Textured=false;
    TargetId=0;
    TargetInstance=nullptr;
    FlightCamera=nullptr;
    FlightShip=0;
    Freight={};
    MachineAngle=ProjectionAngle=0.f;
}

void Enter(Deck deck=Cockpit,bool atSeat=false)
{
    CurrentDeck=deck;
    Bridge.pose={};
    Bridge.pose.Position[2]=atSeat ? StandForward : LiftDoorForward[deck]+.41f;
    Bridge.pose.Position[1]=DeckFloor[deck];
    Bridge.pose.Pitch=.035f;
    Bridge.bob=Bridge.stride=0.f;
}

Control Nearby()
{
    return Find(CurrentDeck,-Bridge.pose.Position[0],Bridge.pose.Position[2],Freight);
}

const char* Hint()
{
    const auto control=Nearby();
    if (control==Control::LiftDoor)
        return "Select deck";
    if (control==Control::Pilot)
        return "Take pilot seat";
    if (control==Control::HoloTable)
        return Projection.Textured ? "Show target wireframe" : "Show textured target";
    return Freight.CargoHint(CargoStation(control));
}

void ShowLift()
{
    player_ui::ShowApartmentConsole("Deck Lift",DeckNames[CurrentDeck],
        {DeckNames[0],DeckNames[1],DeckNames[2],DeckNames[3],"Back"},[](unsigned choice) {
            player_ui::CloseApartmentConsole();
            if (choice>=DeckCount || choice==CurrentDeck)
                return;
            const auto deck=static_cast<Deck>(choice);
            if (LoadDeck(deck))
                Enter(deck);
            else
                player_ui::ShowApartmentConsole("Deck Lift","The deck could not be loaded.",{"Back"},
                    [](unsigned) { ShowLift(); });
        });
}

void Use()
{
    const auto control=Nearby();
    if (control==Control::LiftDoor)
        ShowLift();
    else if (control==Control::Pilot)
    {
        RhinoBridgeLeave(false);
        RequestSpaceCameraMode("first_person");
    }
    else if (control==Control::HoloTable)
        Projection.ToggleMode();
    else
        Freight.UseCargo(CargoStation(control));
}

bool Step(float forward,float strafe,float dt,bool running)
{
    if (CurrentDeck==Cargo)
        Freight.Tick(dt);
    if (CurrentDeck==Operations)
    {
        MachineAngle=std::fmod(MachineAngle+dt*3.5f,6.2831853f);
        ProjectionAngle=std::fmod(ProjectionAngle+dt*.39f,6.2831853f);
    }
    auto next=Bridge.pose;
    if (!next.Step(forward,strafe,running,dt))
        return false;
    auto* p=Bridge.pose.Position;
    const float oldX=p[0],oldF=p[2];
    const float dx=next.Position[0]-oldX,df=next.Position[2]-oldF;
    const int slices=std::max(1,static_cast<int>(std::ceil(std::hypot(dx,df)/.05f)));
    const bool riding=CurrentDeck==Cargo && OnCar(-oldX,oldF);
    for (int i=0;i<slices;++i)
    {
        const float x=p[0]+dx/slices,f=p[2]+df/slices;
        if (Fits(CurrentDeck,-x,p[2],Freight,riding))
            p[0]=x;
        if (Fits(CurrentDeck,-p[0],f,Freight,riding))
            p[2]=f;
    }
    return oldX!=p[0] || oldF!=p[2];
}

void SetEye(float* local)
{
    const float height=CurrentDeck==Cargo && OnCar(-local[9],local[11]) ? Freight.cargo : 0.f;
    local[10]=DeckFloor[CurrentDeck]+Eye+height+Bridge.bob;
}

void SetProjectedTarget()
{
    auto* const ship=static_cast<CShip*>(GetPlayerShipObject());
    auto* const target=ship ? ship->get_target() : nullptr;
    const unsigned id=target ? target->get_id() : 0;
    auto* const local=id ? ClientObjDb_FindObject(id,0) : nullptr;
    void* const instance=local ? reinterpret_cast<void*>(static_cast<std::intptr_t>(local->get_index())) : nullptr;
    if (id==TargetId && instance==TargetInstance)
        return;
    TargetId=id;
    TargetInstance=instance;
    Projection.Build(instance);
}

void DrawProjection(FSpaceCamera& cabin)
{
    SetProjectedTarget();
    Projection.Draw(&cabin,ProjectionAngle,TargetInstance);
}

void DrawCockpit(FSpaceCamera& cabin)
{
    CabinLighting lighting(Cockpit);
    refit::DrawAt(Decks[Cockpit],cabin);
    refit::DrawAt(Canopy,cabin);
    DALib::MaterialBatcher->FlushAll(1);
    Win3DApplyCamera(&cabin);
    hauler::DrawDisplays();
}

void Draw(FSpaceCamera& cabin)
{
    if (CurrentDeck==Cockpit)
    {
        DrawCockpit(cabin);
        return;
    }
    CabinLighting lighting(CurrentDeck);
    if (CurrentDeck==Cargo)
    {
        refit::DrawAt(CargoExterior,cabin);
        refit::DrawNative(cabin,CargoDoors,Freight.doors);
        refit::DrawAt(Platform,cabin,0.f,DeckFloor[Cargo]+Freight.cargo);
    }
    refit::DrawAt(Decks[CurrentDeck],cabin);
    if (CurrentDeck==Operations)
    {
        for (unsigned i=0;i<std::size(Rotors);++i)
        {
            const float x=i==0 ? -2.62f : 2.62f;
            auto& rotor=Rotors[i];
            const float a=x<0.f ? MachineAngle : -MachineAngle*1.27f;
            const float c=std::cos(a),s=std::sin(a);
            const float orientation[]{-c,-s,0.f, -s,c,0.f, 0.f,0.f,-1.f};
            const float position[]{-x,1.22f,-2.02f};
            ClientMeshHolderSetOrientation(&rotor,orientation);
            ClientMeshHolderSetPosition(&rotor,position);
            ClientMeshHolderUpdate(&rotor);
            ClientMeshHolderRender(&rotor,&cabin,0x100);
        }
    }
    DALib::MaterialBatcher->FlushAll(1);
    if (CurrentDeck==Operations)
        DrawProjection(cabin);
}

bool FlightReady(FSpaceCamera* camera)
{
    return camera && camera==FlightCamera && camera==GetActiveSpaceCamera() &&
           FlightShip==GetPlayerShipId() && RhinoBridgeAssigned();
}

bool SelectFlightCamera(FSpaceCamera* camera,IObjRW* ship)
{
    FlightCamera=nullptr;
    if (!ship || ship!=Player() || camera!=GetActiveSpaceCamera() ||
        camera!=GetFirstPersonSpaceCamera() || !RhinoBridgeAssigned() || !LoadDeck(Cockpit))
        return false;
    float local[12],frame[12],world[12];
    hauler::ShipFrame(*ship,frame);
    hauler::ToLocalOrientation(camera->World,frame,local);
    local[9]=0.f;
    local[10]=SeatEye;
    local[11]=SeatForward;
    rhino_bridge::ToShipFrame(frame,local,world);
    std::memcpy(camera->WorldPos,world+9,3*sizeof(float));
    camera->bViewDirty=1;
    FlightCamera=camera;
    FlightShip=GetPlayerShipId();
    if (!UiOwnsInput())
        player_ui::SetWalkInteractionHint("Stand up");
    return true;
}

bool DrawFlight(FSpaceCamera* external)
{
    auto* const ship=Player();
    if (!ship || !FlightReady(external))
        return false;
    FSpaceCamera cabin;
    SpaceCameraConstruct(&cabin);
    SpaceCameraSetViewport(&cabin,external->GetViewport());
    SpaceCameraSetHalfFovX(&cabin,external->HalfFovXDeg);
    SpaceCameraSetNearFar(&cabin,.025f,43.f);
    float frame[12];
    hauler::ShipFrame(*ship,frame);
    hauler::ToLocalOrientation(external->World,frame,cabin.World);
    cabin.WorldPos[0]=0.f;
    cabin.WorldPos[1]=SeatEye;
    cabin.WorldPos[2]=SeatForward;
    cabin.bViewDirty=1;

    unsigned char oldAmbient[3];
    EngineLightGetAmbientRgbBytes(oldAmbient);
    EngineLightClearRegisteredList();
    const unsigned char ambient[]{218,226,230};
    EngineLightSetAmbientRgbBytes(ambient);
    Win3DApplyCamera(&cabin);
    DALib::Pipeline->SetDepthRange(.75f,1.f);
    DrawCockpit(cabin);
    DALib::Pipeline->SetDepthRange(0.f,.75f);
    EngineLightSetAmbientRgbBytes(oldAmbient);
    Win3DApplyCamera(external);
    return true;
}
}

