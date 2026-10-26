#ifndef VULKAN_DEBUG_UTILS_H
#define VULKAN_DEBUG_UTILS_H

#include <cstdint>
#include <vulkan/vulkan.h>

// Loader shims for the debug-messenger extension entry points. Defined once in
// VulkanDebugUtils.cpp so multiple translation units can share them without
// tripping the one-definition rule.
VkResult CreateDebugUtilsMessengerEXT(
    VkInstance instance,
    const VkDebugUtilsMessengerCreateInfoEXT* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkDebugUtilsMessengerEXT* pDebugMessenger);

void DestroyDebugUtilsMessengerEXT(
    VkInstance instance,
    VkDebugUtilsMessengerEXT debugMessenger,
    const VkAllocationCallbacks* pAllocator);

// Command-buffer labels and object names from VK_EXT_debug_utils. RenderDoc
// shows labels as collapsible regions in its event browser and names in place
// of raw handles; RGP and the validation layers use both too.
//
// Load once, straight after vkCreateInstance. Until then - and forever, when
// the instance was created without VK_EXT_debug_utils - every call below is a
// silent no-op, so call sites never need to check.
void loadDebugLabelFunctions(VkInstance instance);

void beginDebugLabel(VkCommandBuffer commandBuffer, const char* name);
void endDebugLabel(VkCommandBuffer commandBuffer);

// `handle` is the Vulkan handle cast to uint64_t, e.g.
//   setDebugObjectName(device, VK_OBJECT_TYPE_BUFFER,
//                      reinterpret_cast<uint64_t>(buffer), "Mesh VB");
// (reinterpret_cast on 64-bit, where non-dispatchable handles are pointers.)
void setDebugObjectName(VkDevice device, VkObjectType type, uint64_t handle, const char* name);

#endif // VULKAN_DEBUG_UTILS_H
