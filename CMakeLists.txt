cmake_minimum_required(VERSION 3.10)

project(vkrenderer)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (WIN32)
	find_package(glm QUIET)
endif()

if (APPLE)
  set(MOLTENVK_REPO_DIR $ENV{MOLTENVK_REPO_DIR} CACHE PATH "MoltenVK Directory")
  set(Vulkan_INCLUDE_DIR ${MOLTENVK_REPO_DIR}/MoltenVK/include/)

  find_library(Vulkan_LIBRARY libvulkan.1.dylib PATHS $ENV{VULKAN_SDK}/lib REQUIRED)
  set(Vulkan_LIBRARIES ${Vulkan_LIBRARY})

  message("MoltenVK repo dir: " ${MOLTENVK_REPO_DIR})
  message("Vulkan include dir: " ${Vulkan_INCLUDE_DIR})
  message("Vulkan library: " ${Vulkan_LIBRARIES})
else ()
  find_package(Vulkan REQUIRED)
endif()

set(files
  src/accelerationstructure.cpp
  src/buffer.cpp
  src/context.cpp
  src/descriptorset.cpp
  src/image.cpp
  src/img_io.cpp
  src/pipeline.cpp
  src/renderer.cpp
  src/rendergraph.cpp
  src/rendergraph_parser.cpp
  src/renderpass.cpp
  src/swapchain.cpp
  src/texture.cpp
  src/vkallocator.cpp
  )

option(WITH_TRACY "with tracy cpu profiler" OFF)
if (WITH_TRACY)
    add_compile_definitions("TRACY_ENABLE")
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/libs/tracy/public)
    set(tracy_files ${CMAKE_CURRENT_SOURCE_DIR}/libs/tracy/public/TracyClient.cpp)
endif ()


# Will this override the definitions added above?
add_library(vkr STATIC ${files} ${tracy_files})
# /MP option only makes sense if compiler is msvc
# Thus https://stackoverflow.com/a/33859728
target_compile_options(vkr PUBLIC $<$<CXX_COMPILER_ID:MSVC>:/MP>)
# should actually be std library query, but oh well
target_compile_options(vkr PUBLIC $<$<CXX_COMPILER_ID:MSVC>:-DNOMINMAX>)
target_compile_options(vkr PUBLIC $<$<CXX_COMPILER_ID:MSVC>:-DWIN32_LEAN_AND_MEAN>)
# https://stackoverflow.com/a/51190178
target_compile_options(vkr PUBLIC $<$<CONFIG:Debug>:-DDEBUG>)
target_compile_options(vkr PUBLIC $<$<CONFIG:Release>:-DNDEBUG>)

target_compile_definitions(vkr PRIVATE -DVKR_LIB)
set_property(TARGET vkr PROPERTY POSITION_INDEPENDENT_CODE ON)
# set_property(TARGET vkr PROPERTY UNITY_BUILD TRUE)

if (WIN32)
  if (${glm_FOUND})
	# If we have the packaged version of glm
	# GLM is header only
	# you don't link against header
	# I have a serious problem with the fact that CMake allows this
	# ... i hate CMake
  # link_libraries is not an alias for -l option
  # It's also linking an imported target, that can have libraries, includes 
  # and even compile options like c++ standards attached to it - it just doesn't use all of them
  # and it's better since it populates Cache variables in case glm is not in the
  # 'standard' package directories, whatever that is for the compiling system anyways
  # Otherwise this whole project would have no explicit dependency and no possibility 
  # to locate glm. It would just fail to find the include, which is way worse imho
	target_link_libraries(vkr PUBLIC glm ${Vulkan_LIBRARIES})
  endif()
endif()

if (WITH_CUDA)
  set_property(TARGET vkr PROPERTY CUDA_SEPARABLE_COMPILATION ${MT_CUDA_USE_SEPARABLE_COMPILATION})
  target_link_libraries(vkr PUBLIC ${CUDA_LIBRARIES})
  target_include_directories(vkr PUBLIC ${CUDA_INCLUDE_DIRS})
endif ()
if (WITH_ROCM)
    target_link_libraries(vkr PUBLIC hip::host)
endif ()

target_link_libraries(vkr PUBLIC ${Vulkan_LIBRARIES})

if (UNIX)
  set_target_properties(vkr PROPERTIES COMPILE_FLAGS -pthread LINK_FLAGS -pthread)
endif()

target_include_directories(vkr PUBLIC
  libs/include
  libs/include/container
  libs/include/gli
  ${Vulkan_INCLUDE_DIR}
  libs/VulkanMemoryAllocator/include)

if (WIN32)
	target_include_directories(vkr PUBLIC)
endif(WIN32)

