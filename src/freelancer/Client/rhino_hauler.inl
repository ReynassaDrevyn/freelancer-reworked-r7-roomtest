// Within rhino_bridge.cpp's private scope.
namespace hauler
{
using namespace rhino_hauler;
enum Model : unsigned { Cargo, Cockpit, Canopy };
constexpr const char* Paths[]{
    "cockpits\\liberty\\models\\hauler_cargo.3db",
    "cockpits\\liberty\\models\\hauler_cockpit.3db",
    "cockpits\\liberty\\models\\hauler_canopy.3db"
};
FClientMeshHolder Models[std::size(Paths)];
FSpaceCamera* FlightCamera = nullptr;
unsigned FlightShip = 0;

bool Load()
{
    for (unsigned i=0; i<std::size(Paths); ++i)
        if (!LoadDeckModel(Models[i],Paths[i]))
            return false;
    return true;
}

void Release()
{
    FlightCamera = nullptr;
    FlightShip = 0;
    for (auto& model : Models)
        ClientMeshHolderRelease(&model);
}

void Enter()
{
    Bridge.pose = {};
    Bridge.pose.Position[1] = Floor;
    Bridge.pose.Position[2] = SpawnForward;
    Bridge.pose.Pitch = .035f;
    Bridge.bob = 0.f;
    Bridge.stride = 0.f;
}

bool Step(float forward,float strafe,float dt,bool running)
{
    auto candidate=Bridge.pose;
    if (!candidate.Step(forward,strafe,running,dt))
        return false;
    const float x=candidate.Position[0], f=candidate.Position[2];
    float* position=Bridge.pose.Position;
    if (Fits(x,position[2]))
        position[0]=x;
    if (Fits(position[0],f))
        position[2]=f;
    return true;
}

const char* Hint()
{
    return Bridge.pose.Position[2]>=HelmApproach ? "Take pilot seat" : nullptr;
}

void Quad(float x0,float x1,float y,float height,const unsigned* rgb)
{
    Win3DColor3ub(static_cast<unsigned char>(rgb[0]),static_cast<unsigned char>(rgb[1]),
                  static_cast<unsigned char>(rgb[2]));
    Win3DVertex3f(x0,y,ScreenForward);
    Win3DVertex3f(x1,y-height,ScreenForward);
    Win3DVertex3f(x1,y,ScreenForward);
    Win3DVertex3f(x0,y,ScreenForward);
    Win3DVertex3f(x0,y-height,ScreenForward);
    Win3DVertex3f(x1,y-height,ScreenForward);
}

void ScreenText(float x,float y,std::wstring_view text,float pixel,const unsigned* rgb)
{
    Win3DBegin(kWin3DTriangles);
    for (const wchar_t c : text)
    {
        const auto& glyph=RhinoGlyphs[(c>=32 && c<127) ? c-32 : '?' - 32];
        for (int row=0; row<12; ++row)
            for (int column=0; column<8; ++column)
                if (glyph[row] & (128 >> column))
                {
                    const float left=x-column*pixel;
                    Quad(left,left-pixel,y-row*pixel,pixel,rgb);
                }
        x-=pixel*8;
    }
    Win3DEnd();
}

void DrawDisplays()
{
    auto* const ship=static_cast<CShip*>(GetPlayerShipObject());
    if (!ship)
        return;
    const Vector velocity=ship->get_velocity();
    const float speed=ship->is_using_tradelane() ? ship->get_tradelane_speed() :
        std::sqrt(velocity.x*velocity.x+velocity.y*velocity.y+velocity.z*velocity.z);
    float shieldMax=0.f, shieldNow=0.f;
    bool shieldActive=false;
    HudSampleShieldHitPoints(ship,&shieldMax,&shieldNow,&shieldActive);
    const auto mode=ship->is_using_tradelane() ? L"TRADE LANE" :
        ship->is_cruise_active() ? L"CRUISE" : L"STANDARD";
    const Telemetry data{speed,static_cast<float>(std::clamp(ship->get_relative_health(),0.,1.)),
        shieldMax>0.f ? std::clamp(shieldNow/shieldMax,0.f,1.f) : 0.f,
        static_cast<float>(std::max(0.,ship->get_cargo_hold_remaining())),
        shieldMax>0.f,CurrentSystemName(),mode};

    Win3DDisable(kWin3DTexture2D);
    Win3DDisable(kWin3DLightingCap);
    Instruments(data,ScreenText,[](float x0,float x1,float y,float h,const unsigned* rgb) {
        Win3DBegin(kWin3DTriangles);
        Quad(x0,x1,y,h,rgb);
        Win3DEnd();
    });
}

void Draw(FSpaceCamera& cabin)
{
    for (auto& model : Models)
        refit::DrawAt(model,cabin);
    Win3DApplyCamera(&cabin);
    DrawDisplays();
}

void ShipFrame(IObjRW& ship, float* out)
{
    const auto& frame=ship.get_transform();
    std::memcpy(out,&frame.Rotation.E[0][0],9*sizeof(float));
    const auto& pos=ship.get_position();
    out[9]=pos.x;
    out[10]=pos.y;
    out[11]=pos.z;
}

// Convert the ordinary first-person orientation into the local cabin camera. Preserve
// the game's flight look direction and roll while seating the eye at the shared model.
void ToLocalOrientation(const float* world,const float* ship,float* local)
{
    for (unsigned row=0; row<3; ++row)
    {
        const float sign=row==1 ? 1.f : -1.f;
        for (unsigned col=0; col<3; ++col)
            local[row*3+col]=sign*(ship[row]*world[col]+ship[row+3]*world[col+3]+ship[row+6]*world[col+6]);
    }
}

bool SelectFlightCamera(FSpaceCamera* camera,IObjRW* ship)
{
    FlightCamera=nullptr;
    if (!ship || ship!=Player() || camera!=GetActiveSpaceCamera() ||
        camera!=GetFirstPersonSpaceCamera() || !RhinoBridgeAssigned() || !Load())
        return false;
    float local[12], frame[12], world[12];
    ShipFrame(*ship,frame);
    ToLocalOrientation(camera->World,frame,local);
    local[9]=0.f;
    local[10]=SeatEye;
    local[11]=SeatForward;
    rhino_bridge::ToShipFrame(frame,local,world);
    std::memcpy(camera->WorldPos,world+9,3*sizeof(float));
    camera->bViewDirty=1;
    FlightCamera=camera;
    FlightShip=GetPlayerShipId();
    return true;
}

bool DrawFlight(FSpaceCamera* external)
{
    auto* ship=Player();
    if (!ship || external!=FlightCamera || external!=GetActiveSpaceCamera() ||
        FlightShip!=GetPlayerShipId() || !RhinoBridgeAssigned())
        return false;

    FSpaceCamera cabin;
    SpaceCameraConstruct(&cabin);
    SpaceCameraSetViewport(&cabin,external->GetViewport());
    SpaceCameraSetHalfFovX(&cabin,external->HalfFovXDeg);
    SpaceCameraSetNearFar(&cabin,.025f,43.f);
    float frame[12];
    ShipFrame(*ship,frame);
    ToLocalOrientation(external->World,frame,cabin.World);
    cabin.WorldPos[0]=0.f;
    cabin.WorldPos[1]=SeatEye;
    cabin.WorldPos[2]=SeatForward;
    cabin.bViewDirty=1;

    unsigned char oldAmbient[3];
    EngineLightGetAmbientRgbBytes(oldAmbient);
    EngineLightClearRegisteredList();
    const unsigned char ambient[]{224,227,226};
    EngineLightSetAmbientRgbBytes(ambient);
    Win3DApplyCamera(&cabin);
    DALib::Pipeline->SetDepthRange(.75f,1.f);
    Draw(cabin);
    DALib::Pipeline->SetDepthRange(0.f,.75f);
    EngineLightSetAmbientRgbBytes(oldAmbient);
    Win3DApplyCamera(external);
    return true;
}
}

