cmake_minimum_required(VERSION 3.22)
project(ORCLink VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Xcode 27 builds nothing older")

# ── JUCE, pinned (AGPLv3; ORC Link is AGPLv3 too, see LICENSE) ───────────────
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ── the core: protocol, ORC's settings, instances, hub (juce_core only) ──────
# Compiled into each target rather than as a library: JUCE modules are compiled
# into every target that uses them, and a static library would bring a second copy.
set(ORCLINK_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/Json.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/Protocol.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/OrcSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/Instances.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/Hub.cpp
)

set(ORCLINK_COMMON_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    ORCLINK_VERSION="${PROJECT_VERSION}"
)

# ── the two plug-ins ─────────────────────────────────────────────────────────
set(ORCLINK_FORMATS VST3)
if(APPLE)
    list(APPEND ORCLINK_FORMATS AU)
endif()

function(orclink_plugin target product code bundle part_bc)
    juce_add_plugin(${target}
        COMPANY_NAME              "Stoersender"   # as TRAPS, Drums de Lion, Verb de Lion (Frank 17.12.2026)
        COMPANY_WEBSITE           "https://github.com/acklin83/orc-link"
        BUNDLE_ID                 ${bundle}
        PLUGIN_MANUFACTURER_CODE  Strs
        PLUGIN_CODE               ${code}
        IS_SYNTH                  FALSE
        NEEDS_MIDI_INPUT          FALSE
        NEEDS_MIDI_OUTPUT         FALSE
        IS_MIDI_EFFECT            FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD   FALSE
        FORMATS                   ${ORCLINK_FORMATS}
        PRODUCT_NAME              "${product}"
        VST3_CATEGORIES           Fx Tools
        AU_MAIN_TYPE              kAudioUnitType_Effect
    )
    target_sources(${target} PRIVATE
        ${ORCLINK_CORE_SOURCES}
        src/plugin/Processor.cpp
        src/plugin/Editor.cpp
    )
    target_include_directories(${target} PRIVATE src)
    target_compile_definitions(${target} PUBLIC ${ORCLINK_COMMON_DEFS} ORCLINK_PART_BC=${part_bc})
    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags
    )
endfunction()

orclink_plugin(ORCLink    "ORC Link"     OrcL ch.stoersender.orclink    0)
orclink_plugin(ORCLinkBus "ORC Link Bus" OrcB ch.stoersender.orclinkbus 1)

# ── tests: console programs on juce_core, run by ctest ───────────────────────
enable_testing()

function(orclink_console target)
    juce_add_console_app(${target} PRODUCT_NAME ${target})
    target_sources(${target} PRIVATE ${ARGN})
    target_include_directories(${target} PRIVATE src tests)
    target_compile_definitions(${target} PRIVATE ${ORCLINK_COMMON_DEFS} JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(${target}
        PRIVATE juce::juce_core
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endfunction()

foreach(t json settings instances hub)
    orclink_console(test_${t} tests/test_${t}.cpp ${ORCLINK_CORE_SOURCES})
    add_test(NAME ${t} COMMAND test_${t})
endforeach()

# A hub with instances, as a plug-in would run it, against any ORC (daw_check).
orclink_console(hub_probe tools/hub_probe.cpp ${ORCLINK_CORE_SOURCES})

# Loads the built plug-ins through JUCE's hosting and checks the audio passes unchanged.
juce_add_console_app(host_check PRODUCT_NAME host_check)
target_sources(host_check PRIVATE tools/host_check.cpp)
target_compile_definitions(host_check PRIVATE ${ORCLINK_COMMON_DEFS} JUCE_STANDALONE_APPLICATION=1
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1)
target_link_libraries(host_check
    PRIVATE juce::juce_audio_processors juce::juce_audio_formats
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(APPLE)
    # AU hosting's generic editor lives in CoreAudioKit.
    target_link_libraries(host_check PRIVATE "-framework CoreAudioKit")
endif()
