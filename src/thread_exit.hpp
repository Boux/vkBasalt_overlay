#pragma once

#include <csignal>
#include <type_traits>

#include "vulkan_include.hpp"

namespace vkBasalt
{
    // When a game closes, Wine ends its other threads with SIGQUIT, and the signal handler calls pthread_exit. That
    // aborts the whole process if the thread is in the middle of C++ code, so the signal has to wait for our function.
    //
    // It then arrives in the last pthread_sigmask, so nothing in here can have a destructor. The pointer is volatile
    // because inlining the function would bring its destructors in here.
    template<auto Function, typename Result, typename... Args>
    VKAPI_ATTR Result VKAPI_CALL callBeforeThreadExit(Args... args)
    {
        Result(VKAPI_PTR* volatile function)(Args...) = Function;

        sigset_t quitSignal, previous;
        sigemptyset(&quitSignal);
        sigaddset(&quitSignal, SIGQUIT);
        pthread_sigmask(SIG_BLOCK, &quitSignal, &previous);

        if constexpr (std::is_void_v<Result>)
        {
            function(args...);
            pthread_sigmask(SIG_SETMASK, &previous, nullptr);
        }
        else
        {
            Result result = function(args...);
            pthread_sigmask(SIG_SETMASK, &previous, nullptr);
            return result;
        }
    }

    template<auto Function, typename Result, typename... Args>
    PFN_vkVoidFunction getHook(Result(VKAPI_PTR*)(Args...))
    {
        return (PFN_vkVoidFunction) &callBeforeThreadExit<Function, Result, Args...>;
    }

    // Every function that the game can call has to be returned with this
    template<auto Function>
    PFN_vkVoidFunction getHook()
    {
        return getHook<Function>(Function);
    }
} // namespace vkBasalt
