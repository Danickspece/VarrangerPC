cmake_minimum_required(VERSION 3.22)
project(VarrangerPC VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 29396c22c93392d6738e021b83196283d6e4d850
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(VarrangerPC PRODUCT_NAME "VarrangerPC")
juce_generate_juce_header(VarrangerPC)
target_sources(VarrangerPC PRIVATE Source/Main.cpp)
target_include_directories(VarrangerPC PRIVATE ThirdParty/TinySoundFont)
target_compile_definitions(VarrangerPC PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_WINDOWS_MEDIA_FORMAT=1)
target_link_libraries(VarrangerPC PRIVATE juce::juce_audio_utils juce::juce_audio_devices juce::juce_gui_extra)

include(CTest)
if(BUILD_TESTING)
  foreach(test_name IN ITEMS ChordDetectorTests StyleEngineTests YamahaStyleReaderTests StemAnalyzerTests)
    add_executable(${test_name} tests/${test_name}.cpp)
    target_include_directories(${test_name} PRIVATE Source)
    add_test(NAME ${test_name} COMMAND ${test_name})
  endforeach()
endif()
