cmake_minimum_required(VERSION 3.20)
project(solarsystem C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

find_package(Vulkan REQUIRED)
find_package(Threads REQUIRED)

if(NOT WIN32)
    find_package(XCB REQUIRED)
endif()

# Base framework (Sascha Willems + ImGui + KTX) — untouched integration
file(GLOB BASE_SRC
    "${CMAKE_CURRENT_SOURCE_DIR}/base/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/imgui/*.cpp"
)

set(KTX_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/lib/texture.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/lib/hashlist.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/lib/checkheader.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/lib/swap.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/lib/memstream.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/lib/filestream.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/lib/vkloader.c"
)

add_library(base STATIC ${BASE_SRC} ${KTX_SOURCES})
target_include_directories(base PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/base"
    "${CMAKE_CURRENT_SOURCE_DIR}/external"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/glm"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/imgui"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/ktx/other_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/tinygltf"
)
target_compile_definitions(base PUBLIC
    VK_EXAMPLE_ASSETS_DIR="./assets/"
    VK_EXAMPLE_SHADERS_DIR="./shaders/"
    GLM_FORCE_RADIANS
    GLM_FORCE_DEPTH_ZERO_TO_ONE
    GLM_ENABLE_EXPERIMENTAL
)

if(WIN32)
    target_compile_definitions(base PUBLIC
        VK_USE_PLATFORM_WIN32_KHR
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _USE_MATH_DEFINES
        _CRT_SECURE_NO_WARNINGS
    )
    target_link_libraries(base PUBLIC Vulkan::Vulkan Threads::Threads)
else()
    target_compile_definitions(base PUBLIC VK_USE_PLATFORM_XCB_KHR)
    target_include_directories(base PUBLIC ${XCB_INCLUDE_DIRS})
    target_link_libraries(base PUBLIC Vulkan::Vulkan Threads::Threads ${XCB_LIBRARIES})
endif()

# Game executable
set(GAME_SRC
    "${CMAKE_CURRENT_SOURCE_DIR}/src/GameState.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Renderer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp"
)

if(WIN32)
    add_executable(solarsystem WIN32 ${GAME_SRC})
else()
    add_executable(solarsystem ${GAME_SRC})
endif()

target_include_directories(solarsystem PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(solarsystem PRIVATE base)

if(MSVC)
    target_compile_options(solarsystem PRIVATE /W3 /permissive-)
else()
    target_compile_options(solarsystem PRIVATE -Wall -Wextra)
endif()

set_target_properties(solarsystem PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}"
)

# Shader compilation (GLSL 450 -> SPIR-V Vulkan 1.0) into ${CMAKE_BINARY_DIR}/shaders/spv/
find_program(GLSLC glslc
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin"
)
find_program(GLSLANG_VALIDATOR glslangValidator
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin"
)

if(NOT GLSLC AND NOT GLSLANG_VALIDATOR)
    message(FATAL_ERROR "Neither glslc nor glslangValidator was found. Install the Vulkan SDK.")
endif()

file(GLOB SHADER_SOURCES
    "${CMAKE_SOURCE_DIR}/shaders/glsl/*.vert"
    "${CMAKE_SOURCE_DIR}/shaders/glsl/*.frag"
    "${CMAKE_SOURCE_DIR}/shaders/glsl/*.comp"
)

set(SPV_DIR "${CMAKE_BINARY_DIR}/shaders/spv")
set(SPV_SHADERS "")
foreach(SHADER ${SHADER_SOURCES})
    get_filename_component(FNAME "${SHADER}" NAME)
    set(OUT "${SPV_DIR}/${FNAME}.spv")
    if(GLSLC)
        add_custom_command(
            OUTPUT "${OUT}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${SPV_DIR}"
            COMMAND "${GLSLC}" --target-env=vulkan1.0 "${SHADER}" -o "${OUT}"
            DEPENDS "${SHADER}"
            COMMENT "Compiling shader ${FNAME} (glslc)"
        )
    else()
        add_custom_command(
            OUTPUT "${OUT}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${SPV_DIR}"
            COMMAND "${GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 "${SHADER}" -o "${OUT}"
            DEPENDS "${SHADER}"
            COMMENT "Compiling shader ${FNAME} (glslangValidator)"
        )
    endif()
    list(APPEND SPV_SHADERS "${OUT}")
endforeach()

add_custom_target(solarsystem_shaders ALL DEPENDS ${SPV_SHADERS})
add_dependencies(solarsystem solarsystem_shaders)

add_custom_command(TARGET solarsystem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets" "${CMAKE_BINARY_DIR}/assets"
    COMMENT "Copying assets alongside executable"
)
# Kopia shaderow ImGui do sciezki oczekiwanej przez base/vulkanexamplebase.cpp
add_custom_command(
    OUTPUT
        "${CMAKE_BINARY_DIR}/shaders/glsl/base/uioverlay.vert.spv"
        "${CMAKE_BINARY_DIR}/shaders/glsl/base/uioverlay.frag.spv"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/shaders/glsl/base"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${SPV_DIR}/uioverlay.vert.spv"
        "${SPV_DIR}/uioverlay.frag.spv"
        "${CMAKE_BINARY_DIR}/shaders/glsl/base/"
    DEPENDS
        "${SPV_DIR}/uioverlay.vert.spv"
        "${SPV_DIR}/uioverlay.frag.spv"
    COMMENT "Copying UI overlay shaders to shaders/glsl/base/"
)
add_custom_target(uioverlay_spv_copy ALL DEPENDS
    "${CMAKE_BINARY_DIR}/shaders/glsl/base/uioverlay.vert.spv"
    "${CMAKE_BINARY_DIR}/shaders/glsl/base/uioverlay.frag.spv"
)
add_dependencies(uioverlay_spv_copy solarsystem_shaders)
add_dependencies(solarsystem uioverlay_spv_copy)
