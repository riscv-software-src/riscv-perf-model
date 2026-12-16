project(ROB_test)

add_executable(ROB_test ROB_test.cpp ${SIM_BASE}/sim/OlympiaSim.cpp)
target_link_libraries(ROB_test PRIVATE olympia_test_support)

file(CREATE_LINK ${SIM_BASE}/mavis/json ${CMAKE_CURRENT_BINARY_DIR}/mavis_isa_files SYMBOLIC)
file(CREATE_LINK ${SIM_BASE}/arches     ${CMAKE_CURRENT_BINARY_DIR}/arches          SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/test_cores    ${CMAKE_CURRENT_BINARY_DIR}/test_cores    SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/rob_integer.json ${CMAKE_CURRENT_BINARY_DIR}/rob_integer.json SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/rob_csr.json     ${CMAKE_CURRENT_BINARY_DIR}/rob_csr.json     SYMBOLIC)

sparta_named_test(ROB_test_integer        ROB_test -l top info integer.out        -c test_cores/test_big_core.yaml --input-file rob_integer.json --testname integer)
sparta_named_test(ROB_test_retire_width_1 ROB_test -l top info retire_width_1.out -c test_cores/test_big_core.yaml --input-file rob_integer.json --testname retire_width_1 -p top.cpu.core0.rob.params.num_to_retire 1)
sparta_named_test(ROB_test_small_rob      ROB_test -l top info small_rob.out      -c test_cores/test_big_core.yaml --input-file rob_integer.json --testname small_rob -p top.cpu.core0.rob.params.retire_queue_depth 2)
sparta_named_test(ROB_test_ilimit         ROB_test -l top info ilimit.out         -c test_cores/test_big_core.yaml --input-file rob_integer.json --testname ilimit -i 3)
sparta_named_test(ROB_test_csr_flush      ROB_test -l top info csr_flush.out      -c test_cores/test_big_core.yaml --input-file rob_csr.json     --testname csr_flush)
