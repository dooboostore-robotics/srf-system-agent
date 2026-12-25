cmake_minimum_required(VERSION 3.25)
project(srf_system_agent VERSION 0.0.1 LANGUAGES CXX)

# A parent's SRF_BUILD_TESTS (e.g. an app that turns tests off before add_subdirectory) decides the default.
set(_srf_system_agent_tests_default ${PROJECT_IS_TOP_LEVEL})
if(NOT PROJECT_IS_TOP_LEVEL AND DEFINED SRF_BUILD_TESTS)
  set(_srf_system_agent_tests_default ${SRF_BUILD_TESTS})
endif()

# srf_engine::srf_engine comes from the parent project, or from a srf-engine checkout (default: next to this repo).
if(NOT TARGET srf_engine::srf_engine)
  set(SRF_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../srf-engine" CACHE PATH "srf-engine checkout (fetched from GitHub when missing)")
  set(SRF_ENGINE_GIT_TAG "main" CACHE STRING "srf-engine branch or tag to fetch when there is no checkout")
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  set(SRF_BUILD_TESTS OFF)
  set(SRF_BUILD_BENCH OFF)
  if(EXISTS "${SRF_ENGINE_DIR}/CMakeLists.txt")
    add_subdirectory(${SRF_ENGINE_DIR} srf_engine_build)
  else()  # not next to this repo: fetch it once on the first configure
    include(FetchContent)
    FetchContent_Declare(srf_engine GIT_REPOSITORY https://github.com/dooboostore-robotics/srf-engine.git GIT_TAG ${SRF_ENGINE_GIT_TAG} GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(srf_engine)
  endif()
endif()

option(SRF_SYSTEM_AGENT_BUILD_TESTS "Build srf_system_agent tests" ${_srf_system_agent_tests_default})

# The system_agent node: this machine's CPU / RAM / swap / temperature / GPU on diagnostics ("Resources"), system/command and PTY terminals.
add_library(srf_system_agent STATIC
  src/nodes/system_agent_node.cpp
  src/resources.cpp
)
add_library(srf_system_agent::srf_system_agent ALIAS srf_system_agent)
srf_engine_translations(srf_system_agent)  # artifacts/lang
target_include_directories(srf_system_agent PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(srf_system_agent PUBLIC srf_engine::srf_engine)
target_compile_options(srf_system_agent PRIVATE -Wall -Wextra -Wpedantic)
if(SRF_SYSTEM_AGENT_BUILD_TESTS)
  get_target_property(SRF_ENGINE_SOURCE_DIR srf_engine SOURCE_DIR)  # the engine's test framework (srf-engine/tests)
  enable_testing()
  add_executable(srf_system_agent_tests
    tests/test_system_agent.cpp
    ${SRF_ENGINE_SOURCE_DIR}/tests/test_main.cpp)
  target_include_directories(srf_system_agent_tests PRIVATE ${SRF_ENGINE_SOURCE_DIR}/tests ${CMAKE_CURRENT_SOURCE_DIR}/viz)  # viz/core/terminal_text.hpp (no viewer needed)
  target_compile_definitions(srf_system_agent_tests PRIVATE SRF_SYSTEM_AGENT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(srf_system_agent_tests PRIVATE srf_system_agent::srf_system_agent)
  target_compile_options(srf_system_agent_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME srf_system_agent_tests COMMAND srf_system_agent_tests)
endif()

# Viewer plugins (optional): built only when the srf-viz targets exist (srf-viz added before this library).
# App viewers built elsewhere add viz/ themselves, like srf-nav's viz/.
add_subdirectory(viz)

install(TARGETS srf_system_agent ARCHIVE DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)
