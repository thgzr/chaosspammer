#include "shared_state.h"

std::mutex g_stateMutex;
BackendStateSnapshot g_state;      
std::atomic<bool> g_quit{ false };

extern std::mutex g_cfgMutex;
extern std::string g_lookFor;
