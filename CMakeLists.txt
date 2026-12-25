cmake_minimum_required(VERSION 3.22)

# Statische MSVC-Runtime: das Plugin braucht kein extra VC++-Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Versionsnummer kommt aus der Datei VERSION (wird beim Release hochgezählt)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION LIMIT_COUNT 1)
string(STRIP "${APP_VERSION}" APP_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(PbGeode VERSION ${APP_VERSION})

add_subdirectory(libs/JUCE)
include(design/DesignSystem.cmake)
include(kit/PbKit.cmake)

pb_add_plugin(PbGeode
    NAME        "FH Geode"
    CODE        Geod
    MIDI_INPUT
    CATEGORIES  Fx Filter
    SOURCES     Source/GeodeDsp.cpp Source/Plugin.cpp
    DSP_SOURCES Source/GeodeDsp.cpp
    TEST        Tests/GeodeTest.cpp
    STRINGS     Source/Strings.cpp)

# Eigene Schrift des Looks (Marcellus, OFL: Resources/fonts/OFL-Marcellus.txt)
juce_add_binary_data(PbGeodeFonts HEADER_NAME GeodeFonts.h NAMESPACE GeodeFonts SOURCES Resources/fonts/Marcellus-Regular.ttf)
set_target_properties(PbGeodeFonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
target_link_libraries(PbGeode PRIVATE PbGeodeFonts)

design_system_add_test()
