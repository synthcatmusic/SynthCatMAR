#include "AllocationTracker.h"

#include <cstdlib>
#include <new>

namespace
{
    thread_local bool tlsTracking = false;
    thread_local long tlsCount    = 0;
}

namespace synthcat::test
{
#if SYNTHCAT_TRACK_ALLOCATIONS
    bool trackingAvailable() noexcept { return true; }
#else
    bool trackingAvailable() noexcept { return false; }
#endif

    void beginTracking() noexcept { tlsCount = 0; tlsTracking = true; }
    long endTracking() noexcept   { tlsTracking = false; return tlsCount; }
}

#if SYNTHCAT_TRACK_ALLOCATIONS
extern "C"
{
    void* __real_malloc (size_t);
    void* __real_calloc (size_t, size_t);
    void* __real_realloc (void*, size_t);
    void  __real_free (void*);

    void* __wrap_malloc (size_t n)            { if (tlsTracking) ++tlsCount; return __real_malloc (n); }
    void* __wrap_calloc (size_t a, size_t b)  { if (tlsTracking) ++tlsCount; return __real_calloc (a, b); }
    void* __wrap_realloc (void* p, size_t n)  { if (tlsTracking) ++tlsCount; return __real_realloc (p, n); }
    void  __wrap_free (void* p)               { __real_free (p); }
}

// libstdc++'s operator new lives in a shared library and would bypass the wrapped malloc.
void* operator new (std::size_t n)
{
    if (tlsTracking) ++tlsCount;
    if (void* p = __real_malloc (n)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n)  { return ::operator new (n); }
void  operator delete (void* p) noexcept                    { __real_free (p); }
void  operator delete[] (void* p) noexcept                  { __real_free (p); }
void  operator delete (void* p, std::size_t) noexcept       { __real_free (p); }
void  operator delete[] (void* p, std::size_t) noexcept     { __real_free (p); }
#endif
