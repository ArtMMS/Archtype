#ifndef ARCHTYPE_VK_COMMON_H
#define ARCHTYPE_VK_COMMON_H

/* Shared Vulkan helpers for the engine. Not part of the public API. */

#include <stdio.h>

/* volk includes vulkan.h and loads every Vulkan function at runtime. */
/* Always include volk.h instead of vulkan/vulkan.h in the engine.     */
#include <volk.h>

#include "archtype/core/defines.h"

/* Returns the name of a VkResult, e.g. "VK_ERROR_OUT_OF_HOST_MEMORY". */
const char *at_vk_result_string(VkResult result);

/* Reports a failed Vulkan call: logs it with where it happened, and notes   */
/* VK_ERROR_DEVICE_LOST (see at_vk_device_lost), which is logged only once. */
void at_vk_report_error(const char *call, VkResult result, const char *file, int line);

/* Logs a failed Vulkan call. Use the result to decide what to do next. */
#define AT_VK_LOG_ERROR(call, result) at_vk_report_error(call, result, __FILE__, __LINE__)

/* Checks a call's result: true for VK_SUCCESS, otherwise reports it (as   */
/* AT_VK_LOG_ERROR) and returns false. E.g.                                */
/*   if (!AT_VK_CHECK("vkResetFences", vkResetFences(...))) return false;  */
#define AT_VK_CHECK(call, result) at_vk_check_result(call, result, __FILE__, __LINE__)
bool at_vk_check_result(const char *call, VkResult result, const char *file, int line);

/* True once the GPU was lost (VK_ERROR_DEVICE_LOST: the driver crashed or  */
/* was reset, or the GPU was removed). Nothing can be drawn after that. One  */
/* flag for the whole program: the engine uses one Vulkan device.            */
bool at_vk_device_lost(void);

/* Marks the GPU as lost, as if a call had returned VK_ERROR_DEVICE_LOST */
/* (also used to test what the engine and the game do then).           */
void at_vk_mark_device_lost(void);

/* Forgets a lost GPU: a new device is being created (a new renderer). */
void at_vk_clear_device_lost(void);

/* vkDeviceWaitIdle, with its result checked (a lost GPU answers at once). */
void at_vk_wait_idle(VkDevice device);

#endif /* ARCHTYPE_VK_COMMON_H */
