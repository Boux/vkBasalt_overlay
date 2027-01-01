#pragma once

#include <thread>

#include <signal.h>

namespace vkBasalt
{
    // The signal handlers of the game or Wine must not run on our threads
    template<typename Function>
    std::thread startBackgroundThread(Function function)
    {
        sigset_t blocked, previous;
        sigfillset(&blocked);
        sigdelset(&blocked, SIGSYS);
        pthread_sigmask(SIG_BLOCK, &blocked, &previous);
        std::thread thread(function);
        pthread_sigmask(SIG_SETMASK, &previous, nullptr);
        return thread;
    }
} // namespace vkBasalt
