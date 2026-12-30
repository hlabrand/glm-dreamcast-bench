cmake_minimum_required(VERSION 3.14)
project(glm_dc_pmcr_bench LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(glm 1.1.0 CONFIG REQUIRED)

set(BENCH_FLAGS -O3 -DNDEBUG -Wall -Wextra -Werror)

# 1. Pure scalar baseline (-DGLM_FORCE_PURE, header path only without -DGLM_FORCE_SH4ZAM)
add_library(kernels_pure OBJECT kernels.cpp)
target_compile_options(kernels_pure PRIVATE ${BENCH_FLAGS})
target_include_directories(kernels_pure PRIVATE
	$<TARGET_PROPERTY:glm::glm-header-only,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_definitions(kernels_pure PRIVATE
	GLM_FORCE_PURE
	GLM_BENCH_NS=glm_bench_pure
	GLM_BENCH_TABLE_SYM=g_bench_pure
	GLM_BENCH_TIER_NAME=Pure
	GLM_BENCH_ALLOW_MISALIGNED_MAT4=1)

# 2. Default drop-in SH4ZAM (packed_highp: exact FIPR + FSQRT + XMTRX/FTRV)
add_library(kernels_sh4_default OBJECT kernels.cpp)
target_compile_options(kernels_sh4_default PRIVATE ${BENCH_FLAGS})
target_link_libraries(kernels_sh4_default PRIVATE glm::glm-header-only)
target_compile_definitions(kernels_sh4_default PRIVATE
	GLM_BENCH_NS=glm_bench_sh4_default
	GLM_BENCH_TABLE_SYM=g_bench_sh4_default
	GLM_BENCH_TIER_NAME=SH4ZAM
	GLM_BENCH_ALLOW_MISALIGNED_MAT4=1)

# 3. 8-byte aligned SH4ZAM (aligned_highp: direct FMOV.D + IEEE highp)
add_library(kernels_sh4_aligned OBJECT kernels.cpp)
target_compile_options(kernels_sh4_aligned PRIVATE ${BENCH_FLAGS})
target_link_libraries(kernels_sh4_aligned PRIVATE glm::glm-header-only)
target_compile_definitions(kernels_sh4_aligned PRIVATE
	GLM_FORCE_DEFAULT_ALIGNED_GENTYPES
	GLM_BENCH_NS=glm_bench_sh4_aligned
	GLM_BENCH_TABLE_SYM=g_bench_sh4_aligned
	GLM_BENCH_TIER_NAME=Aligned
	GLM_BENCH_ALLOW_MISALIGNED_MAT4=0)

# 4. 8-byte aligned + Fast-Math SH4ZAM (FMOV.D + FSRRA + FSCA)
add_library(kernels_sh4_fast OBJECT kernels.cpp)
target_compile_options(kernels_sh4_fast PRIVATE ${BENCH_FLAGS})
target_link_libraries(kernels_sh4_fast PRIVATE glm::glm-header-only)
target_compile_definitions(kernels_sh4_fast PRIVATE
	GLM_FORCE_DEFAULT_ALIGNED_GENTYPES
	GLM_FORCE_SH4ZAM_FAST
	GLM_BENCH_NS=glm_bench_sh4_fast
	GLM_BENCH_TABLE_SYM=g_bench_sh4_fast
	GLM_BENCH_TIER_NAME=Fast
	GLM_BENCH_ALLOW_MISALIGNED_MAT4=0)

add_executable(bench-glm-sh4
	main.cpp
	$<TARGET_OBJECTS:kernels_pure>
	$<TARGET_OBJECTS:kernels_sh4_default>
	$<TARGET_OBJECTS:kernels_sh4_aligned>
	$<TARGET_OBJECTS:kernels_sh4_fast>)
target_compile_options(bench-glm-sh4 PRIVATE ${BENCH_FLAGS})
target_link_libraries(bench-glm-sh4 PRIVATE glm::glm-header-only)
