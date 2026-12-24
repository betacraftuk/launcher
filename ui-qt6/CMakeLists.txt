cmake_minimum_required(VERSION 3.25)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent Svg)
qt_standard_project_setup()

if(APPLE)
    set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "-framework OpenGL")
endif()

add_compile_definitions(QT6_VERSION="${Qt6_VERSION}")
add_compile_definitions(BETACRAFT_VERSION="${BETACRAFT_VERSION}")
if(BETACRAFT_DEV_ENV)
    add_compile_definitions(BETACRAFT_DEV_ENV="ON")
endif()

file(GLOB_RECURSE src "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.qrc" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.ui")
qt_add_executable(betacraft-launcher ${src})

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/widget/AboutWidget.cpp" PROPERTIES
    COMPILE_DEFINITIONS "BETACRAFT_FULL_VERSION=\"${BETACRAFT_FULL_VERSION}\""
)

file(GLOB fa7_icons CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/fa7/*.svg")
qt_add_resources(betacraft-launcher "betacraft-fa7-icons"
    PREFIX "/icons/fa7"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/fa7"
    FILES ${fa7_icons}
)

target_include_directories(betacraft-launcher PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(betacraft-launcher PROPERTIES AUTOUIC_OPTIONS "-tr;uiTr;--include;i18n/UiTranslator.hpp")
target_link_libraries(betacraft-launcher PRIVATE core Qt6::Widgets Qt6::Concurrent Qt6::Svg)
if(MSVC)
    add_compile_definitions(NOMINMAX)
endif()
if(WIN32)
    target_link_libraries(betacraft-launcher PRIVATE dbghelp dwmapi)
    target_sources(betacraft-launcher PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/assets/betacraft.rc")
endif()
set_target_properties(betacraft-launcher PROPERTIES
    OUTPUT_NAME "Betacraft"
    WIN32_EXECUTABLE "$<NOT:$<CONFIG:Debug>>"
    MACOSX_BUNDLE ON
)

if(APPLE)
    set(MACOSX_BUNDLE_ICON_FILE betacraft.icns)

    set(app_icon_macos ${CMAKE_SOURCE_DIR}/ui-qt6/assets/betacraft.icns)
    set_source_files_properties(${app_icon_macos} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")

    set_property(TARGET betacraft-launcher APPEND PROPERTY SOURCES ${app_icon_macos})
endif()
