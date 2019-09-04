cmake_minimum_required(VERSION 3.10)

project(vkrenderer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED)
find_package(assimp REQUIRED)

set(files
  src/assimploader.cpp
  src/context.cpp
  src/img_io.cpp
  src/pipeline.cpp
  src/renderer.cpp
  src/renderpass.cpp
  src/rendergraph.cpp
  src/parser_base.cpp
  src/rendergraph_parser.cpp
  src/swapchain.cpp
  src/texture.cpp
  src/vkmesh.cpp
  )

option(BUILD_TEST_APP "build test application" OFF)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  message("Debug Build")
  add_definitions("-O0 -DDEBUG")
  # add_definitions("-DTRACY_ENABLE")
	# set(tracy_files
	# libs/tracy/TracyClient.cpp)

endif()

add_subdirectory("libs/include/fmt")

add_library(vkr ${files} ${tracy_files})

set_property(TARGET vkr PROPERTY CXX_STANDARD 17)

link_directories(${ASSIMP_LIBRARY_DIRS})

target_link_libraries(vkr PUBLIC
  ${ASSIMP_LIBRARIES}
  ${Vulkan_LIBRARIES}
  fmt::fmt)

target_include_directories(vkr PUBLIC
  libs/include
  libs/include/container
  libs/include/gli
  Vulkan::Vulkan
  libs/VulkanMemoryAllocator/src)

if (BUILD_TEST_APP)
	find_package(glfw3 REQUIRED)

	set(shader_src
	shaders/gbuffer.vert
	shaders/gbuffer.frag
	shaders/deferred.vert
	shaders/deferred.frag
	)

	foreach(shader ${shader_src})
	get_filename_component(filename ${shader} NAME)
	add_custom_command(
		COMMAND glslc ${shader} -o ${CMAKE_BINARY_DIR}/shaders/${filename}.spv
		OUTPUT ${filename}.spv
		MAIN_DEPENDENCY ${shader}
		USES_TERMINAL)

	list(APPEND shaders ${shader})
	endforeach(shader)

	add_executable(vkr_test ${files} src/main.cpp ${tracy_files} ${shaders})

	set_property(TARGET vkr_test PROPERTY CXX_STANDARD 17)
	target_link_libraries(vkr_test PUBLIC
	${ASSIMP_LIBRARIES}
	${Vulkan_LIBRARIES}
	# pthread
	# dl
	glfw)

	target_include_directories(vkr_test PUBLIC
	libs/include
	libs/include/gli
	Vulkan::Vulkan
	libs/VulkanMemoryAllocator/src)
endif()
