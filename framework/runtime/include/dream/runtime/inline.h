#pragma once

// For the few places where a compiler's own choice costs much: every store of the game goes there.
#ifdef _MSC_VER
#define DREAM_ALWAYS_INLINE __forceinline
#define DREAM_NEVER_INLINE __declspec(noinline)
#else
#define DREAM_ALWAYS_INLINE inline __attribute__((always_inline))
#define DREAM_NEVER_INLINE __attribute__((noinline))
#endif
