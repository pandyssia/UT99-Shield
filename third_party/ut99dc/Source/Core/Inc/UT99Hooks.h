// UT99-Shield render-thread hooks, set by the GL driver and used by the viewport (null when the thread is off).
#pragma once

extern CORE_API bool (*GUT99SwapHook)( void* Window );   // true: swap was queued
extern CORE_API void (*GUT99GLAcquireHook)();            // make the context current on the game thread
extern CORE_API bool (*GUT99GLOwnedHook)();              // true: the render thread holds the context
