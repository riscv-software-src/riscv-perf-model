project(MSS_test)

add_executable(MSS_test MSS_test.cpp)

target_link_libraries(MSS_test PRIVATE olympia_test_support)

# Fixed-latency backend: always built and tested
sparta_named_test(MSS_test_fixed MSS_test --check fixed)

# Ramulator2 backend: only when Olympia is built with -DRAMULATOR2_ENABLED=ON
if(RAMULATOR2_ENABLED)
  file(CREATE_LINK ${SIM_BASE}/mss/ramulator2 ${CMAKE_CURRENT_BINARY_DIR}/ramulator2 SYMBOLIC)

  sparta_named_test(MSS_test_ramulator2 MSS_test --check ramulator2
    -p top.mss.params.dram_backend ramulator2
    -p top.mss.params.ramulator_config ramulator2/ddr4_2400.yaml)
endif()
