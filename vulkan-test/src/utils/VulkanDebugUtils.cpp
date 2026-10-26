#include "VulkanDebugUtils.hpp"
#include <vulkan/vulkan_core.h>

VkResult CreateDebugUtilsMessengerEXT(VkInstance instance, const VkDebugUtilsMessengerCreateInfoEXT* pCreateInfo, const VkAllocationCallbacks* pAllocator, VkDebugUtilsMessengerEXT* pDebugMessenger) {
    auto func = (PFN_vkCreateDebugUtilsMessengerEXT) vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
    if (func != nullptr) {
        return func(instance, pCreateInfo, pAllocator, pDebugMessenger);
    } else {
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
}

void DestroyDebugUtilsMessengerEXT(VkInstance instance, VkDebugUtilsMessengerEXT debugMessenger, const VkAllocationCallbacks* pAllocator) {
    auto func = (PFN_vkDestroyDebugUtilsMessengerEXT) vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
    if (func != nullptr) {
        func(instance, debugMessenger, pAllocator);
    }
}

namespace {
// Null until loadDebugLabelFunctions() finds them. One instance per process,
// so file-scope pointers are fine.
PFN_vkCmdBeginDebugUtilsLabelEXT s_cmdBeginLabel = nullptr;
PFN_vkCmdEndDebugUtilsLabelEXT s_cmdEndLabel = nullptr;
PFN_vkSetDebugUtilsObjectNameEXT s_setObjectName = nullptr;
}

void loadDebugLabelFunctions(VkInstance instance) {
    // The instance-level lookup is correct for these even though two of them
    // take a command buffer: VK_EXT_debug_utils is an instance extension.
    s_cmdBeginLabel = (PFN_vkCmdBeginDebugUtilsLabelEXT) vkGetInstanceProcAddr(instance, "vkCmdBeginDebugUtilsLabelEXT");
    s_cmdEndLabel = (PFN_vkCmdEndDebugUtilsLabelEXT) vkGetInstanceProcAddr(instance, "vkCmdEndDebugUtilsLabelEXT");
    s_setObjectName = (PFN_vkSetDebugUtilsObjectNameEXT) vkGetInstanceProcAddr(instance, "vkSetDebugUtilsObjectNameEXT");
}

void beginDebugLabel(VkCommandBuffer commandBuffer, const char* name) {
    if (s_cmdBeginLabel == nullptr) {
        return;
    }

    // pLabelName is the text RenderDoc/RGP show for the region. The colour is
    // left at zero, which tools treat as "no colour".
    VkDebugUtilsLabelEXT label{};
    label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
    label.pLabelName = name;

    s_cmdBeginLabel(commandBuffer, &label);
}

void endDebugLabel(VkCommandBuffer commandBuffer) {
    if (s_cmdEndLabel == nullptr) {
        return;
    }

    s_cmdEndLabel(commandBuffer);
}

void setDebugObjectName(VkDevice device, VkObjectType type, uint64_t handle, const char* name) {
    if (s_setObjectName == nullptr) {
        return;
    }

    // The driver copies the name during the call, so a temporary's c_str()
    // is fine to pass in. The result is ignored: a missing name is a debugging
    // inconvenience, never a reason to fail.
    VkDebugUtilsObjectNameInfoEXT nameInfo{};
    nameInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
    nameInfo.objectType = type;
    nameInfo.objectHandle = handle;
    nameInfo.pObjectName = name;

    s_setObjectName(device, &nameInfo);
}
