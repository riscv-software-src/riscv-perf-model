project (mss)
add_library(mss
  BIU.cpp
  L2Cache.cpp
  MSS.cpp
  )
target_link_libraries(mss PUBLIC instruction)

if(RAMULATOR2_ENABLED)
  include(FetchContent)
  message(STATUS "MSS: Fetching Ramulator2")

  # Library only: no Python bindings / codegen step
  set(RAMULATOR_PYTHON_BINDINGS OFF CACHE BOOL "" FORCE)

  # Reuse the yaml-cpp Sparta already links, instead of letting
  # Ramulator2 fetch a second (different) version into the same binary
  set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE ALWAYS)

  FetchContent_Declare(ramulator2
    GIT_REPOSITORY https://github.com/CMU-SAFARI/ramulator2.git
    GIT_TAG        7bead6cb7c4b03e095c6d4769ae3181a8e0bf6da
  )
  FetchContent_MakeAvailable(ramulator2)

  target_link_libraries(mss PUBLIC ramulator)
  target_compile_definitions(mss PUBLIC RAMULATOR2_ENABLED)
endif()
