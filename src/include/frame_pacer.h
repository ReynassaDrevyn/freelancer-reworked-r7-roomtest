#pragma once
#include <windows.h>
#include <mmsystem.h>

// Sleep(1) alone can overshoot a 60 Hz budget by a whole scheduler tick.
// A high-resolution waitable timer sleeps for the remaining frame budget.
class FramePacer {
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002,
                                         TIMER_MODIFY_STATE | SYNCHRONIZE);
    bool fineSleep = timer == nullptr && timeBeginPeriod(1) == TIMERR_NOERROR;
public:
    FramePacer() = default;
    FramePacer(const FramePacer&) = delete;
    FramePacer& operator=(const FramePacer&) = delete;
    ~FramePacer() {
        if (timer) CloseHandle(timer);
        if (fineSleep) timeEndPeriod(1);
    }
    void Wait(double seconds) {
        if (!(seconds > 0.0)) return;
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(seconds * 10000000.0 + 1.0);
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
            WaitForSingleObject(timer, INFINITE);
        else
            Sleep(1);
    }
};
