cmake_minimum_required(VERSION 3.25)
project(betacraft-launcher VERSION 2.0 LANGUAGES CXX)

include(cmake/PrepareVersion.cmake)

add_subdirectory(core)
add_subdirectory(ui-qt6)