#include "shader_packages/download.hpp"

#include <cerrno>
#include <cstring>
#include <fstream>
#include <vector>

#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include "logger.hpp"

namespace vkBasalt
{
    namespace
    {
        // Steam preloads its overlay into everything that the game starts
        std::vector<char*> getEnvironmentWithoutPreload()
        {
            std::vector<char*> variables;
            for (char** variable = environ; *variable; variable++)
                if (strncmp(*variable, "LD_PRELOAD=", strlen("LD_PRELOAD=")) != 0)
                    variables.push_back(*variable);
            variables.push_back(nullptr);
            return variables;
        }

        // Returns an error number. The game can block or ignore signals, and programs inherit that
        int startProgram(std::vector<std::string> arguments, pid_t& process)
        {
            std::vector<char*> argumentPointers;
            for (auto& argument : arguments)
                argumentPointers.push_back(argument.data());
            argumentPointers.push_back(nullptr);

            sigset_t none, all;
            sigemptyset(&none);
            sigfillset(&all);

            posix_spawnattr_t attributes;
            posix_spawnattr_init(&attributes);
            posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
            posix_spawnattr_setsigmask(&attributes, &none);
            posix_spawnattr_setsigdefault(&attributes, &all);
            const int result = posix_spawnp(
                &process, argumentPointers[0], nullptr, &attributes, argumentPointers.data(), getEnvironmentWithoutPreload().data());
            posix_spawnattr_destroy(&attributes);
            return result;
        }
    } // anonymous namespace

    Download::Download(const std::string& url, const std::string& path) : errorPath(path + ".error")
    {
        Logger::info("downloading " + url);
        const int result = startProgram({"curl", "--silent", "--show-error", "--fail", "--location", "--proto", "=https", "--connect-timeout", "15",
                                         "--max-time", "300", "--stderr", errorPath, "--output", path, "--url", url}, process);
        if (result == 0)
            state = State::Running;
        else
            error = result == ENOENT ? "curl isn't installed" : "couldn't start curl: " + std::string(strerror(result));
    }

    Download::State Download::update()
    {
        if (state != State::Running)
            return state;

        int         status   = 0;
        const pid_t finished = waitpid(process, &status, WNOHANG);
        if (finished == 0 || (finished < 0 && errno == EINTR))
            return state;

        // Some games ignore SIGCHLD, then the exit code is lost
        const bool isKnown = finished == process && WIFEXITED(status);
        std::getline(std::ifstream(errorPath), error);
        state = (isKnown ? WEXITSTATUS(status) == 0 : error.empty()) ? State::Done : State::Failed;
        if (state == State::Failed && error.empty())
            error = "curl failed";
        return state;
    }

} // namespace vkBasalt
