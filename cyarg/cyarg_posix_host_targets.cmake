# Add the math library for the definition of pow()
target_link_libraries(cyarg m)

install(TARGETS cyarg DESTINATION bin)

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

set_tests_properties(cyarg-help PROPERTIES LABELS "cyarg")
set_tests_properties(cyarg-help-requested PROPERTIES LABELS "cyarg")
set_tests_properties(cyarg-info PROPERTIES LABELS "cyarg")
set_tests_properties(cyarg-bootstrap PROPERTIES LABELS "cyarg")
set_tests_properties(cyarg-disassemble PROPERTIES LABELS "cyarg")
set_tests_properties(cyarg-compile PROPERTIES LABELS "cyarg")

set_tests_properties(cyarg-lib-simple PROPERTIES LABELS "cyarg")
set_tests_properties(cyarg-lib-hosted PROPERTIES LABELS "cyarg")
set_tests_properties(cyarg-lib-hosted-test PROPERTIES LABELS "cyarg")
set_tests_properties(cyarg-lib-compile-error PROPERTIES LABELS "cyarg")

add_test(NAME benchmark-fib
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/fib.ya)

add_test(NAME benchmark-equality
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/equality.ya)

add_test(NAME benchmark-string_equality
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/string_equality.ya)

add_test(NAME benchmark-instantiation
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/instantiation.ya)

add_test(NAME benchmark-invocation
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/invocation.ya)

add_test(NAME benchmark-method_call
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/method_call.ya)

add_test(NAME benchmark-properties
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/properties.ya)

add_test(NAME benchmark-trees
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/trees.ya)

add_test(NAME benchmark-zoo
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/zoo.ya)

add_test(NAME benchmark-zoo_batch
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/zoo_batch.ya)

add_test(NAME benchmark-binary_trees
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/binary_trees.ya)

add_test(NAME benchmark-int-perform
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/int-perform.ya)

add_test(NAME benchmark-small-int-perform
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/small-int-perform.ya)

add_test(NAME benchmark-interrupt_rate
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./bin/yarg run --interpreter $<TARGET_FILE:cyarg> --lib yarg/specimen test/benchmark/interrupt_rate.ya)

set_tests_properties(benchmark-fib PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-equality PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-string_equality PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-instantiation PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-invocation PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-method_call PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-properties PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-trees PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-zoo PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-zoo_batch PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-binary_trees PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-int-perform PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-small-int-perform PROPERTIES LABELS "benchmark")
set_tests_properties(benchmark-interrupt_rate PROPERTIES LABELS "benchmark")

add_test(NAME big-int
         WORKING_DIRECTORY ${TEST_WORKING_DIRECTORY}
         COMMAND ./test/bc-run.sh $<TARGET_FILE:cyarg>)
set_tests_properties(big-int PROPERTIES LABELS "big-int")
