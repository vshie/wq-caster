// The caster's own Wi-Fi network, its web page and the HTTP API.
#pragma once
#include <functional>
#include <string>

#include "api.h"

namespace net {

// Starts a task that keeps the network up while `wanted` returns true and turns
// it off otherwise. `wanted` also stops a download that is under way, so it must
// be quick and safe to call from any task.
void begin(core::ApiHost& host, std::function<bool()> wanted);
bool up();
extern const char* const kAddress;

}  // namespace net
