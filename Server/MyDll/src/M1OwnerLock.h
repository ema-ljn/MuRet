#pragma once

#include <windows.h>

namespace MyDll
{
namespace Boot
{
class M1OwnerLock
{
public:
    explicit M1OwnerLock(CRITICAL_SECTION& mutex) : m_mutex(mutex)
    {
        EnterCriticalSection(&m_mutex);
    }

    ~M1OwnerLock()
    {
        LeaveCriticalSection(&m_mutex);
    }

private:
    M1OwnerLock(const M1OwnerLock&);
    M1OwnerLock& operator=(const M1OwnerLock&);
    CRITICAL_SECTION& m_mutex;
};
} // namespace Boot
} // namespace MyDll
