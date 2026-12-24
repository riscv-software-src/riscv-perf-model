project(Dcache_test)

add_executable(Dcache_test Dcache_test.cpp)

target_link_libraries(Dcache_test PRIVATE olympia_test_support)
file(CREATE_LINK ${SIM_BASE}/mavis/json ${CMAKE_CURRENT_BINARY_DIR}/mavis_isa_files SYMBOLIC)
file(CREATE_LINK ${SIM_BASE}/arches     ${CMAKE_CURRENT_BINARY_DIR}/arches          SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/test_arches     ${CMAKE_CURRENT_BINARY_DIR}/test_arches SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/expected_output  ${CMAKE_CURRENT_BINARY_DIR}/expected_output SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/next_lvl_cache_refill.json  ${CMAKE_CURRENT_BINARY_DIR}/next_lvl_cache_refill.json SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/mshr_merge.json ${CMAKE_CURRENT_BINARY_DIR}/mshr_merge.json SYMBOLIC)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/pending_retry.json ${CMAKE_CURRENT_BINARY_DIR}/pending_retry.json SYMBOLIC)

sparta_named_test(Dcache_test_arbitrate Dcache_test arbitrate.out -c test_arches/1_src_Dcache.yaml --input-file next_lvl_cache_refill.json)
sparta_named_test(Dcache_test_mshr_merge Dcache_test mshr_merge.out -c test_arches/2_src_Dcache_mshr_merge.yaml --input-file mshr_merge.json --scenario mshr_merge)
sparta_named_test(Dcache_test_pending_retry Dcache_test pending_retry.out -c test_arches/3_src_Dcache_pending_retry.yaml --input-file pending_retry.json --scenario pending_retry)
sparta_named_test(Dcache_test_prefetch_refill Dcache_test prefetch_refill.out -c test_arches/4_src_Dcache_prefetch_refill.yaml --input-file mshr_merge.json --scenario prefetch_refill)
