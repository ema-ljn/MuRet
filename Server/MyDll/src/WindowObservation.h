#pragma once

#include <windows.h>

namespace MyDll
{
namespace Boot
{
enum WindowCheckpoint
{
    WindowAtTerrain,
    WindowAtLogin,
    WindowAtRoster,
    WindowAtSelect,
    WindowAtClose,
    WindowCheckpointCount
};

struct WindowProcedureSample
{
    bool ownWindow;
    bool unicode;
    HWND window;
    DWORD classProcedure;
    DWORD windowProcedure;
};

WindowProcedureSample ReadOwnWindowProcedure(HWND window);
WindowProcedureSample ReadGameServerWindowProcedure();
void ConfigureWindowObservation();
void ObserveWindowProcedure(WindowCheckpoint checkpoint);
} // namespace Boot
} // namespace MyDll
