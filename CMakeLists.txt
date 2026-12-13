cmake_minimum_required(VERSION 3.24)
project(DengueBirds VERSION 0.2.4 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                     GIT_TAG 3fb5cbc0340758596dac39f7c8de47d562b4896e)
FetchContent_MakeAvailable(JUCE)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)

file(GLOB_RECURSE bank_inputs CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/assets/catalog-*/*.json"
     "${CMAKE_CURRENT_SOURCE_DIR}/assets/catalog-*/*.wav"
     "${CMAKE_CURRENT_SOURCE_DIR}/assets/catalog-*/*.txt")
set(bank "${CMAKE_CURRENT_BINARY_DIR}/bank/Dengue Birds.bank")
add_custom_command(OUTPUT "${bank}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${bank}" --strict
    DEPENDS tools/pack.py ${bank_inputs} VERBATIM)
add_custom_target(BirdsBank DEPENDS "${bank}")

juce_add_binary_data(BirdsData HEADER_NAME BirdsData.h NAMESPACE BirdsData SOURCES
    assets/brand/studio.png assets/brand/brand.png assets/brand/BarlowCondensed-Black.ttf
    assets/i18n/language-options.json assets/i18n/birds-copy.json assets/i18n/bird-names.json assets/i18n/update-copy.json)

juce_add_plugin(DengueBirds
    COMPANY_NAME "Smegmo Company" BUNDLE_ID "com.licenciadodengue.birds"
    ICON_BIG assets/icon.png ICON_SMALL assets/icon.png
    PLUGIN_MANUFACTURER_CODE Smeg PLUGIN_CODE DnBr PRODUCT_NAME "Dengue Birds"
    FORMATS VST3 Standalone IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE COPY_PLUGIN_AFTER_BUILD FALSE VST3_CATEGORIES Instrument Sampler)
# JUCE reads Info.txt to generate the Windows version resource. Track it on incremental builds.
if(WIN32)
    get_target_property(birds_generated DengueBirds JUCE_GENERATED_SOURCES_DIRECTORY)
    get_target_property(birds_info DengueBirds JUCE_INFO_FILE)
    add_custom_command(OUTPUT "${birds_generated}/DengueBirds_resources.rc" APPEND DEPENDS "${birds_info}")
endif()
set(birds_sources src/BirdBank.cpp src/BirdsProcessor.cpp src/BirdsEditor.cpp src/BirdsLanguages.cpp src/BirdScene.cpp src/DengueUpdates.cpp)
target_sources(DengueBirds PRIVATE ${birds_sources})
target_include_directories(DengueBirds PUBLIC src)
target_compile_definitions(DengueBirds PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
target_link_libraries(DengueBirds PRIVATE juce::juce_audio_utils PUBLIC BirdsData juce::juce_recommended_config_flags)
if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(DengueBirds PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:/FIcctype>" /utf-8)
endif()

function(birds_stage_bank target)
    if(target STREQUAL "DengueBirds_VST3" OR (APPLE AND target STREQUAL "DengueBirds_Standalone"))
        set(destination "$<TARGET_FILE_DIR:${target}>/../Resources")
    else()
        set(destination "$<TARGET_FILE_DIR:${target}>")
    endif()
    add_dependencies(${target} BirdsBank)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${bank}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${destination}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${bank}" "${destination}/Dengue Birds.bank"
        VERBATIM)
endfunction()
birds_stage_bank(DengueBirds_VST3)
birds_stage_bank(DengueBirds_Standalone)
include(CTest)
option(BIRDS_COVERAGE "Instrument the instrument and native test harnesses with LLVM" OFF)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
if(BIRDS_COVERAGE)
    if(NOT BUILD_TESTING OR NOT CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
        message(FATAL_ERROR "Birds coverage requires Clang and BUILD_TESTING")
    endif()
    if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        set(birds_coverage_flags /clang:-fprofile-instr-generate /clang:-fcoverage-mapping)
        set(birds_profile_flags /INCLUDE:__llvm_profile_runtime)
        set(BIRDS_PROFILE_SOURCE "" CACHE PATH "Optional compiler-rt profile sources for clang-cl distributions without clang_rt.profile.lib")
        if(BIRDS_PROFILE_SOURCE)
            file(GLOB runtime_sources "${BIRDS_PROFILE_SOURCE}/*.c" "${BIRDS_PROFILE_SOURCE}/*.cpp")
            add_library(BirdsProfile STATIC ${runtime_sources})
            target_include_directories(BirdsProfile PRIVATE "${BIRDS_PROFILE_SOURCE}")
            target_compile_definitions(BirdsProfile PRIVATE COMPILER_RT_HAS_ATOMICS=1 _CRT_SECURE_NO_WARNINGS)
            target_link_libraries(DengueBirds PUBLIC BirdsProfile)
            target_link_libraries(birds_model_tests PRIVATE BirdsProfile)
            list(APPEND birds_profile_flags /NODEFAULTLIB:clang_rt.profile.lib)
        endif()
    else()
        set(birds_coverage_flags -fprofile-instr-generate -fcoverage-mapping)
        set(birds_profile_flags -fprofile-instr-generate)
    endif()
    set_source_files_properties(${birds_sources} PROPERTIES COMPILE_OPTIONS "${birds_coverage_flags}")
    target_compile_options(birds_host_tests PRIVATE ${birds_coverage_flags})
    target_compile_options(birds_model_tests PRIVATE ${birds_coverage_flags})
    target_link_options(DengueBirds PUBLIC ${birds_profile_flags})
    target_link_options(birds_model_tests PRIVATE ${birds_profile_flags})
    find_program(BIRDS_LLVM_COV NAMES llvm-cov HINTS "${CMAKE_CXX_COMPILER}/..")
    find_program(BIRDS_LLVM_PROFDATA NAMES llvm-profdata HINTS "${CMAKE_CXX_COMPILER}/..")
    if(NOT BIRDS_LLVM_COV OR NOT BIRDS_LLVM_PROFDATA)
        message(FATAL_ERROR "Set BIRDS_LLVM_COV and BIRDS_LLVM_PROFDATA to the tools matching Clang")
    endif()
    add_custom_target(birds_coverage
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/check-coverage.py"
            "${PROJECT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CTEST_COMMAND}"
            "${BIRDS_LLVM_COV}" "${BIRDS_LLVM_PROFDATA}" "$<TARGET_FILE:birds_host_tests>"
            "$<TARGET_FILE:birds_model_tests>" "$<CONFIG>"
        DEPENDS birds_host_tests birds_model_tests USES_TERMINAL VERBATIM)
endif()
