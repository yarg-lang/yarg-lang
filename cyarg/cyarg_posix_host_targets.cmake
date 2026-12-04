# Add the math library for the definition of pow()
target_link_libraries(cyarg m)

target_sources(testss
    PRIVATE
        testss.cpp
        stringstore.h
        stringstore.c
        value_cell.h
        yargobject.h
        )
target_compile_definitions(testss PRIVATE CYARG_PTHREADS_SYNC)

install(TARGETS cyarg testss DESTINATION bin)

enable_testing()
set(TEST_CYARG_SOURCES ${CMAKE_SOURCE_DIR}/../test/cyarg)
set(TEST_YARG_LIB ${CMAKE_SOURCE_DIR}/../yarg/specimen)
set(TEST_WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/..)

add_test(NAME cyarg-help
         COMMAND ${TEST_CYARG_SOURCES}/test.sh ${TEST_CYARG_SOURCES}/help.expected 64 $<TARGET_FILE:cyarg>)
add_test(NAME cyarg-help-requested
         COMMAND ${TEST_CYARG_SOURCES}/test.sh ${TEST_CYARG_SOURCES}/help.expected 0 $<TARGET_FILE:cyarg> --help)
add_test(NAME cyarg-info
         COMMAND ${TEST_CYARG_SOURCES}/test.sh ${TEST_CYARG_SOURCES}/info.expected 0 $<TARGET_FILE:cyarg> --info)
add_test(NAME cyarg-bootstrap
         COMMAND ${TEST_CYARG_SOURCES}/test.sh ${TEST_CYARG_SOURCES}/simple.expected 0 $<TARGET_FILE:cyarg> --bootstrap ${TEST_CYARG_SOURCES}/simple.ya)
add_test(NAME cyarg-disassemble
         COMMAND ${TEST_CYARG_SOURCES}/test.sh ${TEST_CYARG_SOURCES}/disassemble.expected 0 $<TARGET_FILE:cyarg> --disassemble ${TEST_CYARG_SOURCES}/simple.ya)
add_test(NAME cyarg-compile
         COMMAND ${TEST_CYARG_SOURCES}/test.sh ${TEST_CYARG_SOURCES}/compile-error.expected 65 $<TARGET_FILE:cyarg> --compile ${TEST_CYARG_SOURCES}/compile-error.ya)

add_test(NAME cyarg-lib-simple
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./test/cyarg/test.sh test/cyarg/simple.expected 0 $<TARGET_FILE:cyarg> --lib ${TEST_YARG_LIB} test/cyarg/simple.ya)
add_test(NAME cyarg-lib-hosted
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./test/cyarg/test.sh test/cyarg/hosted.expected 0 $<TARGET_FILE:cyarg> --lib ${TEST_YARG_LIB} test/cyarg/hosted.ya)
add_test(NAME cyarg-lib-hosted-test
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./test/cyarg/test.sh test/cyarg/hosted-test.expected 0 $<TARGET_FILE:cyarg> --lib ${TEST_YARG_LIB} test/cyarg/hosted.ya -- test)
add_test(NAME cyarg-lib-compile-error
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./test/cyarg/test.sh test/cyarg/compile-error.expected 65 $<TARGET_FILE:cyarg> --lib ${TEST_YARG_LIB} test/cyarg/compile-error.ya)
