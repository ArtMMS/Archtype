#include "renderer/vulkan/vk_common.h"

/* See at_vk_device_lost */
static bool s_device_lost = false;

const char *at_vk_result_string(VkResult result) {
    switch (result) {
        /* Success codes */
        case VK_SUCCESS:                             return "VK_SUCCESS";
        case VK_NOT_READY:                           return "VK_NOT_READY";
        case VK_TIMEOUT:                             return "VK_TIMEOUT";
        case VK_EVENT_SET:                           return "VK_EVENT_SET";
        case VK_EVENT_RESET:                         return "VK_EVENT_RESET";
        case VK_INCOMPLETE:                          return "VK_INCOMPLETE";
        case VK_SUBOPTIMAL_KHR:                      return "VK_SUBOPTIMAL_KHR";
        case VK_PIPELINE_COMPILE_REQUIRED:           return "VK_PIPELINE_COMPILE_REQUIRED";

        /* Errors */
        case VK_ERROR_OUT_OF_HOST_MEMORY:            return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY:          return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        case VK_ERROR_INITIALIZATION_FAILED:         return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_DEVICE_LOST:                   return "VK_ERROR_DEVICE_LOST";
        case VK_ERROR_MEMORY_MAP_FAILED:             return "VK_ERROR_MEMORY_MAP_FAILED";
        case VK_ERROR_LAYER_NOT_PRESENT:             return "VK_ERROR_LAYER_NOT_PRESENT";
        case VK_ERROR_EXTENSION_NOT_PRESENT:         return "VK_ERROR_EXTENSION_NOT_PRESENT";
        case VK_ERROR_FEATURE_NOT_PRESENT:           return "VK_ERROR_FEATURE_NOT_PRESENT";
        case VK_ERROR_INCOMPATIBLE_DRIVER:           return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_TOO_MANY_OBJECTS:              return "VK_ERROR_TOO_MANY_OBJECTS";
        case VK_ERROR_FORMAT_NOT_SUPPORTED:          return "VK_ERROR_FORMAT_NOT_SUPPORTED";
        case VK_ERROR_FRAGMENTED_POOL:               return "VK_ERROR_FRAGMENTED_POOL";
        case VK_ERROR_UNKNOWN:                       return "VK_ERROR_UNKNOWN";
        case VK_ERROR_OUT_OF_POOL_MEMORY:            return "VK_ERROR_OUT_OF_POOL_MEMORY";
        case VK_ERROR_INVALID_EXTERNAL_HANDLE:       return "VK_ERROR_INVALID_EXTERNAL_HANDLE";
        case VK_ERROR_FRAGMENTATION:                 return "VK_ERROR_FRAGMENTATION";
        case VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS:
            return "VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS";

        /* Window system errors */
        case VK_ERROR_SURFACE_LOST_KHR:              return "VK_ERROR_SURFACE_LOST_KHR";
        case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR:      return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
        case VK_ERROR_OUT_OF_DATE_KHR:               return "VK_ERROR_OUT_OF_DATE_KHR";
        case VK_ERROR_INCOMPATIBLE_DISPLAY_KHR:      return "VK_ERROR_INCOMPATIBLE_DISPLAY_KHR";

        default:                                     return "UNKNOWN_VK_RESULT";
    }
}

/* ------------------------------------------------------------------------ */
/* Errors                                                                    */
/* ------------------------------------------------------------------------ */

static void report_device_lost(void) {
    if (s_device_lost) {
        return; /* Every later call fails the same way: said once is enough */
    }
    s_device_lost = true;
    fprintf(stderr,
            "[archtype] ==============================================================\n"
            "[archtype] The GPU was lost (VK_ERROR_DEVICE_LOST): the graphics driver\n"
            "[archtype] stopped responding or was reset, or the GPU was removed.\n"
            "[archtype] Nothing more can be drawn; the window is asked to close.\n"
            "[archtype] If it happens again, update the graphics driver; with\n"
            "[archtype] validation on, look for errors logged before this.\n"
            "[archtype] ==============================================================\n");
}

void at_vk_report_error(const char *call, VkResult result, const char *file, int line) {
    if (result == VK_ERROR_DEVICE_LOST) {
        if (!s_device_lost) {
            fprintf(stderr, "[archtype] Vulkan: %s failed with %s (%s:%d)\n", call,
                    at_vk_result_string(result), file, line);
        }
        report_device_lost();
        return;
    }
    fprintf(stderr, "[archtype] Vulkan: %s failed with %s (%s:%d)\n", call,
            at_vk_result_string(result), file, line);
}

bool at_vk_check_result(const char *call, VkResult result, const char *file, int line) {
    if (result == VK_SUCCESS) {
        return true;
    }
    at_vk_report_error(call, result, file, line);
    return false;
}

bool at_vk_device_lost(void) {
    return s_device_lost;
}

void at_vk_mark_device_lost(void) {
    report_device_lost();
}

void at_vk_clear_device_lost(void) {
    s_device_lost = false;
}

void at_vk_wait_idle(VkDevice device) {
    /* Waits even when the GPU is marked as lost: a lost GPU answers at once */
    /* (with VK_ERROR_DEVICE_LOST, reported only once), and when the loss is */
    /* only simulated, the GPU is still working on what was sent            */
    if (device == VK_NULL_HANDLE) {
        return;
    }
    VkResult result = vkDeviceWaitIdle(device);
    if (result != VK_SUCCESS) {
        AT_VK_LOG_ERROR("vkDeviceWaitIdle", result);
    }
}
