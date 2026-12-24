add_library(sgm_check STATIC check.cpp circuits.cpp matching.cpp referee.cpp spellings.cpp)
sgm_settings(sgm_check)
target_include_directories(sgm_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(sgm_check PRIVATE SGM_CIRCUITS="${CMAKE_CURRENT_SOURCE_DIR}/circuits/")
target_link_libraries(sgm_check PUBLIC sgm_spice)

# Each file is a program of its own. They may look into the internals of the libraries.
foreach(name algorithms_test alignment_test clean_test containment_test function_test inside_test json_test match_test
             spice_test view_test)
  add_executable(${name} ${name}.cpp)
  sgm_settings(${name})
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/spice)
  target_link_libraries(${name} PRIVATE sgm_check)
  add_test(NAME ${name} COMMAND ${name})
endforeach()

if(TARGET sgm_netlist_db)
  add_executable(netlist_db_test netlist_db_test.cpp)
  sgm_settings(netlist_db_test)
  target_include_directories(netlist_db_test PRIVATE ${PROJECT_SOURCE_DIR}/src)
  target_compile_definitions(netlist_db_test PRIVATE SGM_CIRCUITS="${CMAKE_CURRENT_SOURCE_DIR}/circuits/"
    SGM_DEMO="${PROJECT_SOURCE_DIR}/demo/")
  target_link_libraries(netlist_db_test PRIVATE sgm_check sgm_netlist_db)
  add_test(NAME netlist_db_test COMMAND netlist_db_test)
endif()

add_executable(sgm_benchmark benchmark.cpp)
sgm_settings(sgm_benchmark)
target_include_directories(sgm_benchmark PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sgm_benchmark PRIVATE sgm_check)
add_test(NAME accuracy COMMAND sgm_benchmark --rounds 1)

add_test(NAME tool COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:subckt_match> -DDEMO=${PROJECT_SOURCE_DIR}/demo
  -DOUT=${CMAKE_CURRENT_BINARY_DIR}/tool_test -P ${CMAKE_CURRENT_SOURCE_DIR}/tool_test.cmake)

# The program that shows how to use the library without netlist files.
add_executable(own_input ${PROJECT_SOURCE_DIR}/demo/own_input.cpp)
sgm_settings(own_input)
target_link_libraries(own_input PRIVATE sgm)
add_test(NAME own_input COMMAND own_input)
set_tests_properties(own_input PROPERTIES PASS_REGULAR_EXPRESSION
  "ota: SAME\n.*block_a: LIKELY\n  CONTAINS ota, score 91.7\n    net inp = p1\n.*block_b: NO MATCH")

# The same for netlists that netlist-db has read.
set(with_netlist_db OFF)
if(TARGET sgm_netlist_db)
  set(with_netlist_db ON)
  add_executable(netlist_db_demo ${PROJECT_SOURCE_DIR}/demo/netlist_db.cpp)
  sgm_settings(netlist_db_demo)
  target_link_libraries(netlist_db_demo PRIVATE sgm_netlist_db)
  add_test(NAME netlist_db_demo COMMAND netlist_db_demo examples/ota_5t.sp candidates/group_a.sp candidates/group_b.sp
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}/demo)
  set_tests_properties(netlist_db_demo PROPERTIES PASS_REGULAR_EXPRESSION "SAME, IDENTICAL ota_5t")
endif()

add_test(NAME package COMMAND ${CMAKE_COMMAND} -DBUILD=${PROJECT_BINARY_DIR} -DDEMO=${PROJECT_SOURCE_DIR}/demo
  -DOUT=${CMAKE_CURRENT_BINARY_DIR}/package_test -DCOMPILER=${CMAKE_CXX_COMPILER} -DFLAGS=${CMAKE_CXX_FLAGS}
  -DGENERATOR=${CMAKE_GENERATOR} -DNETLIST_DB=${with_netlist_db} -DPREFIX=${SGM_NETLIST_DB}
  -P ${CMAKE_CURRENT_SOURCE_DIR}/package_test.cmake)
