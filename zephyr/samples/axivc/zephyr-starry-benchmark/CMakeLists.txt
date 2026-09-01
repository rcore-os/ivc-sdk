cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(axivc_zephyr_starry_benchmark)

target_sources(app PRIVATE src/main.cpp)

if(DEFINED ENV{AXIVC_BENCH_ITERATIONS} AND NOT "$ENV{AXIVC_BENCH_ITERATIONS}" STREQUAL "")
	target_compile_definitions(app PRIVATE AXIVC_BENCH_ITERATIONS=$ENV{AXIVC_BENCH_ITERATIONS})
endif()
