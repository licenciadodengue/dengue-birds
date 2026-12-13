juce_add_console_app(birds_host_tests PRODUCT_NAME "Dengue Birds audio validation")
target_sources(birds_host_tests PRIVATE HostTests.cpp EditorTests.cpp)
target_include_directories(birds_host_tests PRIVATE "${PROJECT_SOURCE_DIR}/src" "${juce_SOURCE_DIR}/modules")
target_link_libraries(birds_host_tests PRIVATE DengueBirds)
birds_stage_bank(birds_host_tests)
add_test(NAME birds_audio COMMAND birds_host_tests audio)
add_test(NAME birds_editor COMMAND birds_host_tests editor)
if(WIN32 OR (UNIX AND NOT APPLE))
    add_test(NAME desktop_updates COMMAND birds_host_tests --update-panel)
endif()
set_tests_properties(birds_editor PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
add_test(NAME birds_catalog_acceptance COMMAND birds_host_tests catalog)
add_test(NAME birds_bank_locations
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/check-bank-locations.py"
        "$<TARGET_FILE:birds_host_tests>")

find_program(BIRDS_PLUGINVAL NAMES pluginval
    HINTS "$ENV{DENGUE_TOOLCHAIN_ROOT}/toolchain/pluginval"
    DOC "Path to the pluginval executable for testing the compiled VST3")
if(BIRDS_PLUGINVAL AND TARGET DengueBirds_VST3)
    get_target_property(birds_vst3_bundle DengueBirds_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    add_test(NAME birds_vst3 COMMAND "${CMAKE_COMMAND}"
        "-DPLUGINVAL=${BIRDS_PLUGINVAL}"
        "-DBUNDLE=${birds_vst3_bundle}"
        "-DLOG_DIR=${CMAKE_CURRENT_BINARY_DIR}/pluginval"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/RunPluginval.cmake")
    set_tests_properties(birds_vst3 PROPERTIES TIMEOUT 180)
endif()
if(TARGET DengueBirds_VST3 AND IS_DIRECTORY "${CMAKE_BINARY_DIR}/qa-python/pedalboard")
    get_target_property(birds_render_bundle DengueBirds_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    add_test(NAME birds_vst3_render COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/render_vst3.py" "${birds_render_bundle}")
    add_test(NAME birds_opening_accents COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/check_opening_accents.py"
        "${PROJECT_SOURCE_DIR}/material/Dengue Birds input.bank" "${bank}")
    set_tests_properties(birds_opening_accents birds_vst3_render PROPERTIES
        ENVIRONMENT "PYTHONPATH=${CMAKE_BINARY_DIR}/qa-python;PYTHONDONTWRITEBYTECODE=1" TIMEOUT 120)
endif()


add_executable(birds_model_tests BirdModelTests.cpp)
add_test(NAME birds_species_models
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/check_models.py"
        "$<TARGET_FILE:birds_model_tests>" "${PROJECT_SOURCE_DIR}/assets")
