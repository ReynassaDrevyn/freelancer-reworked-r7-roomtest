// Shared with the stock-interior entry point in rhino_bridge.cpp.
// All Refit floor and obstacle coordinates use (+native X, forward, up).
namespace refit
{
using namespace rhino_refit;

enum Part : unsigned
{
    Canopy, Surround, Liners, CargoLift, CargoGate, AftLift, ForeLift, StepLift,
    OuterPort, OuterStarboard, InnerPort, InnerStarboard, PartCount
};

constexpr const char* DeckPaths[]{
    "cockpits\\liberty\\models\\refit_deck1.3db",
    "cockpits\\liberty\\models\\refit_deck2.3db",
    "cockpits\\liberty\\models\\refit_deck3.3db",
    "cockpits\\liberty\\models\\refit_deck4.3db"
};
constexpr const char* PartPaths[]{
    "cockpits\\liberty\\models\\refit_canopy.3db",
    "cockpits\\liberty\\models\\refit_surround.3db",
    "cockpits\\liberty\\models\\refit_liners.3db",
    "cockpits\\liberty\\models\\refit_car.3db",
    "cockpits\\liberty\\models\\refit_gate.3db",
    "cockpits\\liberty\\models\\refit_aft_lift.3db",
    "cockpits\\liberty\\models\\refit_fore_lift.3db",
    "cockpits\\liberty\\models\\refit_step.3db",
    "cockpits\\liberty\\models\\refit_outer_leaf.3db",
    "cockpits\\liberty\\models\\refit_outer_leaf.3db",
    "cockpits\\liberty\\models\\refit_inner_leaf.3db",
    "cockpits\\liberty\\models\\refit_inner_leaf.3db"
};

struct ArtSet
{
    FClientMeshHolder decks[std::size(DeckPaths)];
    FClientMeshHolder part[PartCount];
    FClientMeshHolder tread[RampCount];
    FClientMeshHolder guard[RampCount][2];
    NativeRhinoView roof;
    NativeRhinoView doors;
    NativeRhinoView keel;
} Art;

State Walk;

void Release()
{
    for (auto& item : Art.decks)
        ClientMeshHolderRelease(&item);
    for (auto& item : Art.part)
        ClientMeshHolderRelease(&item);
    for (auto& item : Art.tread)
        ClientMeshHolderRelease(&item);
    for (auto& stage : Art.guard)
        for (auto& rail : stage)
            ClientMeshHolderRelease(&rail);
    for (auto* view : {&Art.roof,&Art.doors,&Art.keel})
    {
        ClientMeshHolderRelease(&view->mesh);
        std::fill(std::begin(view->doors),std::end(view->doors),nullptr);
    }
    Walk={};
}

bool Load()
{
    for (unsigned i=0;i<std::size(DeckPaths);++i)
        if (!LoadDeckModel(Art.decks[i],DeckPaths[i]))
            return false;
    for (unsigned i=0;i<PartCount;++i)
        if (!LoadDeckModel(Art.part[i],PartPaths[i]))
            return false;
    for (unsigned i=0;i<RampCount;++i)
    {
        const char* path=i+1==RampCount ? "cockpits\\liberty\\models\\refit_ramp_tip.3db" :
                                             "cockpits\\liberty\\models\\refit_ramp_tread.3db";
        if (!LoadDeckModel(Art.tread[i],path))
            return false;
        for (auto& rail : Art.guard[i])
            if (!LoadDeckModel(rail,"cockpits\\liberty\\models\\refit_guard.3db"))
                return false;
    }
    return LoadNativeRhino(Art.roof,"cockpits\\liberty\\models\\refit_native_roof.cmp",true) &&
           LoadNativeRhino(Art.doors,"cockpits\\liberty\\models\\refit_native_doors.cmp",true) &&
           LoadNativeRhino(Art.keel,"cockpits\\liberty\\models\\refit_native_keel.cmp",false);
}

const char* Hint()
{
    if (Walk.seated)
        return "Stand up";
    switch (Walk.Find(-Bridge.pose.Position[0],Bridge.pose.Position[2]))
    {
    case Station::Aft: return "Aft crew lift";
    case Station::Forward: return "Forward crew lift";
    case Station::Step: return "Airlock step lift";
    case Station::BayDoors:
    case Station::Cargo:
    case Station::CargoCall:
        return Walk.CargoHint(Walk.Find(-Bridge.pose.Position[0],Bridge.pose.Position[2]));
    case Station::Airlock: return "Airlock control";
    case Station::Helm: return "Helm and pilot seat";
    default: return nullptr;
    }
}

void Enter()
{
    Walk={};
    Bridge.pose={};
    Bridge.pose.Position[2]=5.235f;
    Bridge.pose.Position[1]=BridgeFloor;
    Bridge.pose.Pitch=.035f;
    Bridge.bob=0.f;
    Bridge.stride=0.f;
    RhinoBridgeFocusLost();
}

void Present(const char* title,const char* message)
{
    player_ui::ShowApartmentConsole(title,message,{"Back"},
        [](unsigned) { player_ui::CloseApartmentConsole(); });
}

void UseLift(Lift lift,const rhino_refit::Rectangle& platform,float here,float there,Deck destination)
{
    if (!Walk.At(lift,here))
    {
        Walk.Start(lift,here,Walk.deck,false);
        return;
    }
    if (!In(platform,-Bridge.pose.Position[0],Bridge.pose.Position[2],BodyRadius))
    {
        Present("Crew lift","Step onto the platform and press E.");
        return;
    }
    Walk.Start(lift,there,destination,true);
}

void Use()
{
    if (Walk.seated)
    {
        Walk.seated=false;
        Bridge.pose.Pitch=.035f;
        return;
    }
    const float x=-Bridge.pose.Position[0], f=Bridge.pose.Position[2];
    switch (Walk.Find(x,f))
    {
    case Station::Aft:
        if (Walk.deck==Deck::Cargo)
            UseLift(Lift::Aft,AftCar,CargoFloor,CrewFloor,Deck::Quarters);
        else
            UseLift(Lift::Aft,AftCar,CrewFloor,CargoFloor,Deck::Cargo);
        break;
    case Station::Forward:
        if (Walk.deck==Deck::Bridge)
            UseLift(Lift::Forward,ForeCar,BridgeFloor,CrewFloor,Deck::Quarters);
        else
            UseLift(Lift::Forward,ForeCar,CrewFloor,BridgeFloor,Deck::Bridge);
        break;
    case Station::Step:
        UseLift(Lift::Step,StepCar,ServiceFloor,Sill,Deck::Airlock);
        break;
    case Station::BayDoors:
    case Station::Cargo:
    case Station::CargoCall:
        Walk.UseCargo(Walk.Find(x,f));
        break;
    case Station::Airlock:
        player_ui::ShowApartmentConsole("Airlock Control",
            Walk.RampReady()?"Ramp deployed.":(Walk.air==0.f?"Chamber sealed.":"Airlock cycling."),
            {Walk.deployRamp?"Retract ramp and seal":"Cycle and deploy ramp","Return to utility","Back"},
            [](unsigned i) {
                player_ui::CloseApartmentConsole();
                if (i==0)
                    Walk.deployRamp=!Walk.deployRamp;
                if (i==1)
                {
                    if (Walk.air>0.f || Walk.deployRamp)
                        Present("Airlock Control","Retract the ramp and wait for the chamber to seal.");
                    else
                        UseLift(Lift::Step,StepCar,Sill,ServiceFloor,Deck::Utility);
                }
            });
        break;
    case Station::Helm:
        player_ui::ShowApartmentConsole("Rhino Refit Helm","Pilot seat and flight controls.",
            {"Sit in pilot seat","Flight controls","Back"},[](unsigned i) {
                player_ui::CloseApartmentConsole();
                if (i==0)
                {
                    Walk.seated=true;
                    Bridge.pose.Yaw=Bridge.pose.CameraYaw=Bridge.pose.Pitch=0.f;
                    Bridge.bob=0.f;
                }
                else if (i==1)
                    ShowHelm();
            });
        break;
    default:
        break;
    }
}

bool Step(float forward,float strafe,float dt,bool running)
{
    Walk.Tick(dt);
    if (Walk.move.active || Walk.seated)
        return false;
    FBaseWalkPose next=Bridge.pose;
    if (!next.Step(forward,strafe,running,dt))
        return false;
    const float startX=-Bridge.pose.Position[0],startF=Bridge.pose.Position[2];
    float x=startX, f=startF;
    const float dx=-next.Position[0]-x, df=next.Position[2]-f;
    const int steps=std::max(1,int(std::ceil(std::hypot(dx,df)/.048f)));
    const bool onCar=Walk.deck==Deck::Cargo && In(CargoCar,x,f);
    for (int i=0;i<steps;++i)
    {
        if (Fits(Walk,x+dx/steps,f,onCar))
            x+=dx/steps;
        if (Fits(Walk,x,f+df/steps,onCar))
            f+=df/steps;
        Walk.FollowStair(x,f);
    }
    Bridge.pose.Position[0]=-x;
    Bridge.pose.Position[2]=f;
    return x!=startX || f!=startF;
}

void SetEye(float* local)
{
    if (Walk.seated)
    {
        local[9]=0.f;
        local[10]=3.f;
        local[11]=10.f;
        return;
    }
    local[10]=Walk.Floor(-Bridge.pose.Position[0],Bridge.pose.Position[2])+EyeHeight+Bridge.bob;
}

void DrawAt(FClientMeshHolder& item,FSpaceCamera& cabin,float x=0.f,float y=0.f,float f=0.f,
            float scaleX=1.f,float scaleY=1.f,float pitch=0.f)
{
    const float s=std::sin(pitch), c=std::cos(pitch);
    const float orientation[]{-scaleX,0.f,0.f, 0.f,c*scaleY,s, 0.f,s*scaleY,-c};
    const float position[]{-x,y,f};
    ClientMeshHolderSetOrientation(&item,orientation);
    ClientMeshHolderSetPosition(&item,position);
    ClientMeshHolderUpdate(&item);
    ClientMeshHolderRender(&item,&cabin,0x100);
}

void DrawNative(FSpaceCamera& camera,NativeRhinoView& hull,float progress)
{
    const float angle=progress*1.5707963268f;
    for (auto* child : hull.doors)
        if (child)
            DALib::Engine->SetJointParams(child,0,&angle);
    DrawAt(hull.mesh,camera);
}

void DrawAirlock(FSpaceCamera& camera)
{
    const float frame=RampFrame(Walk.air);
    const float outer=Outer(frame);
    const float inner=1.f-Isolation(frame);
    if (outer>0.f)
    {
        DrawNative(camera,Art.keel,0.f);
        DrawAt(Art.part[Surround],camera);
    }
    for (unsigned i=0;i<2;++i)
    {
        const float side=i==0?-1.f:1.f;
        if (outer<.999f)
            DrawAt(Art.part[OuterPort+i],camera,
                   side*(.357f+.383f*outer),Sill,Keel-.019f,1.f-outer);
        if (inner<.999f)
            DrawAt(Art.part[InnerPort+i],camera,
                   side*(.302f+.291f*inner),-2.76f,0.f,1.f-inner);
    }
    const float rails=Guards(frame);
    for (unsigned i=0;i<RampCount;++i)
    {
        const auto part=RampPosition(i,frame);
        DrawAt(Art.tread[i],camera,part.x,part.y,part.f,1.f,1.f,RampPitch*Settle(frame));
        for (unsigned side=0;side<2;++side)
        {
            const float sign=side==0?-1.f:1.f;
            DrawAt(Art.guard[i][side],camera,sign*(.678f+((i==0?.687f:.778f)-.678f)*rails),
                   part.y,part.f,1.f,.02f+.98f*rails);
        }
    }
}

void Draw(FSpaceCamera& cabin)
{
    // The open lift wells expose adjacent decks even while their cars are parked.
    DrawAt(Art.part[Liners],cabin);
    DrawAt(Art.part[Canopy],cabin);
    const float x=-Bridge.pose.Position[0], f=Bridge.pose.Position[2];
    const bool roof=Walk.deck==Deck::Cargo && In(CargoCar,x,f) &&
        Walk.cargo+EyeHeight>CargoTravel+.14f;
    DrawNative(cabin,roof?Art.roof:Art.doors,Walk.doors);
    DrawAt(Art.part[CargoLift],cabin,0.f,CargoFloor+Walk.cargo);
    if (!Walk.CargoAtDeck())
        DrawAt(Art.part[CargoGate],cabin,0.f,CargoFloor);
    for (auto& deck : Art.decks)
        DrawAt(deck,cabin);
    DrawAt(Art.part[AftLift],cabin,0.f,Walk.Car(Lift::Aft));
    DrawAt(Art.part[ForeLift],cabin,0.f,Walk.Car(Lift::Forward));
    DrawAt(Art.part[StepLift],cabin,0.f,Walk.Car(Lift::Step));
    if (Walk.deck==Deck::Quarters || Walk.deck==Deck::Utility || Walk.deck==Deck::Airlock)
        DrawAirlock(cabin);
}
}
