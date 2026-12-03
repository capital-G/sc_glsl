cmake_minimum_required(VERSION 4.4)
project(sc_glsl)

set(CMAKE_CXX_STANDARD 20)

#--------------------- options ---------------------------#

# SuperCollider API:
set(SC_PATH "" CACHE PATH "Path to SuperCollider source code")
if (SC_PATH)
    message(STATUS "SC_PATH: ${SC_PATH}")
else()
    message(WARNING "SC_PATH not set")
endif()

# build Supernova version?
option(SUPERNOVA "Build plugins for supernova" OFF)
message(STATUS "SUPERNOVA: ${SUPERNOVA}")

# default installation path
if (WIN32)
    set(SC_INSTALL_DIR "$ENV{LOCALAPPDATA}/SuperCollider/Extensions/" CACHE PATH "Installation directoy")
elseif(APPLE)
    set(SC_INSTALL_DIR "~/Library/Application Support/SuperCollider/Extensions/" CACHE PATH "Installation directoy")
else()
    set(SC_INSTALL_DIR "~/.local/share/SuperCollider/Extensions/" CACHE PATH "Installation directoy")
endif()
message(STATUS "SC_INSTALL_DIR: ${SC_INSTALL_DIR}")

#--------------------- Libs ---------------------------#

include(FetchContent)
FetchContent_Declare(
        glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG 3.5.1
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

#--------------------- UGen ---------------------------#

# plugin extension
set(CMAKE_SHARED_MODULE_PREFIX "")
if(APPLE OR WIN32)
    set(CMAKE_SHARED_MODULE_SUFFIX ".scx")
endif()

# common properties for scsynth and Supernova UGen
add_library(sc_glsl_common INTERFACE
        src/sc_renderer.cpp
        src/sc_renderer.h)

target_link_libraries(sc_glsl_common INTERFACE glfw
        "-framework OpenGL"
        "-framework Cocoa"
        "-framework IOKit"
)

target_sources(sc_glsl_common INTERFACE
        src/sc_glsl.h src/sc_glsl.cpp
)

target_include_directories(sc_glsl_common INTERFACE "${SC_PATH}/include/plugin_interface")
target_include_directories(sc_glsl_common INTERFACE "${SC_PATH}/include/common")

target_compile_features(sc_glsl_common INTERFACE cxx_std_20)

# the scsynth UGen
add_library(sc_glsl MODULE)

target_link_libraries(sc_glsl PRIVATE sc_glsl_common)


set(INSTALL_DIR "${SC_INSTALL_DIR}/${PROJECT_NAME}")

install(TARGETS sc_glsl LIBRARY DESTINATION "${INSTALL_DIR}/plugins")

install(DIRECTORY "src/Classes" DESTINATION "${INSTALL_DIR}")
install(DIRECTORY "src/HelpSource" DESTINATION "${INSTALL_DIR}")
install(FILES "README.md" "LICENSE" DESTINATION "${INSTALL_DIR}")
