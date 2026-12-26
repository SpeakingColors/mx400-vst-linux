cmake_minimum_required(VERSION 3.22)
project(MX400Controller VERSION 0.2.5 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Core checks (no JUCE, no hardware): ctest, or sh tests/run.sh
enable_testing()
add_executable(mx400_test_core tests/test_core.cpp)
if(MSVC)
  target_compile_options(mx400_test_core PRIVATE /W4)
else()
  target_compile_options(mx400_test_core PRIVATE -Wall -Wextra)
endif()
add_test(NAME core COMMAND mx400_test_core)

# Plugin. Pass -DMX400_JUCE_DIR=/path/to/JUCE and -DFETCHCONTENT_SOURCE_DIR_CAT_UI=/path/to/cat-ui for local sources.
option(MX400_BUILD_PLUGIN "Build the VST3 plugin and standalone app" ON)
if(MX400_BUILD_PLUGIN)
  if(MX400_JUCE_DIR)
    add_subdirectory(${MX400_JUCE_DIR} juce)
    set(MX400_JUCE ${MX400_JUCE_DIR})
  else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.16-security GIT_SHALLOW ON)
    FetchContent_MakeAvailable(juce)
    set(MX400_JUCE ${juce_SOURCE_DIR})
  endif()
  include(cmake/HostKeys.cmake)   # the DAW keeps the computer keyboard on Linux
  s87_host_keys(${MX400_JUCE})
  include(FetchContent)
  FetchContent_Declare(cat_ui GIT_REPOSITORY https://github.com/SpeakingColors/cat-ui GIT_TAG 70a235c3f3f776b9c88fdafc9f8453554aae7de2)
  FetchContent_MakeAvailable(cat_ui)
  # CLAP version of the plugin (MIT licensed wrapper), pinned to one commit
  FetchContent_Declare(clap_juce GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions GIT_TAG cacbc07d54a86f35c2c4430ab37cdb57b6b746da)
  FetchContent_MakeAvailable(clap_juce)

  # JACK lets Direct I/O use any PipeWire channel on Linux. It is looked up when the plugin runs, so nobody has to install it.
  if(UNIX AND NOT APPLE)
    include(CheckIncludeFile)
    check_include_file(jack/jack.h MX400_HAVE_JACK)
    if(MX400_HAVE_JACK)
      add_compile_definitions(JUCE_JACK=1)
    endif()
  endif()

  juce_add_plugin(MX400Controller
    COMPANY_NAME "Studio 87"
    BUNDLE_ID "com.studio87.mx400controller"
    PLUGIN_MANUFACTURER_CODE Spkc
    PLUGIN_CODE MxCt
    FORMATS VST3 Standalone
    PRODUCT_NAME "MX400 Controller"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
    COPY_PLUGIN_AFTER_BUILD FALSE)

  target_sources(MX400Controller PRIVATE src/plugin/PluginProcessor.cpp src/plugin/PluginEditor.cpp)
  target_include_directories(MX400Controller PRIVATE src)
  target_compile_definitions(MX400Controller PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_link_libraries(MX400Controller PRIVATE
    cat_ui juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  clap_juce_extensions_plugin(TARGET MX400Controller CLAP_ID "com.studio87.mx400controller" CLAP_FEATURES audio-effect multi-effects)
  # Processor checks (parameters to MIDI, no send on load): console app, runs offline.
  option(MX400_BUILD_PLUGIN_TEST "Build the processor test" ON)
  if(MX400_BUILD_PLUGIN_TEST)
    juce_add_console_app(MX400PluginTest PRODUCT_NAME "MX400PluginTest")
    target_sources(MX400PluginTest PRIVATE tests/plugin_test.cpp src/plugin/PluginProcessor.cpp src/plugin/PluginEditor.cpp)
    target_include_directories(MX400PluginTest PRIVATE src)
    target_compile_definitions(MX400PluginTest PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
      JucePlugin_VersionString=\"${PROJECT_VERSION}\")
    target_link_libraries(MX400PluginTest PRIVATE cat_ui juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
  endif()
    if(UNIX AND NOT APPLE)      # who gets the computer keyboard while the plugin window is used, with real clicks and keys: build with --target keys_test, run with xvfb-run
        juce_add_console_app(keys_test PRODUCT_NAME keys_test)
        target_sources(keys_test PRIVATE tests/linux_keys.cpp src/plugin/PluginProcessor.cpp src/plugin/PluginEditor.cpp)
        target_include_directories(keys_test PRIVATE src)
        target_compile_definitions(keys_test PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_VersionString=\"${PROJECT_VERSION}\")
        target_link_libraries(keys_test PRIVATE cat_ui juce::juce_audio_utils juce::juce_recommended_config_flags X11 Xtst)
        set_target_properties(keys_test PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endif()
  # Screenshot tool: renders the real editor to PNG (docs and manual). Off by default.
  option(MX400_BUILD_TOOLS "Build the screenshot tool" OFF)
  if(MX400_BUILD_TOOLS)
    juce_add_console_app(MX400Screenshots PRODUCT_NAME "MX400Screenshots")
    target_sources(MX400Screenshots PRIVATE tools/screenshot.cpp src/plugin/PluginProcessor.cpp src/plugin/PluginEditor.cpp)
    target_include_directories(MX400Screenshots PRIVATE src)
    target_compile_definitions(MX400Screenshots PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
      JucePlugin_VersionString=\"${PROJECT_VERSION}\")
    target_link_libraries(MX400Screenshots PRIVATE cat_ui juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
  endif()
endif()
