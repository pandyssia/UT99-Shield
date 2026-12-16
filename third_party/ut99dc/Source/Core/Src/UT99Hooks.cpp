// UT99-Shield render-thread hooks (see UT99Hooks.h).
#include "Core.h"

CORE_API bool (*GUT99SwapHook)( void* ) = 0;
CORE_API void (*GUT99GLAcquireHook)() = 0;
CORE_API bool (*GUT99GLOwnedHook)() = 0;
