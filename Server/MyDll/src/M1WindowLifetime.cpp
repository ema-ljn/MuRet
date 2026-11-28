#include "M1WindowLifetime.h"

#include "RunIdentity.h"
#include "WindowObservation.h"

namespace MyDll
{
namespace Boot
{
namespace
{
HHOOK s_before, s_after, s_queue;
DWORD s_expectedProcedure;
HWND s_mainWindow;
bool s_timerSeen;
unsigned s_sequence;
char s_path[64];

void Record(const char* phase, UINT message, const WindowProcedureSample& sample)
{
    FILE* file = fopen(s_path, "ab");
    if (!file)
        return;
    fprintf(file, "%u %s msg=%04x tid=%lu hwnd=%08lx own=%u unicode=%u class=%08lx proc=%08lx\r\n", ++s_sequence, phase,
            message, GetCurrentThreadId(), reinterpret_cast<DWORD>(sample.window), sample.ownWindow ? 1U : 0U,
            sample.unicode ? 1U : 0U, sample.classProcedure, sample.windowProcedure);
    fclose(file);
}

bool IsLifetimeMessage(UINT message)
{
    return message == WM_NCCREATE || message == WM_CREATE || message == WM_CLOSE || message == WM_DESTROY ||
           message == WM_NCDESTROY;
}

bool IsQueuedClose(const MSG& message)
{
    return message.message == WM_CLOSE || (message.message == WM_SYSCOMMAND && (message.wParam & 0xfff0) == SC_CLOSE);
}

void RecordWindowMessage(const char* phase, HWND window, UINT message, bool before)
{
    if (!IsLifetimeMessage(message))
        return;
    if (!s_mainWindow && before && message == WM_NCCREATE)
    {
        const WindowProcedureSample sample = ReadOwnWindowProcedure(window);
        if (sample.ownWindow && !sample.unicode && sample.classProcedure == s_expectedProcedure)
            s_mainWindow = window;
    }
    if (window && window == s_mainWindow)
        Record(phase, message, ReadOwnWindowProcedure(window));
}

LRESULT CALLBACK BeforeWndProc(int code, WPARAM flag, LPARAM argument)
{
    if (code == HC_ACTION)
    {
        const DWORD lastError = GetLastError();
        const CWPSTRUCT& message = *reinterpret_cast<const CWPSTRUCT*>(argument);
        RecordWindowMessage("before", message.hwnd, message.message, true);
        SetLastError(lastError);
    }
    return CallNextHookEx(s_before, code, flag, argument);
}

LRESULT CALLBACK AfterWndProc(int code, WPARAM flag, LPARAM argument)
{
    if (code == HC_ACTION)
    {
        const DWORD lastError = GetLastError();
        const CWPRETSTRUCT& message = *reinterpret_cast<const CWPRETSTRUCT*>(argument);
        RecordWindowMessage("after", message.hwnd, message.message, false);
        SetLastError(lastError);
    }
    return CallNextHookEx(s_after, code, flag, argument);
}

LRESULT CALLBACK OnDequeue(int code, WPARAM flag, LPARAM argument)
{
    if (code == HC_ACTION && flag == PM_REMOVE && s_mainWindow)
    {
        const DWORD lastError = GetLastError();
        const MSG& message = *reinterpret_cast<const MSG*>(argument);
        if (message.message == WM_QUIT || (message.hwnd == s_mainWindow && IsQueuedClose(message)))
            Record("dequeued", message.message, ReadOwnWindowProcedure(s_mainWindow));
        else if (message.message == WM_TIMER && message.hwnd == s_mainWindow && !s_timerSeen)
        {
            s_timerSeen = true;
            Record("dequeued", message.message, ReadOwnWindowProcedure(s_mainWindow));
        }
        SetLastError(lastError);
    }
    return CallNextHookEx(s_queue, code, flag, argument);
}

void RemoveObservers()
{
    if (s_before)
        UnhookWindowsHookEx(s_before);
    if (s_after)
        UnhookWindowsHookEx(s_after);
    if (s_queue)
        UnhookWindowsHookEx(s_queue);
    s_before = s_after = s_queue = NULL;
}
} // namespace

bool BeginM1WindowLifetime(DWORD expectedProcedure)
{
    RunIdentity run;
    if (!expectedProcedure || s_before || !ReadRunIdentity(run))
        return false;
    FormatRunPath(s_path, "m1-window-life", "log", run);
    s_expectedProcedure = expectedProcedure;
    const DWORD thread = GetCurrentThreadId();
    s_before = SetWindowsHookExA(WH_CALLWNDPROC, &BeforeWndProc, NULL, thread);
    s_after = SetWindowsHookExA(WH_CALLWNDPROCRET, &AfterWndProc, NULL, thread);
    s_queue = SetWindowsHookExA(WH_GETMESSAGE, &OnDequeue, NULL, thread);
    const bool installed = s_before && s_after && s_queue;
    Record(installed ? "armed" : "refused", WM_NULL, ReadOwnWindowProcedure(NULL));
    if (!installed)
        RemoveObservers();
    return installed;
}
} // namespace Boot
} // namespace MyDll
