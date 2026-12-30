#ifndef DOWNLOAD_HPP_INCLUDED
#define DOWNLOAD_HPP_INCLUDED

#include <string>
#include <sys/types.h>

namespace vkBasalt
{
    // Downloads one file with curl. It runs as its own program, so it can't slow down or crash the game
    class Download
    {
    public:
        enum class State
        {
            Running,
            Done,
            Failed
        };

        Download(const std::string& url, const std::string& path);
        Download(const Download&)            = delete;
        Download& operator=(const Download&) = delete;

        // Never waits
        State update();

        const std::string& getError() const { return error; }

    private:
        State       state = State::Failed;
        pid_t       process = -1;
        std::string errorPath; // curl writes its error message there
        std::string error;
    };

} // namespace vkBasalt

#endif // DOWNLOAD_HPP_INCLUDED
