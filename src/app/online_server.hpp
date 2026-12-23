#pragma once

namespace snooker::app {

// The room server every copy of the game asks unless its settings or --server name another
// (docs/RELAY.md). Empty: there is none yet, and room codes work between PCs on one network.
inline constexpr const char* kRoomServer = "";

} // namespace snooker::app
