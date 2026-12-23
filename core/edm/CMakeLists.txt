project(edm)
include(FetchContent)

# ------------------------------------------------------------------------------
# EDM backends
# The Backends are build inside the ${CMAKE_BINARY_DIR}/plugins
# folder as : libedm_<backend>_plugin.so, example:
# Example :
#       - libedm_whisper_plugin.so and 
#       - libedm_pegasus_plugin.so
#
# The host side (the static `edm` library, i.e. EDMFactory.cpp) has no
# compile- or link-time knowledge of any backend. At runtime it dlopen()s every
# plugin it finds in EDM_PLUGIN_DIR (baked in below) plus any paths listed in
# the EDM_PLUGIN_DIR environment variable.
#
# Each plugin statically embeds its simulator *and that simulator's
# dependencies* (for Pegasus that includes its own copy of Sparta, Mavis, STF
# and softfloat) and keeps them private with -Wl,--exclude-libs,ALL and
# -Bsymbolic
# ------------------------------------------------------------------------------

set(SUPPORTED_BACKENDS pegasus whisper)
set(EDM_BACKENDS ${SUPPORTED_BACKENDS})

if(DEFAULT_BACKEND AND NOT DEFAULT_BACKEND STREQUAL "all")
    if(NOT DEFAULT_BACKEND IN_LIST SUPPORTED_BACKENDS)
        message(FATAL_ERROR "Unsupported backend '${DEFAULT_BACKEND}'. Choose from ${SUPPORTED_BACKENDS}, or 'all'.")
    endif()
    set(EDM_BACKENDS "${DEFAULT_BACKEND}")
endif()

set(EDM_PLUGIN_OUTPUT_DIR ${CMAKE_BINARY_DIR}/plugins)
set(EDM_PLUGIN_TARGETS "")

# Link the configs to the directory where ./olympia executable is.
file(CREATE_LINK ${CMAKE_SOURCE_DIR}/config ${CMAKE_BINARY_DIR}/config SYMBOLIC)

