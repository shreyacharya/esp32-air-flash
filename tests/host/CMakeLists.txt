# Host unit tests for the portable components (gcc on the PC, no ESP-IDF).
cmake_minimum_required(VERSION 3.16)
project(esp32_air_flash_host_tests C)
set(CMAKE_C_STANDARD 11)
add_compile_options(-Wall -Wextra -Werror)
enable_testing()

add_library(unity STATIC unity/src/unity.c)
target_include_directories(unity PUBLIC unity/src)

function(add_unity_test name)
    cmake_parse_arguments(T "" "" "SOURCES;INCLUDES" ${ARGN})
    add_executable(${name} ${name}.c ${T_SOURCES})
    target_include_directories(${name} PRIVATE ${T_INCLUDES})
    target_link_libraries(${name} PRIVATE unity)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_unity_test(test_smoke)
add_unity_test(test_ota_rules
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/../../components/ota_rules/ota_rules.c
    INCLUDES ${CMAKE_CURRENT_LIST_DIR}/../../components/ota_rules/include)
