#include "diagnostics/FrameProfiler.h"

// The profiler is header-only: all methods are inline in FrameProfiler.h so
// that the portable core (FrameStats / FPSCounter / FrameProfiler) can be
// compiled and unit-tested off-platform without linking LeviLamina.
//
// This translation unit exists so the file layout matches the project plan
// (src/diagnostics/FrameProfiler.cpp) and to host any future non-inline
// implementation details (e.g. periodic auto-report scheduling in Phase 2).
