project(ROB_test)

add_executable(ROB_test ROB_test.cpp ${SIM_BASE}/sim/OlympiaSim.cpp)
target_link_libraries(ROB_test PRIVATE olympia_test_support)

file(CREATE_LINK ${SIM_BASE}/mavis/json ${CMAKE_CURRENT_BINARY_DIR}/mavis_isa_files SYMBOLIC)
file(CREATE_LINK ${SIM_BASE}/arches     ${CMAKE_CURRENT_BINARY_DIR}/arches          SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/rob_integer.json ${CMAKE_CURRENT_BINARY_DIR}/rob_integer.json SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/rob_csr.json     ${CMAKE_CURRENT_BINARY_DIR}/rob_csr.json     SYMBOLIC)

# All tests use the big core arch (its exe0 has the "sys" pipe needed for CSRs).
# Expected behavior is passed per test; anything not given is not checked.
set(ROB_CORE --arch-search-dir arches --arch big_core)

# 8 int ops: the ROB stops the simulation at exactly 8, 1 uop each, no flushes
sparta_named_test(ROB_test_integer        ROB_test -l top info integer.out        ${ROB_CORE} --input-file rob_integer.json -i 8 --expected-uops 8 --expected-flushes 0)
# Retiring 1 per cycle still retires everything and drains the ROB
sparta_named_test(ROB_test_retire_width_1 ROB_test -l top info retire_width_1.out ${ROB_CORE} --input-file rob_integer.json -p top.cpu.core0.rob.params.num_to_retire 1 --expected-retired 8 --expected-rob-size 0)
# A 2-entry ROB back-pressures dispatch and still retires everything
sparta_named_test(ROB_test_small_rob      ROB_test -l top info small_rob.out      ${ROB_CORE} --input-file rob_integer.json -p top.cpu.core0.rob.params.retire_queue_depth 2 --expected-capacity 2 --expected-retired 8 --expected-rob-size 0)
# An instruction limit below the trace length stops the simulation at the limit
sparta_named_test(ROB_test_ilimit         ROB_test -l top info ilimit.out         ${ROB_CORE} --input-file rob_integer.json -i 3)
# Each CSR write causes one flush; every instruction still retires once
sparta_named_test(ROB_test_csr_flush      ROB_test -l top info csr_flush.out      ${ROB_CORE} --input-file rob_csr.json --expected-retired 5 --expected-flushes 2 --expected-rob-size 0)
