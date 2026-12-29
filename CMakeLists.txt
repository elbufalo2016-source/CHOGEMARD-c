cmake_minimum_required(VERSION 3.22)
project(Chogemard VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Chogemard
  PRODUCT_NAME "CHOGEMARD PREMIUM EQUALIZER"
  COMPANY_NAME "Chogemard"
  PLUGIN_MANUFACTURER_CODE Chgm
  PLUGIN_CODE Chg1
  FORMATS VST3 AU Standalone)

target_sources(Chogemard PRIVATE Source/Plugin.cpp)
target_compile_definitions(Chogemard PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
if(MSVC)
  target_compile_options(Chogemard PUBLIC /utf-8)
endif()
target_link_libraries(Chogemard PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
