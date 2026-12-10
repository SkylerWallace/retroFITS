#pragma once

#include <cstddef>

namespace portrait_cover {

struct Progress {
    std::size_t total = 0;
    std::size_t finished = 0;
    std::size_t failed = 0;
};

// Window creation, painting, and cleanup stay on the game's UI thread.
bool Update(Progress progress);
void Close();

}
