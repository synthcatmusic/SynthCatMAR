#include "AllocationTracker.h"

#include <cstddef>
#include <cstdlib>
#include <new>

// Tracking strategies, chosen per platform (see docs/ALLOCATION_TRACKING.md):
//   FULL_WRAP  Linux/glibc: linker --wrap of malloc/calloc/realloc + operator new replacement.
//   CRT_HOOK   MSVC Debug CRT: _CrtSetAllocHook sees every CRT allocation (malloc and new).
//   OPNEW      everything else (MSVC Release, macOS) and Linux when SYNTHCAT_ALLOC_OPNEW_ONLY is
//              defined: replace global operator new only. malloc-based containers are invisible.
#if defined(__linux__) && ! defined(SYNTHCAT_ALLOC_OPNEW_ONLY)
 #define SYNTHCAT_ALLOC_MODE_FULL_WRAP 1
#elif defined(_MSC_VER) && defined(_DEBUG)
 #define SYNTHCAT_ALLOC_MODE_CRT_HOOK 1
#else
 #define SYNTHCAT_ALLOC_MODE_OPNEW 1
#endif

namespace
{
    thread_local bool tlsTracking = false;
    thread_local long tlsCount    = 0;

    inline void note() noexcept { if (tlsTracking) ++tlsCount; }
}

namespace synthcat::test
{
    AllocCoverage allocationCoverage() noexcept
    {
       #if SYNTHCAT_ALLOC_MODE_FULL_WRAP || SYNTHCAT_ALLOC_MODE_CRT_HOOK
        return AllocCoverage::Full;
       #else
        return AllocCoverage::OperatorNewOnly;
       #endif
    }

    const char* allocationCoverageDescription() noexcept
    {
       #if SYNTHCAT_ALLOC_MODE_FULL_WRAP
        return "FULL (linker-wrapped malloc/calloc/realloc + operator new)";
       #elif SYNTHCAT_ALLOC_MODE_CRT_HOOK
        return "FULL (MSVC Debug CRT allocation hook)";
       #else
        return "PARTIAL: operator new only; direct malloc/HeapBlock allocations are not visible";
       #endif
    }

    void beginTracking() noexcept { tlsCount = 0; tlsTracking = true; }
    long endTracking() noexcept   { tlsTracking = false; return tlsCount; }
}

// ------------------------------------------------------------------------------------ FULL_WRAP
#if SYNTHCAT_ALLOC_MODE_FULL_WRAP
extern "C"
{
    void* __real_malloc (size_t);
    void* __real_calloc (size_t, size_t);
    void* __real_realloc (void*, size_t);
    void  __real_free (void*);

    void* __wrap_malloc (size_t n)           { note(); return __real_malloc (n); }
    void* __wrap_calloc (size_t a, size_t b) { note(); return __real_calloc (a, b); }
    void* __wrap_realloc (void* p, size_t n) { note(); return __real_realloc (p, n); }
    void  __wrap_free (void* p)              { __real_free (p); }
}

// libstdc++'s operator new lives in a shared library and would bypass the wrapped malloc.
void* operator new (std::size_t n)
{
    note();
    if (void* p = __real_malloc (n != 0 ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n)                     { return ::operator new (n); }
void  operator delete (void* p) noexcept                 { __real_free (p); }
void  operator delete[] (void* p) noexcept               { __real_free (p); }
void  operator delete (void* p, std::size_t) noexcept    { __real_free (p); }
void  operator delete[] (void* p, std::size_t) noexcept  { __real_free (p); }
#endif

// ------------------------------------------------------------------------------------ CRT_HOOK
#if SYNTHCAT_ALLOC_MODE_CRT_HOOK
#include <crtdbg.h>

namespace
{
    int __cdecl allocHook (int allocType, void*, size_t, int, long, const unsigned char*, int)
    {
        if (allocType == _HOOK_ALLOC || allocType == _HOOK_REALLOC)
            note();
        return 1;                                      // always let the allocation proceed (1 == TRUE; TRUE needs <windows.h>, not included here)
    }

    const bool hookInstalled = (_CrtSetAllocHook (allocHook), true);
}
#endif

// ------------------------------------------------------------------------------------ OPNEW
#if SYNTHCAT_ALLOC_MODE_OPNEW
#ifdef _MSC_VER
 #include <malloc.h>
#endif

namespace
{
    void* countedAlloc (std::size_t n)
    {
        note();
        if (void* p = std::malloc (n != 0 ? n : 1)) return p;
        throw std::bad_alloc();
    }

    void* countedAlignedAlloc (std::size_t n, std::size_t alignment)
    {
        note();
       #ifdef _MSC_VER
        if (void* p = _aligned_malloc (n != 0 ? n : 1, alignment)) return p;
       #else
        const std::size_t rounded = ((n != 0 ? n : 1) + alignment - 1) / alignment * alignment;
        if (void* p = std::aligned_alloc (alignment, rounded)) return p;
       #endif
        throw std::bad_alloc();
    }

    void alignedFree (void* p) noexcept
    {
       #ifdef _MSC_VER
        _aligned_free (p);
       #else
        std::free (p);
       #endif
    }
}

void* operator new (std::size_t n)                                   { return countedAlloc (n); }
void* operator new[] (std::size_t n)                                 { return countedAlloc (n); }
void* operator new (std::size_t n, std::align_val_t a)               { return countedAlignedAlloc (n, (std::size_t) a); }
void* operator new[] (std::size_t n, std::align_val_t a)             { return countedAlignedAlloc (n, (std::size_t) a); }

void operator delete (void* p) noexcept                               { std::free (p); }
void operator delete[] (void* p) noexcept                             { std::free (p); }
void operator delete (void* p, std::size_t) noexcept                  { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept                { std::free (p); }
void operator delete (void* p, std::align_val_t) noexcept             { alignedFree (p); }
void operator delete[] (void* p, std::align_val_t) noexcept           { alignedFree (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept   { alignedFree (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { alignedFree (p); }
#endif
