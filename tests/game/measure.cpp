#include "measure.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>

#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace
{
    using Clock        = std::chrono::steady_clock;
    using Milliseconds = std::chrono::duration<double, std::milli>;

    constexpr auto PIECE = std::chrono::milliseconds(15);

    // Of this thread. The CPU time would depend on the CPU's clock, which changes all the time.
    class CpuCounter
    {
    public:
        explicit CpuCounter(perf_hw_id event)
        {
            perf_event_attr attributes = {.type = PERF_TYPE_HARDWARE, .size = sizeof(perf_event_attr), .config = event};
            attributes.exclude_kernel  = true;
            attributes.exclude_hv      = true;

            file = syscall(SYS_perf_event_open, &attributes, 0, -1, -1, 0);
            if (file < 0)
                throw std::runtime_error("can't count what the CPU does, kernel.perf_event_paranoid has to be 2 or lower");
        }
        ~CpuCounter() { close(file); }
        CpuCounter(const CpuCounter&)            = delete;
        CpuCounter& operator=(const CpuCounter&) = delete;

        double getMillions() const
        {
            uint64_t count = 0;
            if (read(file, &count, sizeof(count)) != sizeof(count))
                throw std::runtime_error("can't read what the CPU did");
            return count / 1e6;
        }

    private:
        int file;
    };
} // namespace

// Other programs and a lower clock only make a piece slower, so the best one says the most about the code
void measure(std::chrono::milliseconds duration, const std::function<void()>& drawFrame)
{
    const CpuCounter cycles(PERF_COUNT_HW_CPU_CYCLES);
    const CpuCounter instructions(PERF_COUNT_HW_INSTRUCTIONS);
    double           bestTime         = std::numeric_limits<double>::max();
    double           bestCycles       = std::numeric_limits<double>::max();
    double           bestInstructions = std::numeric_limits<double>::max();

    for (const auto end = Clock::now() + duration; Clock::now() < end;)
    {
        const auto   start             = Clock::now();
        const double startCycles       = cycles.getMillions();
        const double startInstructions = instructions.getMillions();
        uint32_t     frames            = 0;
        for (; Clock::now() - start < PIECE; frames++)
            drawFrame();

        bestTime         = std::min(bestTime, Milliseconds(Clock::now() - start).count() / frames);
        bestCycles       = std::min(bestCycles, (cycles.getMillions() - startCycles) / frames);
        bestInstructions = std::min(bestInstructions, (instructions.getMillions() - startInstructions) / frames);
    }
    std::cout << bestTime << ' ' << bestCycles << ' ' << bestInstructions << std::endl;
}
