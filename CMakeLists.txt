cmake_minimum_required(VERSION 3.16)
project(plugintester CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# AWS SDK for C++ (S3 component). Easiest install path is vcpkg:
#     vcpkg install aws-sdk-cpp[s3]
# then configure CMake with:
#     -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
find_package(AWSSDK REQUIRED COMPONENTS s3)

add_executable(plugintester
        src/main.cpp
        src/Logger.cpp
        src/Config.cpp
        src/PluginValidator.cpp
        src/StateStore.cpp
        src/S3Watcher.cpp
        src/PluginInstaller.cpp
        src/ServerController.cpp
)

target_include_directories(plugintester PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(plugintester PRIVATE ${AWSSDK_LINK_LIBRARIES})

if (WIN32)
    # Advapi32 provides the Service Control Manager APIs used by ServerController.
    target_link_libraries(plugintester PRIVATE Advapi32)
endif ()

# NOTE on architecture:
#   This installer does NOT load plugin DLLs (it parses their PE headers), so the
#   installer itself can be built x64. The plugins it deploys must still be x86
#   (i386) to match the 32-bit MT4 server - that is enforced at runtime by
#   PluginValidator when installer.require_x86 = true.
