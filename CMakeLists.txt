cmake_minimum_required(VERSION 3.25)
project(StudioLED VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(NOT WIN32 AND NOT APPLE)
    message(FATAL_ERROR "Studio LED needs Windows or macOS.")
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

file(GLOB LANGUAGES CONFIGURE_DEPENDS Languages/*.txt)
juce_add_binary_data(StudioLEDWords HEADER_NAME Words.h NAMESPACE Words SOURCES ${LANGUAGES})

set(ENGINE Source/Core.cpp Source/Beat.cpp Source/Scenes.cpp Source/Studio.cpp Source/Loudness.cpp Source/Stereo.cpp Source/Learn.cpp Source/Language.cpp Source/Weather.cpp Source/Printer.cpp Source/Guard.cpp Source/Presets.cpp Source/AiState.cpp Source/AiViews.cpp)
if(APPLE)
    set(SYSTEM Source/PanelLinkMac.mm Source/LoopbackMac.cpp Source/KobraLinkMac.cpp)
    set_source_files_properties(Source/PanelLinkMac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
else()
    set(SYSTEM Source/PanelLink.cpp Source/Loopback.cpp Source/KobraLink.cpp)
endif()
set(SHARED ${ENGINE} ${SYSTEM} Source/AiLink.cpp Source/Remote.cpp Source/ClaudeSetup.cpp Source/Processor.cpp Source/Editor.cpp)

juce_add_plugin(StudioLED
    PRODUCT_NAME             "Studio LED"
    COMPANY_NAME             "John Consalvo"
    BUNDLE_ID                "com.johnconsalvo.studioled"
    PLUGIN_MANUFACTURER_CODE Jcns
    PLUGIN_CODE              SLed
    FORMATS                  VST3
    IS_SYNTH                 FALSE
    NEEDS_MIDI_INPUT         FALSE
    VST3_CATEGORIES          Fx Analyzer
    COPY_PLUGIN_AFTER_BUILD  FALSE)
target_sources(StudioLED PRIVATE ${SHARED})

juce_add_gui_app(StudioLEDApp
    PRODUCT_NAME  "Studio LED"
    COMPANY_NAME  "John Consalvo"
    BUNDLE_ID     "com.johnconsalvo.studioled.app"
    BLUETOOTH_PERMISSION_ENABLED TRUE
    BLUETOOTH_PERMISSION_TEXT "Studio LED sends the picture to your LED panel."
    ICON_BIG      "${CMAKE_CURRENT_SOURCE_DIR}/Source/icon.png")
target_sources(StudioLEDApp PRIVATE ${SHARED} Source/App.cpp)

juce_add_console_app(StudioLEDMcp PRODUCT_NAME "StudioLEDMcp")
target_sources(StudioLEDMcp PRIVATE Tools/McpBridge.cpp)
target_compile_definitions(StudioLEDMcp PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 NOMINMAX WIN32_LEAN_AND_MEAN STUDIO_LED_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(StudioLEDMcp PRIVATE /utf-8)
endif()
target_link_libraries(StudioLEDMcp PRIVATE juce::juce_events PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

juce_add_console_app(StudioLEDTests PRODUCT_NAME "StudioLEDTests")
target_sources(StudioLEDTests PRIVATE ${SHARED} Tests/Tests.cpp Tests/WindowTests.cpp Tests/RemoteTests.cpp Tests/TrayTests.cpp)
target_compile_definitions(StudioLEDTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)

foreach(T StudioLED StudioLEDApp StudioLEDTests)
    target_compile_definitions(${T} PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_WINDOWS_MEDIA_FORMAT=1 NOMINMAX WIN32_LEAN_AND_MEAN)
    set_source_files_properties(Source/Editor.cpp Source/App.cpp PROPERTIES COMPILE_DEFINITIONS "STUDIO_LED_VERSION=\"${PROJECT_VERSION}\"")
    if(MSVC)
        target_compile_options(${T} PRIVATE /utf-8 /bigobj)
        target_link_libraries(${T} PRIVATE WindowsApp ole32 secur32 bcrypt)
    else()
        target_link_libraries(${T} PRIVATE "-framework CoreBluetooth")
    endif()
    target_link_libraries(${T}
        PRIVATE StudioLEDWords juce::juce_audio_formats juce::juce_audio_processors juce::juce_cryptography juce::juce_dsp juce::juce_gui_extra
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endforeach()
