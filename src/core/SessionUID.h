#pragma once

#include <cstdint>

// Tells a session (see ISession::GetSessionUID()) from every other one, for as
// long as it lives. Never zero.
using SessionUID = uint64_t;
