cmake_minimum_required(VERSION 3.15)
project(subckt_graph_match VERSION 1.0.0 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(is_top_level ON)
else()
  set(is_top_level OFF)
endif()
if(POLICY CMP0126)
  cmake_policy(SET CMP0126 NEW)  # a project that contains this one can set the variables below
endif()
option(SGM_SPICE "Build the SPICE reader and the command-line tool" ON)
option(SGM_TESTS "Build the tests and the benchmark" ${is_top_level})
option(SGM_WERROR "Treat warnings as errors" OFF)
set(SGM_NETLIST_DB "" CACHE PATH "The sources of netlist-db, or the folder where it is installed")
set(SGM_SANITIZE "" CACHE STRING "Build with sanitizers, for example address,undefined or thread")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Threads REQUIRED)
include(GNUInstallDirs)

function(sgm_settings target)
  target_compile_features(${target} PUBLIC cxx_std_17)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    if(SGM_WERROR)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
  if(SGM_SANITIZE)
    target_compile_options(${target} PRIVATE -fsanitize=${SGM_SANITIZE} -fno-omit-frame-pointer -g)
    target_link_libraries(${target} PRIVATE -fsanitize=${SGM_SANITIZE})
  endif()
endfunction()

# The matcher. It knows nothing about netlist formats.
add_library(sgm
  src/align.cpp
  src/assign.cpp
  src/circuit.cpp
  src/clean.cpp
  src/compare.cpp
  src/containment.cpp
  src/device_types.cpp
  src/function.cpp
  src/gates.cpp
  src/graph.cpp
  src/isomorphism.cpp
  src/json.cpp
  src/matcher.cpp
  src/overview.cpp
  src/proof.cpp
  src/roles.cpp
  src/simulate.cpp
  src/stacks.cpp
  src/text.cpp
  src/view.cpp)
add_library(sgm::sgm ALIAS sgm)
sgm_settings(sgm)
target_include_directories(sgm
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE src)
target_link_libraries(sgm PUBLIC Threads::Threads)
set(installed sgm)
set(dependencies Threads)
set(headers include/sgm/circuit.h include/sgm/device_types.h include/sgm/json.h include/sgm/matcher.h)

if(SGM_SPICE)
  add_library(sgm_spice spice/devices.cpp spice/expression.cpp spice/lines.cpp spice/spice.cpp)
  add_library(sgm::spice ALIAS sgm_spice)
  set_target_properties(sgm_spice PROPERTIES EXPORT_NAME spice)
  sgm_settings(sgm_spice)
  target_include_directories(sgm_spice PRIVATE src)
  target_link_libraries(sgm_spice PUBLIC sgm)

  # Netlists that netlist-db has read. A project that contains both can also add netlist-db itself.
  if(SGM_NETLIST_DB AND NOT TARGET spice::spice)
    if(EXISTS ${SGM_NETLIST_DB}/CMakeLists.txt)
      add_subdirectory(${SGM_NETLIST_DB} netlist-db)
    else()
      find_package(spice_frontend QUIET PATHS ${SGM_NETLIST_DB} NO_DEFAULT_PATH)
      if(NOT TARGET spice::spice)
        message(FATAL_ERROR "SGM_NETLIST_DB: ${SGM_NETLIST_DB} has neither the sources of netlist-db nor an installed one")
      endif()
    endif()
  endif()
  if(TARGET spice::spice)
    add_library(sgm_netlist_db netlist_db/netlist_db.cpp)
    add_library(sgm::netlist_db ALIAS sgm_netlist_db)
    set_target_properties(sgm_netlist_db PROPERTIES EXPORT_NAME netlist_db)
    sgm_settings(sgm_netlist_db)
    target_include_directories(sgm_netlist_db PRIVATE spice src)
    target_link_libraries(sgm_netlist_db PUBLIC sgm_spice spice::spice)
  endif()

  add_executable(subckt_match app/arguments.cpp app/main.cpp app/netlists.cpp app/report.cpp)
  sgm_settings(subckt_match)
  target_include_directories(subckt_match PRIVATE src)
  if(TARGET sgm_netlist_db)
    target_sources(subckt_match PRIVATE app/spice_cells_netlist_db.cpp)
    target_link_libraries(subckt_match PRIVATE sgm_netlist_db)
    list(APPEND installed sgm_netlist_db)
    list(APPEND headers include/sgm/netlist_db.h)
    list(APPEND dependencies spice_frontend)
  else()
    target_sources(subckt_match PRIVATE app/spice_cells.cpp)
    target_link_libraries(subckt_match PRIVATE sgm_spice)
  endif()
  list(APPEND installed sgm_spice subckt_match)
  list(APPEND headers include/sgm/spice.h)
endif()

if(SGM_TESTS AND SGM_SPICE)
  enable_testing()
  add_subdirectory(tests)
endif()

# For find_package(sgm) in other projects
include(CMakePackageConfigHelpers)
set(package_dir ${CMAKE_INSTALL_LIBDIR}/cmake/sgm)
file(WRITE ${PROJECT_BINARY_DIR}/sgmConfig.cmake "include(CMakeFindDependencyMacro)\n")
foreach(name ${dependencies})
  file(APPEND ${PROJECT_BINARY_DIR}/sgmConfig.cmake "find_dependency(${name})\n")
endforeach()
file(APPEND ${PROJECT_BINARY_DIR}/sgmConfig.cmake "include(\${CMAKE_CURRENT_LIST_DIR}/sgmTargets.cmake)\n")
write_basic_package_version_file(${PROJECT_BINARY_DIR}/sgmConfigVersion.cmake COMPATIBILITY SameMajorVersion)
install(FILES ${PROJECT_BINARY_DIR}/sgmConfig.cmake ${PROJECT_BINARY_DIR}/sgmConfigVersion.cmake
  DESTINATION ${package_dir})
install(EXPORT sgm FILE sgmTargets.cmake NAMESPACE sgm:: DESTINATION ${package_dir})
install(TARGETS ${installed} EXPORT sgm
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES ${headers} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/sgm)
