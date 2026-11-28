#pragma once

#ifdef FREELANCER_WALK_MODE
#include "common_ini.h"
#include <string>
#include <vector>

enum class RhinoDestinationKind { Planet, Station, Jumpgate, Jumphole, Route };

struct RhinoDestination
{
    std::string name;
    Vector position{};
    unsigned system = 0;
    unsigned object = 0;
};

std::vector<RhinoDestination> RhinoCourseDestinations(RhinoDestinationKind kind);
void RhinoCourseStart(RhinoDestination const& destination, bool dock);
void RhinoCourseCancel();
void RhinoCourseUpdate(float seconds);
bool RhinoCourseReceive(unsigned char const* data, unsigned size);
void RhinoRememberMapDestination(Vector const& position, unsigned system, unsigned object);
void RhinoCourseReset();
const char* RhinoCourseStatus();
#endif
