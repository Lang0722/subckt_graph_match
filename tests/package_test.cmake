# Installs the library into an empty folder and builds a program that finds it there, as another project would.
# Usage: cmake -DBUILD=... -DDEMO=... -DOUT=... -DCOMPILER=... -DFLAGS=... -DGENERATOR=... -DNETLIST_DB=ON|OFF
#   -DPREFIX=(where netlist-db is installed) -P package_test.cmake

function(run)
  execute_process(COMMAND ${ARGN} RESULT_VARIABLE code OUTPUT_VARIABLE text ERROR_VARIABLE text)
  if(NOT code EQUAL 0)
    message(FATAL_ERROR "${ARGN}\n${text}")
  endif()
endfunction()

file(REMOVE_RECURSE ${OUT})
file(WRITE ${OUT}/CMakeLists.txt "cmake_minimum_required(VERSION 3.15)
project(other LANGUAGES CXX)
find_package(sgm 1 REQUIRED)
add_executable(other ${DEMO}/own_input.cpp)
target_link_libraries(other PRIVATE sgm::sgm)
enable_testing()
add_test(NAME other COMMAND other)
")
if(NETLIST_DB)
  file(APPEND ${OUT}/CMakeLists.txt "add_executable(with_netlist_db ${DEMO}/netlist_db.cpp)
target_link_libraries(with_netlist_db PRIVATE sgm::netlist_db)
add_test(NAME with_netlist_db COMMAND with_netlist_db ${DEMO}/examples/ota_5t.sp ${DEMO}/candidates/group_a.sp)
")
endif()
run(${CMAKE_COMMAND} --install ${BUILD} --prefix ${OUT}/installed)
run(${CMAKE_COMMAND} -S ${OUT} -B ${OUT}/build -G ${GENERATOR} "-DCMAKE_PREFIX_PATH=${OUT}/installed\;${PREFIX}"
  -DCMAKE_CXX_COMPILER=${COMPILER} "-DCMAKE_CXX_FLAGS=${FLAGS}")
run(${CMAKE_COMMAND} --build ${OUT}/build)
run(${CMAKE_COMMAND} -E chdir ${OUT}/build ${CMAKE_CTEST_COMMAND})
