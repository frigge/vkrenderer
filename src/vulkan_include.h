#pragma once

#ifdef linux
#define VKR_DLL_EXPORT /**/
#elif defined(WIN32)
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#ifdef VKR_LIB
#define VKR_DLL_EXPORT __declspec(dllexport)
#else
#define VKR_DLL_EXPORT __declspec(dllimport)
#endif
#ifndef NDEBUG
#define DEBUG
#endif
#endif

#include "vulkan/vulkan.hpp"
