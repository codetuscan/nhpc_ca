cmake_minimum_required(VERSION 3.10)
project(MPI_OP2_CA_Demo C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -O2")

# Find required packages
find_package(HDF5 REQUIRED COMPONENTS C)
find_package(MPI)

# Get paths from environment (set by setup_env.sh)
set(PARMETIS_ROOT $ENV{PARMETIS_ROOT})
set(METIS_ROOT $ENV{METIS_ROOT})
set(GKLIB_ROOT $ENV{GKLIB_ROOT})

# Fallback to default location if not set
if(NOT METIS_ROOT)
    set(METIS_ROOT "$ENV{HOME}/NHPC_deps/metis")
endif()

if(NOT PARMETIS_ROOT)
    set(PARMETIS_ROOT "$ENV{HOME}/NHPC_deps/parmetis")
endif()

# Include directories
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${HDF5_INCLUDE_DIRS}
)

# Add MPI if available
if(MPI_FOUND)
    include_directories(${MPI_C_INCLUDE_PATH})
endif()

# Add METIS/ParMETIS if available
if(EXISTS ${PARMETIS_ROOT})
    include_directories(${PARMETIS_ROOT}/include)
    link_directories(${PARMETIS_ROOT}/lib)
endif()

if(EXISTS ${METIS_ROOT})
    include_directories(${METIS_ROOT}/include)
    link_directories(${METIS_ROOT}/lib)
endif()

if(EXISTS ${GKLIB_ROOT})
    include_directories(${GKLIB_ROOT}/include)
    link_directories(${GKLIB_ROOT}/lib)
endif()

# Source files
set(LIB_SOURCES
    src/mesh.c
    src/mesh_loader.c
    src/partition.c
    src/halo.c
    src/loop_chain.c
    src/ca_optimizer.c
    src/perf_model.c
)

# Create library
add_library(ca_op2 STATIC ${LIB_SOURCES})
target_link_libraries(ca_op2
    ${HDF5_LIBRARIES}
    m
)

# Add METIS library if available
if(EXISTS ${METIS_ROOT})
    target_link_libraries(ca_op2 ${METIS_ROOT}/lib/libmetis.a)
    # Also need GKlib for METIS
    if(EXISTS ${GKLIB_ROOT})
        target_link_libraries(ca_op2 ${GKLIB_ROOT}/lib/libGKlib.a)
    endif()
endif()

# Demo executable
add_executable(mesh_loader_demo demo/mesh_loader_demo.c)
target_link_libraries(mesh_loader_demo
    ca_op2
    ${HDF5_LIBRARIES}
    m
)

# Partition demo executable
add_executable(partition_demo demo/partition_demo.c)
target_link_libraries(partition_demo
    ca_op2
    ${HDF5_LIBRARIES}
)

if(EXISTS ${METIS_ROOT})
    target_link_libraries(partition_demo ${METIS_ROOT}/lib/libmetis.a)
endif()

if(EXISTS ${GKLIB_ROOT})
    target_link_libraries(partition_demo ${GKLIB_ROOT}/lib/libGKlib.a)
endif()

target_link_libraries(partition_demo m)

# Halo demo executable
add_executable(halo_demo demo/halo_demo.c)
target_link_libraries(halo_demo
    ca_op2
    ${HDF5_LIBRARIES}
)
if(EXISTS ${METIS_ROOT})
    target_link_libraries(halo_demo ${METIS_ROOT}/lib/libmetis.a)
endif()
if(EXISTS ${GKLIB_ROOT})
    target_link_libraries(halo_demo ${GKLIB_ROOT}/lib/libGKlib.a)
endif()
target_link_libraries(halo_demo m)

# Loop-chain demo executable
add_executable(loop_chain_demo demo/loop_chain_demo.c)
target_link_libraries(loop_chain_demo
    ca_op2
    ${HDF5_LIBRARIES}
)
target_link_libraries(loop_chain_demo m)

# CA optimizer demo executable
add_executable(ca_optimizer_demo demo/ca_optimizer_demo.c)
target_link_libraries(ca_optimizer_demo
    ca_op2
    ${HDF5_LIBRARIES}
)
if(EXISTS ${METIS_ROOT})
    target_link_libraries(ca_optimizer_demo ${METIS_ROOT}/lib/libmetis.a)
endif()
if(EXISTS ${GKLIB_ROOT})
    target_link_libraries(ca_optimizer_demo ${GKLIB_ROOT}/lib/libGKlib.a)
endif()
target_link_libraries(ca_optimizer_demo m)

# Print configuration
message(STATUS "=== MPI_OP2 CA Demo Configuration ===")
message(STATUS "HDF5 found: ${HDF5_FOUND}")
message(STATUS "HDF5 include: ${HDF5_INCLUDE_DIRS}")
message(STATUS "MPI found: ${MPI_FOUND}")
if(EXISTS ${PARMETIS_ROOT})
    message(STATUS "ParMETIS root: ${PARMETIS_ROOT}")
endif()
if(EXISTS ${METIS_ROOT})
    message(STATUS "METIS root: ${METIS_ROOT}")
endif()
message(STATUS "====================================")
