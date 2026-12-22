#pragma once

// Thin shim over Tracy so call sites never include Tracy directly and the
// default build carries zero profiler code.
//
// Configure with -DVKT_ENABLE_TRACY=ON to turn these into real Tracy zones;
// Tracy's CMake target then defines TRACY_ENABLE for this translation unit.
// Without it every macro compiles to nothing, so they are free to leave in
// hot paths.
//
// Rules for using them:
//  - `name` must be a string literal. Tracy stores the pointer, not a copy.
//  - PROFILE_ZONE opens a scope-bound zone: it ends at the closing brace of
//    the enclosing block. Wrap a phase in its own `{ ... }` to time just that.
//  - PROFILE_THREAD once per thread, as the first thing the thread does.
//  - PROFILE_FRAME exactly once per iteration of the main loop.

#ifdef TRACY_ENABLE
#include <tracy/Tracy.hpp>

#define PROFILE_ZONE(name)   ZoneScopedN(name)
#define PROFILE_FRAME()      FrameMark
#define PROFILE_THREAD(name) tracy::SetThreadName(name)

#else

#define PROFILE_ZONE(name)   ((void)0)
#define PROFILE_FRAME()      ((void)0)
#define PROFILE_THREAD(name) ((void)0)

#endif
