cmake_minimum_required(VERSION 3.10)

project(vkrenderer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED)

#[
set(PAX_LIB_DIR ${CMAKE_SOURCE_DIR}/../lib)
set(ASSIMP_DIRECTORY ${PAX_LIB_DIR}/assimp)
set(ASSIMP_BUILD_DIRECTORY ${ASSIMP_DIRECTORY})
set(ASSIMP_LINK_DIRECTORIES)
set(ASSIMP_LIBRARIES)

if (WIN32)
	message("Building PaxAssimp with MSVC - Release")
	set(ASSIMP_BUILD_DIRECTORY ${ASSIMP_DIRECTORY}/cmake-build-release-msvc)
	set(ASSIMP_LIBRARY_NAME assimp-vc142-mt.lib)
	set(ASSIMP_IRRXML_NAME IrrXML.lib)
	set(ASSIMP_ZLIB_NAME zlibstatic.lib)

	set(ASSIMP_IRRXML_DIR ${ASSIMP_BUILD_DIRECTORY}/contrib/irrXML)
	set(ASSIMP_ZLIB_DIR   ${ASSIMP_BUILD_DIRECTORY}/contrib/zlib)

	set(ASSIMP_LINK_DIRECTORIES
			${ASSIMP_LINK_DIRECTORIES}
			${ASSIMP_IRRXML_DIR}
			${ASSIMP_ZLIB_DIR})

	set(ASSIMP_LIBRARIES
			${ASSIMP_LIBRARIES}
			${ASSIMP_BUILD_DIRECTORY}/code/${ASSIMP_LIBRARY_NAME}
			${ASSIMP_IRRXML_DIR}/${ASSIMP_IRRXML_NAME}
			${ASSIMP_ZLIB_DIR}/${ASSIMP_ZLIB_NAME})

	set(ASSIMP_LIBRARIES ${ASSIMP_LIBRARIES} PARENT_SCOPE)

	# Set vars of find script
	# ASSIMP_LIBRARIES is already set
	set(ASSIMP_LIBRARY_DIRS ${ASSIMP_LINK_DIRECTORIES})
elseif(UNIX)
	find_package(assimp REQUIRED)
endif(WIN32)
#]]

set(files
  src/accelerationstructure.cpp
  src/assimploader.cpp
  src/context.cpp
  src/img_io.cpp
  src/parser_base.cpp
  src/pipeline.cpp
  src/renderer.cpp
  src/rendergraph.cpp
  src/rendergraph_parser.cpp
  src/renderpass.cpp
  src/swapchain.cpp
  src/texture.cpp
  src/vkallocator.cpp
  )

option(BUILD_TEST_APP "build test application" OFF)
add_definitions("-fPIC")

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  message("Debug Build")
  add_definitions("-O0 -DDEBUG")
  # add_definitions("-DTRACY_ENABLE")
	# set(tracy_files
	# libs/tracy/TracyClient.cpp)

endif()

add_library(vkr ${files} ${tracy_files})

set_property(TARGET vkr PROPERTY CXX_STANDARD 17)

#link_directories(${ASSIMP_LIBRARY_DIRS})

target_link_libraries(vkr PUBLIC ${ASSIMP_LIBRARIES} ${Vulkan_LIBRARIES})

message("Vulkan_LIBRARIES = ${Vulkan_LIBRARIES}")

target_include_directories(vkr PUBLIC
  libs/include
  libs/include/container
  libs/include/gli
  ${Vulkan_INCLUDE_DIR}
  libs/VulkanMemoryAllocator/src)

if (WIN32)
	message("Including assimp at ${ASSIMP_DIRECTORY} and ${ASSIMP_BUILD_DIRECTORY}")
	target_include_directories(vkr PUBLIC ${ASSIMP_DIRECTORY}/include ${ASSIMP_BUILD_DIRECTORY}/include)
endif(WIN32)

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
