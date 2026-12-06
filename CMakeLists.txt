cmake_minimum_required(VERSION 3.22)

# Statische MSVC-Runtime: das Plugin braucht kein extra VC++-Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Versionsnummer kommt aus der Datei VERSION (wird beim Release hochgezählt)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION LIMIT_COUNT 1)
string(STRIP "${APP_VERSION}" APP_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(PbBoom VERSION ${APP_VERSION})

add_subdirectory(libs/JUCE)
include(design/DesignSystem.cmake)
include(kit/PbKit.cmake)

pb_add_plugin(PbBoom
    NAME        "FH Boom"
    CODE        Boom
    CATEGORIES  Fx Dynamics
    SOURCES     Source/BoomDsp.cpp Source/BoomUi.cpp Source/BoomEditor.cpp Source/Plugin.cpp
    DSP_SOURCES Source/BoomDsp.cpp
    TEST        Tests/BoomTest.cpp
    STRINGS     Source/Strings.cpp)

# Oberfläche: Texturen und Schriften (Russo One, Barlow Condensed, Share Tech Mono - alle OFL, siehe Resources/fonts)
juce_add_binary_data(PbBoomAssets
    HEADER_NAME BoomAssets.h
    NAMESPACE BoomAssets
    SOURCES
        Resources/ui/alu.png Resources/ui/chassis.png Resources/ui/grain.png
        Resources/ui/cap.png Resources/ui/glass.png Resources/ui/screw.png
        Resources/fonts/RussoOne-Regular.ttf Resources/fonts/BarlowCondensed-SemiBold.ttf
        Resources/fonts/BarlowCondensed-Bold.ttf Resources/fonts/ShareTechMono-Regular.ttf)
set_target_properties(PbBoomAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
target_link_libraries(PbBoom PRIVATE PbBoomAssets)

design_system_add_test()
