#pragma once
#include <windows.h>
struct IRenderPipeline;
void DevOverlayInitialize(HWND window, IRenderPipeline *pipeline);
void DevOverlayShutdown();
bool DevOverlayHandleMessage(const MSG &message);
bool DevOverlayCapturesMouse();
void DevOverlayTick();
double DevOverlayTimeScale();

void DevOverlaySetTimeScale(double value);
void DevOverlaySetAnalyzerKey(int key);
