#ifndef PATCH_NOTES_HPP_INCLUDED
#define PATCH_NOTES_HPP_INCLUDED

#include <span>
#include <string>

namespace vkBasalt
{
    struct PatchNotes
    {
        const char*                  version;
        std::span<const char* const> changes;
    };

    // Newest first. The version of the first one is the current version, and has to be the same as the tag of the release
    std::span<const PatchNotes> getPatchNotes();

    // The seen version is empty if the user hasn't seen any
    bool hasNewPatchNotes(const std::string& seenVersion);
} // namespace vkBasalt

#endif // PATCH_NOTES_HPP_INCLUDED
