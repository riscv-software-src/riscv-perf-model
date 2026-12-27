cmake_minimum_required(VERSION 3.25)
set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

# Use Boost's own BoostConfig.cmake instead of the removed FindBoost module
set(CMAKE_POLICY_DEFAULT_CMP0167 NEW)
if (POLICY CMP0167)
  cmake_policy(SET CMP0167 NEW)
endif()

project(olympia CXX)

################################################################################
# Set up Sparta
if(IS_DIRECTORY ${SPARTA_SEARCH_DIR})
  message (STATUS "Using '${SPARTA_SEARCH_DIR}' for sparta install")
elseif(DEFINED ENV{CONDA_PREFIX})
  message (STATUS "Looking for SPARTA in the conda environment: '$ENV{CONDA_PREFIX}'")
  set(SPARTA_SEARCH_DIR $ENV{CONDA_PREFIX})
else()
  message (STATUS "If needed, please provide the location where sparta is installed: -DSPARTA_SEARCH_DIR=<directory>")
endif()
set(CMAKE_MODULE_PATH "${SPARTA_SEARCH_DIR}/lib/cmake/sparta" ${CMAKE_MODULE_PATH})

find_package(Sparta REQUIRED)

if (NOT SPARTA_FOUND)
  message (FATAL_ERROR "Sparta was not found in ${SPARTA_SEARCH_DIR}")
else()
  message (STATUS "Sparta was found in ${SPARTA_SEARCH_DIR}")
endif()

################################################################################
# Set up STF library
set (STF_LIB_BASE ${PROJECT_SOURCE_DIR}/stf_lib)
set (DISABLE_STF_DOXYGEN ON)
set (DISABLE_STF_TESTS ON)
set (NO_STF_LTO True)

if (CMAKE_BUILD_TYPE MATCHES "^[Rr]elease")
  set (FULL_LTO true)
endif()
# Use ccache if installed
find_program (CCACHE_PROGRAM ccache)
if (CCACHE_PROGRAM)
  set_property (GLOBAL PROPERTY RULE_LAUNCH_COMPILE "${CCACHE_PROGRAM}")
  message ("-- Using ccache")
endif ()

set (SIM_BASE ${PROJECT_SOURCE_DIR})
set (OLYMPIA_VERSION "v0.1.0")

add_library(olympia_options INTERFACE)
target_compile_definitions(olympia_options INTERFACE OLYMPIA_VERSION="${OLYMPIA_VERSION}")
target_compile_options(olympia_options INTERFACE
  -Werror
  -Wall -Wextra -Winline -Winit-self -Wno-unused-function
  -Wuninitialized -Wno-sequence-point -Wno-inline -Wno-unknown-pragmas
  -Woverloaded-virtual -Wno-unused-parameter -Wno-missing-field-initializers -pipe
)

add_library(olympia_common INTERFACE)
target_include_directories(olympia_common INTERFACE
  ${PROJECT_SOURCE_DIR}/core
  ${PROJECT_SOURCE_DIR}/mss
  ${PROJECT_SOURCE_DIR}/sim
  ${PROJECT_SOURCE_DIR}/deprecated
)
target_link_libraries(olympia_common INTERFACE SPARTA::sparta)

# Profile build flags
set(CMAKE_CXX_FLAGS_PROFILE   "-O3 -pg -g -ftime-trace")
set(CMAKE_CXX_FLAGS_FASTDEBUG "-O3 -g")
set(CMAKE_CXX_FLAGS_DEBUG     "-O0 -g -U_FORTIFY_SOURCE")

option(EDM_ENABLED "Enable Execution Driven Mode" OFF)
set(DEFAULT_BACKEND "" CACHE STRING "Default EDM Backend Name")

if(EDM_ENABLED)
  add_compile_definitions(EDM_ENABLED)

  if(DEFAULT_BACKEND)
    add_compile_definitions(DEFAULT_EDM_BACKEND="${DEFAULT_BACKEND}")
  endif()
endif()

# Mavis
add_subdirectory (mavis SYSTEM)

