cmake_minimum_required(VERSION 3.12)

project(vulkan_helloworld)

find_package(Vulkan REQUIRED)
find_package(glfw3 REQUIRED)
find_package(assimp REQUIRED)

set(files
  src/assimploader.cpp
  src/context.cpp
  src/main.cpp
  src/pipeline.cpp
  src/renderer.cpp
  src/renderpass.cpp
  src/swapchain.cpp
  src/vkmesh.cpp
  )

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  message("Debug Build")
  add_definitions("-O0 -DDEBUG")
endif()

file(GLOB shader_src "src/shaders/*.vert" "src/shaders/*.frag")

foreach(shader ${shader_src})
  get_filename_component(filename ${shader} NAME)
  add_custom_command(
	COMMAND glslangValidator -V ${shader} -o ${CMAKE_BINARY_DIR}/shaders/${filename}.spv
	OUTPUT ${filename}.spv
	MAIN_DEPENDENCY ${shader}
	USES_TERMINAL)

  list(APPEND shaders ${shader})
endforeach(shader)

add_executable(vulkan_helloworld ${files} ${shaders})

link_directories(${ASSIMP_LIBRARY_DIRS})

target_link_libraries(vulkan_helloworld PUBLIC
  ${ASSIMP_LIBRARIES}
  # ${Vulkan_LIBRARY}
  ${Vulkan_LIBRARIES}
  glfw)

target_include_directories(vulkan_helloworld PUBLIC
  libs/include
  Vulkan::Vulkan
  libs/Vookoo/include
  libs/VulkanMemoryAllocator/src)

