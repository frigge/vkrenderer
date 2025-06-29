#pragma once

#define VULKAN_HPP_NO_EXCEPTIONS
#define VKR_DLL_EXPORT /**/
#ifdef WIN32
	#define WINDOWS_LEAN_AND_MEAN
	#define NOMINMAX
    #include <Windows.h>
    #undef near
    #undef far
	#undef MemoryBarrier

    #if !defined(NDEBUG) && !defined(DEBUG)
        #define DEBUG
    #endif

    #undef VKR_DLL_EXPORT
    #ifdef EXCLUSIVE_EXPERIMENT
        #define VKR_DLL_EXPORT /**/
    #else
        #ifdef VKR_LIB
            #define VKR_DLL_EXPORT __declspec(dllexport)
        #else
            #define VKR_DLL_EXPORT __declspec(dllimport)
        #endif
    #endif // EXCLUSIVE_EXPERIMENT
#endif // WIN32

#include "vulkan/vulkan.hpp"

#if defined(DEBUG)
	#define CHECK_VK_ERROR(x) assert((VkResult)x == VK_SUCCESS)
#else
	#define CHECK_VK_ERROR(x) (void)x
#endif