# Tell FSL to use the top mavis submodule, instead of fsl's submodule
set(FSL_MAVIS_PATH "${CMAKE_CURRENT_SOURCE_DIR}/mavis")
add_subdirectory (fsl)

# fsl only relaxes this for CXX_COMPILER_ID "Clang", which misses AppleClang
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(fslinterp PRIVATE -Wno-error=unneeded-internal-declaration)
endif()
add_library(fsl_api_headers INTERFACE)
add_library(FSL::api ALIAS fsl_api_headers)
target_include_directories(fsl_api_headers SYSTEM INTERFACE "${PROJECT_SOURCE_DIR}/fsl")

# Add STF library to the build
add_subdirectory (${STF_LIB_BASE})
target_include_directories(stf SYSTEM PUBLIC ${STF_LIB_BASE})

# The Core and MSS
add_subdirectory (core)
add_subdirectory (mss)
target_link_libraries(core INTERFACE mss)

# Apply the common project settings to Olympia targets only.
foreach(target core core_utils)
  target_link_libraries(${target} INTERFACE olympia_common olympia_options)
endforeach()

foreach(target core_cpu core_inst core_instgen core_memory core_rob core_preloader core_sim_engine fetch decode rename dispatch execute vector lsu prefetcher mss)
  target_link_libraries(${target} PUBLIC olympia_common olympia_options)
endforeach()

# Add testing, but do not build as part of the 'all' target
add_subdirectory (test EXCLUDE_FROM_ALL)

# The simulator
add_executable(olympia
  sim/OlympiaSim.cpp
  sim/main.cpp
)
target_link_libraries(olympia PRIVATE core olympia_common olympia_options)

if (CMAKE_BUILD_TYPE MATCHES "^[Rr]elease")
  foreach(target core_cpu core_memory core_rob core_preloader core_sim_engine mss)
    target_compile_options(${target} PUBLIC -flto)
    target_link_options   (${target} PUBLIC -flto)
  endforeach()
  target_compile_options (core    INTERFACE -flto)
  target_link_options    (core    INTERFACE -flto)
  target_compile_options (olympia PUBLIC -flto)
  target_link_options    (olympia PUBLIC -flto)
endif()

# Create a few links like reports and arch directories
file(CREATE_LINK ${PROJECT_SOURCE_DIR}/reports    ${CMAKE_CURRENT_BINARY_DIR}/reports         SYMBOLIC)
file(CREATE_LINK ${PROJECT_SOURCE_DIR}/arches     ${CMAKE_CURRENT_BINARY_DIR}/arches          SYMBOLIC)
file(CREATE_LINK ${PROJECT_SOURCE_DIR}/mavis/json ${CMAKE_CURRENT_BINARY_DIR}/mavis_isa_files SYMBOLIC)
file(CREATE_LINK ${PROJECT_SOURCE_DIR}/traces     ${CMAKE_CURRENT_BINARY_DIR}/traces          SYMBOLIC)

if(NOT CLANGFORMAT_EXECUTABLE)
  set(CLANGFORMAT_EXECUTABLE clang-format)
endif()

# CPUTopology is pretty clean as it is.  There's an option to NOT
# collapse the array of structures in clang-format v16, but we're not
# there yet
add_custom_target(clangformat
  find core mss -name "*.[hc]pp" | grep -v CPUTopology > clang-format-files.out
  COMMAND
     ${CLANGFORMAT_EXECUTABLE} -i --files=clang-format-files.out
  WORKING_DIRECTORY
     ${CMAKE_SOURCE_DIR}
  COMMENT
     "Formatting ${prefix} with ${CLANGFORMAT_EXECUTABLE} ..."
  )

add_custom_target(clangformat-check
  find core mss -name "*.[hc]pp" | grep -v CPUTopology > clang-format-files.out
  COMMAND
     ${CLANGFORMAT_EXECUTABLE} --Werror -n --files=clang-format-files.out
  WORKING_DIRECTORY
     ${CMAKE_SOURCE_DIR}
  COMMENT
     "Formatting ${prefix} with ${CLANGFORMAT_EXECUTABLE} ..."
  )
