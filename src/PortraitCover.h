#pragma once

#include <cstddef>

namespace portrait_cover {

struct Progress {
    std::size_t total = 0;
    std::size_t finished = 0;
    std::size_t failed = 0;
};

// Call Update and Close on the game thread.
bool Update(Progress progress, bool capturing);
void Close();

}
