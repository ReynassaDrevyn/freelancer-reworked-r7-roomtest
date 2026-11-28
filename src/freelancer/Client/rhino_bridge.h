#pragma once

#ifdef FREELANCER_WALK_MODE
struct FSpaceCamera;
struct IObjRW;
struct FMouseEvent;

bool RhinoBridgeAssigned();
bool RhinoBridgeCanSwitch();
bool RhinoBridgeActive();
bool RhinoBridgeToggle();
bool RhinoRefitToggle();
bool RhinoHaulerToggle();
bool RhinoMeridianToggle();
bool RhinoCockpitUpdateFlightCamera(FSpaceCamera* camera, IObjRW* ship, bool enabled);
bool RhinoCockpitDrawFlight(FSpaceCamera* camera);
void RhinoBridgeLeave(bool restoreCamera);
void RhinoBridgeRelease();
void RhinoBridgeFocusLost();
bool RhinoBridgeUpdateCamera(FSpaceCamera* camera, IObjRW* ship, float seconds);
void RhinoBridgeDraw(FSpaceCamera* external);
bool RhinoBridgeKey(unsigned message, unsigned key, unsigned flags);
bool RhinoBridgeMouseFrame(bool read, int dx, int dy, int x, int y);
bool RhinoBridgeConsumeMouse(FMouseEvent const& event);
#endif