## pegasus
if("pegasus" IN_LIST EDM_BACKENDS)

    set(PEGASUS_ADAPTER_DIR ${CMAKE_SOURCE_DIR}/core/edm/adapters/Pegasus)
    set(PEGASUS_SOURCE_DIR ${PEGASUS_ADAPTER_DIR}/pegasus)

    message(STATUS "EDM: Fetching Pegasus into ${PEGASUS_SOURCE_DIR}")

    set(PEGASUS_USE_PARENT_MAVIS TRUE CACHE BOOL "" FORCE)
    set(PEGASUS_USE_PARENT_STF_LIB TRUE CACHE BOOL "" FORCE)
    set(PEGASUS_USE_PARENT_SOFTFLOAT TRUE CACHE BOOL "" FORCE)
    set(PEGASUS_DISABLE_STANDALONE TRUE)
    set(FETCHCONTENT_QUIET FALSE)

    Fetchcontent_Declare(pegasus
        GIT_REPOSITORY https://github.com/sparcians/pegasus.git
        GIT_TAG 70db0ef
        USES_TERMINAL_DOWNLOAD TRUE
        USES_TERMINAL_UPDATE TRUE
        SOURCE_DIR ${PEGASUS_SOURCE_DIR}
    )

    Fetchcontent_GetProperties(pegasus)
    if(NOT pegasus_POPULATED)
        Fetchcontent_Populate(pegasus)
        message(STATUS "EDM: Pegasus source dir: ${pegasus_SOURCE_DIR}")
        set(NO_STF_LTO True)
        include("${pegasus_SOURCE_DIR}/stf_lib/cmake/lto.cmake")
        include_directories(${CMAKE_BINARY_DIR}/_deps/bitset2-src)
        # Directory scoped on purpose: these must reach the pegasus
        # subdirectory added right below as well as the plugin target.
        add_compile_definitions(
            SOFTFLOAT_FAST_INT64
            SOFTFLOAT_FAST_DIV32TO16
            SOFTFLOAT_FAST_DIV64TO32
            SOFTFLOAT_ROUND_ODD
            SOFTFLOAT_BUILTIN_CLZ=1
            SOFTFLOAT_INTRINSIC_INT128=1
        )
        add_subdirectory(${pegasus_SOURCE_DIR} ${pegasus_BINARY_DIR})
        target_link_libraries(pegasuslibs INTERFACE mavis)
    endif()

    # Symlink pegasus sim artifacts into the build root (pegasus loads these at runtime)
    file(CREATE_LINK 
        "${CMAKE_BINARY_DIR}/_deps/pegasus-build/sim/mavis_json"
        "${CMAKE_BINARY_DIR}/mavis_json"
        SYMBOLIC
    )
    file(CREATE_LINK 
        "${CMAKE_BINARY_DIR}/_deps/pegasus-build/sim/arch" 
        "${CMAKE_BINARY_DIR}/arch" 
        SYMBOLIC
    )

    add_dependencies(pegasuslibs softfloat_build)

    # pegasuslibs forces -Werror on every pegasus library. Newer GCCs (15+) emit
    # false-positive -Wmaybe-uninitialized warnings in upstream pegasus sources
    # (e.g. system/PegasusSystem.cpp), so keep those as warnings only.
    target_compile_options(pegasuslibs INTERFACE
        $<$<CXX_COMPILER_ID:GNU>:-Wno-error=maybe-uninitialized>
    )

    # The runtime plugin .so
    add_library(edm_pegasus_plugin SHARED
        ${PEGASUS_ADAPTER_DIR}/Pegasus.cpp
        ${PEGASUS_ADAPTER_DIR}/PegasusPlugin.cpp
    )

    set_target_properties(edm_pegasus_plugin PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY ${EDM_PLUGIN_OUTPUT_DIR}
        OUTPUT_NAME edm_pegasus_plugin
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )

    target_include_directories(edm_pegasus_plugin SYSTEM PRIVATE
        ${CMAKE_BINARY_DIR}/mavis/softfloat_build-prefix/src/softfloat_build/source/include
        ${CMAKE_BINARY_DIR}/mavis/softfloat_build-prefix/src/softfloat_build/source/RISCV
    )

    target_include_directories(edm_pegasus_plugin PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${PEGASUS_ADAPTER_DIR}
        ${PEGASUS_SOURCE_DIR}
        ${PEGASUS_SOURCE_DIR}/cosim
        ${PEGASUS_SOURCE_DIR}/include
    )

    # pegasuscosimlib is a static archive whose transitive link interface pulls
    # in the rest of pegasus plus Sparta, Mavis, STF and softfloat (all static,
    # all built with -fPIC). Shared deps such as Boost / yaml-cpp / hdf5 stay
    # ordinary DT_NEEDED dependencies of the plugin.
    target_link_libraries(edm_pegasus_plugin PRIVATE
        pegasuscosimlib
        pegasuslibs
    )

    target_link_options(edm_pegasus_plugin PRIVATE
        # Make every symbol coming from a static archive local to the .so, so
        # the plugin's Sparta/Mavis/STF never interpose on (or get interposed
        # by) the copies inside olympia.
        -Wl,--exclude-libs,ALL
        # Resolve the plugin's own references to its own definitions.
        -Wl,-Bsymbolic
        # Fail at link time, not at dlopen() time, on a missing symbol.
        -Wl,--no-undefined
    )

    list(APPEND EDM_PLUGIN_TARGETS edm_pegasus_plugin)
endif()

