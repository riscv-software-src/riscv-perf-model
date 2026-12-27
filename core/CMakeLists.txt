project (core)

# Generate git version header at build time
set(GIT_VERSION_FILE "${CMAKE_CURRENT_BINARY_DIR}/git_version.h")

execute_process(
    COMMAND git rev-parse --git-path HEAD
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_HEAD_FILE
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)
execute_process(
    COMMAND git rev-parse --git-path index
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_INDEX_FILE
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

if(NOT IS_ABSOLUTE "${GIT_HEAD_FILE}")
    set(GIT_HEAD_FILE "${CMAKE_SOURCE_DIR}/${GIT_HEAD_FILE}")
endif()
if(NOT IS_ABSOLUTE "${GIT_INDEX_FILE}")
    set(GIT_INDEX_FILE "${CMAKE_SOURCE_DIR}/${GIT_INDEX_FILE}")
endif()

add_custom_command(
    OUTPUT ${GIT_VERSION_FILE}
    COMMAND ${CMAKE_COMMAND}
        -DGIT_VERSION_FILE=${GIT_VERSION_FILE}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/GenerateGitVersion.cmake
    DEPENDS
        ${GIT_HEAD_FILE}
        ${GIT_INDEX_FILE}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Generating git version information"
    VERBATIM
)

# Create a custom target that depends on the generated header
add_custom_target(git_version_target DEPENDS ${GIT_VERSION_FILE})

add_subdirectory(cpu)
add_subdirectory(inst)
add_subdirectory(memory)
add_subdirectory(rob)
add_subdirectory(preloader)
add_subdirectory(utils)
add_subdirectory(sim_engine)
add_subdirectory(fetch)
add_subdirectory(decode)
add_subdirectory(rename)
add_subdirectory(dispatch)
add_subdirectory(execute)
add_subdirectory(vector)
add_subdirectory(lsu)
add_subdirectory(prefetcher)

target_include_directories(core_sim_engine PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
add_dependencies(core_sim_engine git_version_target)

add_library(core INTERFACE)
target_link_libraries(core INTERFACE
  core_cpu
  core_inst
  core_memory
  core_rob
  core_preloader
  core_utils
  core_sim_engine
  fetch
  decode
  rename
  dispatch
  execute
  vector
  lsu
  prefetcher
)

if(EDM_ENABLED)
  add_subdirectory(edm)
  target_link_libraries(core_inst PUBLIC edm)
endif()
