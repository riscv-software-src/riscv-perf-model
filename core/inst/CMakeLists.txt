find_package(Boost REQUIRED COMPONENTS json)

add_library(core_inst STATIC
    Inst.cpp
    InstArchInfo.cpp
    InstGroup.cpp
    LoadStoreInstInfo.cpp
)

target_sources(core_inst PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/Inst.hpp>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/InstFwd.hpp>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/InstAllocation.hpp>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/InstArchInfo.hpp>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/InstGroup.hpp>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/LoadStoreInstInfo.hpp>
)

target_include_directories(core_inst PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(core_inst
    PRIVATE Boost::json
    PUBLIC stf mavis core_utils core_memory
)

add_library(core_instgen STATIC
    InstGenerator.cpp
)

target_sources(core_instgen PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/InstGenerator.hpp>
)

target_include_directories(core_instgen PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(core_instgen
    PUBLIC core_inst
)
