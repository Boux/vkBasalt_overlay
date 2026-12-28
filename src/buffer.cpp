#include "buffer.hpp"
#include "memory.hpp"

namespace vkBasalt
{
    void createBuffer(LogicalDevice*        pLogicalDevice,
                      VkDeviceSize          size,
                      VkBufferUsageFlags    usage,
                      VkMemoryPropertyFlags properties,
                      VkBuffer&             buffer,
                      VkDeviceMemory&       bufferMemory)
    {
        VkBufferCreateInfo bufferInfo = {};

        bufferInfo.sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size        = size;
        bufferInfo.usage       = usage;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        buffer       = VK_NULL_HANDLE;
        bufferMemory = VK_NULL_HANDLE;

        try
        {
            VkBuffer newBuffer;
            throwIfFailed(pLogicalDevice->vkd.CreateBuffer(pLogicalDevice->device, &bufferInfo, nullptr, &newBuffer), "create a buffer");
            buffer = newBuffer;

            VkMemoryRequirements memRequirements;
            pLogicalDevice->vkd.GetBufferMemoryRequirements(pLogicalDevice->device, buffer, &memRequirements);

            VkMemoryAllocateInfo allocInfo = {};

            allocInfo.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            allocInfo.allocationSize  = memRequirements.size;
            allocInfo.memoryTypeIndex = findMemoryTypeIndex(pLogicalDevice, memRequirements.memoryTypeBits, properties);

            VkDeviceMemory newMemory;
            throwIfFailed(pLogicalDevice->vkd.AllocateMemory(pLogicalDevice->device, &allocInfo, nullptr, &newMemory), "allocate buffer memory");
            bufferMemory = newMemory;

            throwIfFailed(pLogicalDevice->vkd.BindBufferMemory(pLogicalDevice->device, buffer, bufferMemory, 0), "bind buffer memory");
        }
        catch (...)
        {
            pLogicalDevice->vkd.DestroyBuffer(pLogicalDevice->device, buffer, nullptr);
            pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, bufferMemory, nullptr);
            buffer       = VK_NULL_HANDLE;
            bufferMemory = VK_NULL_HANDLE;
            throw;
        }
    }

} // namespace vkBasalt
