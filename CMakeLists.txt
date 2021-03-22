cmake_minimum_required(VERSION 3.10)

project(vkrenderer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (WIN32)
	add_definitions(-DNOMINMAX -DWIN32_LEAN_AND_MEAN /MP)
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
  find_package(Vulkan REQUIRED )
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

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  message("Debug Build")
  add_definitions("-O0 -DDEBUG")
  # add_definitions("-DTRACY_ENABLE")
	# set(tracy_files
	# libs/tracy/TracyClient.cpp)

endif()

add_library(vkr STATIC ${files} ${tracy_files})

if (EXCLUSIVE_EXPERIMENT)
  target_compile_definitions(vkr PRIVATE -DEXCLUSIVE_EXPERIMENT)
else()
  target_compile_definitions(vkr PRIVATE -DVKR_LIB)
  set_property(TARGET vkr PROPERTY POSITION_INDEPENDENT_CODE ON)
endif()

set_property(TARGET vkr PROPERTY CXX_STANDARD 17)
if (WITH_CUDA)
  set_property(TARGET vkr PROPERTY CUDA_SEPARABLE_COMPILATION ${MT_CUDA_USE_SEPARABLE_COMPILATION})
  target_link_libraries(vkr PUBLIC ${CUDA_LIBRARIES})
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
  libs/VulkanMemoryAllocator/src)

if (WIN32)
	target_include_directories(vkr PUBLIC)
endif(WIN32)

