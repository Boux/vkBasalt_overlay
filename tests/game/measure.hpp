#pragma once

#include <chrono>
#include <functional>

// Prints the milliseconds, the million CPU cycles and the million CPU instructions per frame
void measure(std::chrono::milliseconds duration, const std::function<void()>& drawFrame);
