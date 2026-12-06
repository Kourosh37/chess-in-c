#pragma once

#include "types.h"

namespace syzygy {
bool configure(const char* directory);
bool root_move(const Position& position, const MoveList& legal, SearchResult& result);
}
