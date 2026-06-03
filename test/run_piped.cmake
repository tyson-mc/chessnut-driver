# run_piped.cmake -- runs:  ${SIM} | ${TESTER}
# Used by the detector_crossvalidation test because CTest cannot express a
# shell pipe directly. execute_process chains stdout->stdin between the two.

execute_process(
    COMMAND "${SIM}"
    COMMAND "${TESTER}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
)
message("${out}")
if(NOT result EQUAL 0)
    message(FATAL_ERROR "cross-validation failed (exit ${result})")
endif()
