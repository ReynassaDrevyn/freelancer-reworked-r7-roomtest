#pragma once

#ifdef FREELANCER_WALK_MODE
class ICamera;

inline constexpr char NewarkObservationRoom[] = "NewarkLounge";
bool InNewarkObservationRoom();
void UpdateNewarkObservation(float Dt);
void CloseNewarkObservation();
void DrawNewarkObservation(ICamera* RoomCamera);
#endif
