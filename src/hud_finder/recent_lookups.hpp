#ifndef RECENT_LOOKUPS_HPP_INCLUDED
#define RECENT_LOOKUPS_HPP_INCLUDED

#include <cstddef>
#include <cstdint>

namespace vkBasalt
{
    // What a thread looked up recently, for functions that are called too often to take a lock.
    // The version has to change when a handle is destroyed, because Vulkan can use it again for another object.
    template<typename Handle, typename Value, size_t SIZE>
    class RecentLookups
    {
    public:
        const Value* find(Handle handle, uint32_t version) const
        {
            const Entry& entry = entries[getIndex(handle)];
            return entry.handle == handle && entry.version == version ? &entry.value : nullptr;
        }

        void add(Handle handle, uint32_t version, const Value& value) { entries[getIndex(handle)] = {handle, version, value}; }

    private:
        struct Entry
        {
            Handle   handle  = {};
            uint32_t version = 0;
            Value    value   = {};
        };

        // The lowest bits are the same for all handles
        static size_t getIndex(Handle handle) { return (((uint64_t) handle >> 6) ^ ((uint64_t) handle >> 12)) % SIZE; }

        Entry entries[SIZE];
    };
} // namespace vkBasalt

#endif // RECENT_LOOKUPS_HPP_INCLUDED
