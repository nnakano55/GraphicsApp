#ifndef VULKAN_DEBUG_UTILS_H
#define VULKAN_DEBUG_UTILS_H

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

#endif // VULKAN_DEBUG_UTILS_H