## whisper
if("whisper" IN_LIST EDM_BACKENDS)
    include(ExternalProject)

    set(WHISPER_ADAPTER_DIR ${CMAKE_SOURCE_DIR}/core/edm/adapters/Whisper)
    set(WHISPER_SOURCE_DIR ${WHISPER_ADAPTER_DIR}/whisper)

    if(NOT DEFINED WHISPER_BUILD_JOBS)
        include(ProcessorCount)
        ProcessorCount(WHISPER_BUILD_JOBS)
        if(WHISPER_BUILD_JOBS EQUAL 0)
            set(WHISPER_BUILD_JOBS 2)
        endif()
    endif()

    if(DEFINED Boost_INCLUDE_DIR)
        get_filename_component(WHISPER_BOOST_ROOT ${Boost_INCLUDE_DIR} DIRECTORY)
    elseif(DEFINED ENV{CONDA_PREFIX})
        set(WHISPER_BOOST_ROOT $ENV{CONDA_PREFIX})
    else()
        message(FATAL_ERROR "EDM: cannot determine the boost root for whisper build")
    endif()


    set(WHISPER_LIB "${WHISPER_SOURCE_DIR}/build-Linux/librvcore.a")
    set(WHISPER_VIRTMEM_LIB "${WHISPER_SOURCE_DIR}/virtual_memory/libvirtual_memory.a")
    set(WHISPER_SOFTFLOAT_LIB "${WHISPER_SOURCE_DIR}/third_party/softfloat/build/RISCV-GCC/softfloat.a")
    set(WHISPER_PCI_LIB "${WHISPER_SOURCE_DIR}/pci/libpci.a")


    ExternalProject_Add(whisper_external
        GIT_REPOSITORY https://github.com/tenstorrent/whisper.git
        # Pinned to a SHA: no GIT_SHALLOW, since a shallow clone only fetches
        # branch tips and this commit is no longer the tip of any branch.
        GIT_TAG f989924823fa6fb8c5c1116b8a81930a813a5a15
        GIT_PROGRESS TRUE
        PREFIX ${CMAKE_BINARY_DIR}/whisper-build
        SOURCE_DIR ${WHISPER_SOURCE_DIR}
        BUILD_IN_SOURCE 1
        BUILD_COMMAND ${CMAKE_MAKE_PROGRAM} -C ${WHISPER_SOURCE_DIR}
        -j ${WHISPER_BUILD_JOBS}
        CXX=${CMAKE_CXX_COMPILER}
        CXX_STD=c++20
        BOOST_ROOT=${WHISPER_BOOST_ROOT}
        MEM_CALLBACK=0
        INSTALL_COMMAND ""
        CONFIGURE_COMMAND ""
        UPDATE_COMMAND ""
        BUILD_BYPRODUCTS ${WHISPER_LIB} ${WHISPER_VIRTMEM_LIB} ${WHISPER_SOFTFLOAT_LIB} ${WHISPER_PCI_LIB}
        LOG_DOWNLOAD ON
        LOG_BUILD ON
    )

    # Create the runtime plugin .so file
    add_library(edm_whisper_plugin SHARED
        ${WHISPER_ADAPTER_DIR}/Whisper.cpp
        ${WHISPER_ADAPTER_DIR}/WhisperPlugin.cpp
    )

    add_dependencies(edm_whisper_plugin whisper_external)

    set_target_properties(edm_whisper_plugin PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY ${EDM_PLUGIN_OUTPUT_DIR}
        OUTPUT_NAME edm_whisper_plugin
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )

    target_compile_options(edm_whisper_plugin PRIVATE -Wno-error=attributes)

    target_include_directories(edm_whisper_plugin PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${WHISPER_ADAPTER_DIR}
        ${WHISPER_SOURCE_DIR}
    )


    target_link_options(edm_whisper_plugin PRIVATE
        -Wl,--whole-archive
        ${WHISPER_LIB}
        ${WHISPER_VIRTMEM_LIB}
        ${WHISPER_SOFTFLOAT_LIB}
        ${WHISPER_PCI_LIB}
        -Wl,--no-whole-archive
        -Wl,-Bsymbolic
        -Wl,--exclude-libs,ALL
    )

    target_link_libraries(edm_whisper_plugin PRIVATE
        Boost::program_options
        Threads::Threads
        z dl rt util m
    )

    list(APPEND EDM_PLUGIN_TARGETS edm_whisper_plugin)
endif()

add_library(edm STATIC ${CMAKE_CURRENT_SOURCE_DIR}/EDMFactory.cpp)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(edm PRIVATE "-Qunused-arguments")
endif()

target_compile_features(edm PUBLIC cxx_std_17)
target_include_directories(edm PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)
target_link_libraries(edm PUBLIC ${CMAKE_DL_LIBS})
target_compile_definitions(edm PRIVATE
    EDM_PLUGIN_DIR="${EDM_PLUGIN_OUTPUT_DIR}"
)

# The host never links against a plugin, but building olympia should still
# build the plugins it is going to dlopen().
if(EDM_PLUGIN_TARGETS)
    add_dependencies(edm ${EDM_PLUGIN_TARGETS})
endif()
