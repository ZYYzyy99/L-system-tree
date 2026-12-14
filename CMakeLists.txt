cmake_minimum_required(VERSION 3.21)
project(LSystemTree LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

set(LSYS_OUT "${CMAKE_SOURCE_DIR}/Release" CACHE PATH "Runtime and shader output directory")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${LSYS_OUT})
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_cfg} ${LSYS_OUT})
endforeach()

set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
add_subdirectory(Code/include/glfw glfw_build EXCLUDE_FROM_ALL)

# ---- Dear ImGui ----
set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/Code/include/imgui)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

file(GLOB_RECURSE SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/Code/src/*.cpp)
add_executable(LSystemTree ${SRC})
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT LSystemTree)
set_property(TARGET LSystemTree PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:LSystemTree>")
target_include_directories(LSystemTree PRIVATE
    ${CMAKE_SOURCE_DIR}/Code/include
    ${CMAKE_SOURCE_DIR}/Code/include/stb
    ${CMAKE_SOURCE_DIR}/Code/include)
target_link_libraries(LSystemTree PRIVATE glfw opengl32 imgui)
if(MSVC)
    target_compile_options(LSystemTree PRIVATE /utf-8)
endif()

add_custom_command(TARGET LSystemTree POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/Code/shaders ${LSYS_OUT}/shaders
    COMMENT "Copying shaders -> Release/shaders")

option(LSYS_BUILD_TESTS "Build CPU tree geometry checks" OFF)
if(LSYS_BUILD_TESTS)
    enable_testing()
    add_executable(TreeGeometryChecks
        tests/tree_geometry_check.cpp
        Code/src/LSystem.cpp
        Code/src/TreeGeometry.cpp)
    target_include_directories(TreeGeometryChecks PRIVATE ${CMAKE_SOURCE_DIR}/Code/include)
    if(MSVC)
        target_compile_options(TreeGeometryChecks PRIVATE /utf-8)
    endif()
    add_test(NAME TreeGeometryChecks COMMAND TreeGeometryChecks)

    add_executable(PresentationChecks tests/presentation_check.cpp
        Code/src/Presentation.cpp Code/src/Camera.cpp Code/src/Season.cpp)
    target_include_directories(PresentationChecks PRIVATE ${CMAKE_SOURCE_DIR}/Code/include)
    target_link_libraries(PresentationChecks PRIVATE imgui opengl32)
    if(MSVC)
        target_compile_options(PresentationChecks PRIVATE /utf-8)
    endif()
    add_test(NAME PresentationChecks COMMAND PresentationChecks)
endif()


