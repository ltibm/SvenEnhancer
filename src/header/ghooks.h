#pragma once
#include <svenenhancer.h>

// optional custom hooks, not part of the repository. Without them these do nothing.
#if __has_include("../custom/ghooks_custom.h")
#include "../custom/ghooks_custom.h"
#else
inline void RegisterGHooksAS(CASDocumentation*, asIScriptEngine*) {}
inline void StartGHooks() {}
inline void StopGHooks() {}
#endif
