cmake_minimum_required(VERSION 3.25)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 11)

project(core)

include(cmake/PrepareDefinitions.cmake)
include(cmake/PrepareDependencies.cmake)

file(GLOB_RECURSE core_src "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/network/Http.cpp" PROPERTIES
    COMPILE_DEFINITIONS "BETACRAFT_FULL_VERSION=\"${BETACRAFT_FULL_VERSION}\""
)

add_library(core STATIC ${core_src})

target_link_libraries(core PUBLIC wolfssl cpr archive_static)

target_include_directories(core PUBLIC externals/nlohmann)
target_include_directories(core PUBLIC externals/gulrak)
target_include_directories(core PUBLIC src)
