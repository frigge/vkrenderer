#pragma once

#ifdef linux
#define VKR_DLL_EXPORT /**/
#elif defined(WIN32)
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#ifdef MT_CORE_LIB
#define MT_DLL_EXPORT __declspec(dllexport)
#else
#define MT_DLL_EXPORT __declspec(dllimport)
#endif
#endif

#include "vulkan/vulkan.hpp"
