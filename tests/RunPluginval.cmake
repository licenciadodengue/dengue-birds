if(NOT IS_DIRECTORY "${BUNDLE}")
    message(FATAL_ERROR "VST3 bundle missing: ${BUNDLE}")
endif()
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef run_id)
set(run_dir "${LOG_DIR}/${run_id}")
file(MAKE_DIRECTORY "${run_dir}")
execute_process(
    COMMAND "${PLUGINVAL}" --validate "${BUNDLE}" --strictness-level 5
            --output-dir "${run_dir}" --timeout-ms 60000
    RESULT_VARIABLE status OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr
    TIMEOUT 150)
file(WRITE "${run_dir}/console.txt" "${stdout}\n${stderr}\n")
set(report "${stdout}\n${stderr}")
file(GLOB logs "${run_dir}/*.log" "${run_dir}/*.txt")
foreach(log IN LISTS logs)
    file(READ "${log}" contents)
    string(APPEND report "\n${contents}")
endforeach()
string(TOLOWER "${report}" report)
if(NOT status STREQUAL "0" OR NOT report MATCHES "dengue birds" OR
   NOT report MATCHES "strictness level[ :]+5" OR NOT report MATCHES "success")
    message(FATAL_ERROR "pluginval validation incomplete (exit ${status}). See ${run_dir}")
endif()
message(STATUS "Dengue Birds VST3 passed pluginval level 5. Log: ${run_dir}")