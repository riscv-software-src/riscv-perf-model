project(Decode_test)

add_executable(Decode_test Decode_test.cpp ${SIM_BASE}/sim/OlympiaSim.cpp)
target_link_libraries(Decode_test PRIVATE olympia_test_support)

file(CREATE_LINK ${SIM_BASE}/mavis/json ${CMAKE_CURRENT_BINARY_DIR}/mavis_isa_files SYMBOLIC)
file(CREATE_LINK ${SIM_BASE}/arches     ${CMAKE_CURRENT_BINARY_DIR}/arches          SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/decode_integer.json ${CMAKE_CURRENT_BINARY_DIR}/decode_integer.json SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/vsetvli_rs1_blocking.json ${CMAKE_CURRENT_BINARY_DIR}/vsetvli_rs1_blocking.json SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/vsetvli_x0_nonblocking.json ${CMAKE_CURRENT_BINARY_DIR}/vsetvli_x0_nonblocking.json SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/vsetivli_nonblocking.json ${CMAKE_CURRENT_BINARY_DIR}/vsetivli_nonblocking.json SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/vsetvl_blocking.json ${CMAKE_CURRENT_BINARY_DIR}/vsetvl_blocking.json SYMBOLIC)

# All tests use the big core arch (num_to_decode 8, has a "vset" pipe).
# Expected behavior is passed per test; anything not given is not checked.
set(DECODE_CORE --arch-search-dir arches --arch big_core)

# Scalar stream: big_core's decode width, default fetch queue, no vset stalls, queue drains
sparta_named_test(Decode_test_integer                Decode_test -l top info integer.out                ${DECODE_CORE} --input-file decode_integer.json --expected-num-to-decode 8 --expected-fetch-queue-capacity 10 --expected-vset-blocks 0 --expected-fetch-queue-size 0 --expected-retired 8)
# Decoding 1 per cycle still gets the whole stream through
sparta_named_test(Decode_test_decode_width_1         Decode_test -l top info decode_width_1.out         ${DECODE_CORE} --input-file decode_integer.json -p top.cpu.core0.decode.params.num_to_decode 1 --expected-num-to-decode 1 --expected-fetch-queue-size 0 --expected-retired 8)
# A 2-entry fetch queue makes Fetch wait for Decode's credits; nothing is lost
sparta_named_test(Decode_test_small_fetch_queue      Decode_test -l top info small_fetch_queue.out      ${DECODE_CORE} --input-file decode_integer.json -p top.cpu.core0.decode.params.fetch_queue_size 2 --expected-fetch-queue-capacity 2 --expected-fetch-queue-size 0 --expected-retired 8)
# vsetvli with rs1 != x0 depends on a register: Decode blocks once, then resumes
sparta_named_test(Decode_test_vsetvli_rs1_blocking   Decode_test -l top info vsetvli_rs1_blocking.out   ${DECODE_CORE} --input-file vsetvli_rs1_blocking.json --expected-vset-blocks 1 --expected-waiting-on-vset 0 --expected-fetch-queue-size 0 --expected-retired 3)
# vsetvli with rs1 == x0 is resolved in Decode: no blocking
sparta_named_test(Decode_test_vsetvli_x0_nonblocking Decode_test -l top info vsetvli_x0_nonblocking.out ${DECODE_CORE} --input-file vsetvli_x0_nonblocking.json --expected-vset-blocks 0 --expected-waiting-on-vset 0 --expected-retired 3)
# vsetivli has an immediate AVL and never blocks
sparta_named_test(Decode_test_vsetivli_nonblocking   Decode_test -l top info vsetivli_nonblocking.out   ${DECODE_CORE} --input-file vsetivli_nonblocking.json --expected-vset-blocks 0 --expected-waiting-on-vset 0 --expected-retired 3)
# vsetvl always blocks, and the later register-dependent vsetvli blocks again
sparta_named_test(Decode_test_vsetvl_blocking        Decode_test -l top info vsetvl_blocking.out        ${DECODE_CORE} --input-file vsetvl_blocking.json --expected-vset-blocks 2 --expected-waiting-on-vset 0 --expected-fetch-queue-size 0 --expected-retired 4)
