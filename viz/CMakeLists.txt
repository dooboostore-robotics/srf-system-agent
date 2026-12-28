# Viewer plugins (core · Qt · web · terminal). Each library is built only where its srf-viz target and srf_system_agent exist,
# so this folder can be added from srf-system-agent's own CMakeLists (after srf-viz) or straight from an app viewer:
#   add_subdirectory(<srf-system-agent>/viz ${CMAKE_CURRENT_BINARY_DIR}/srf_system_agent_viz)
# Adding it twice is safe (the targets are defined once).
#
# core/  — Qt · 터미널이 같이 쓰는 화면과 상관없는 모델 · 글 규칙 (srf_system_agent::viz_core)
# qt/    — Qt 패널 (srf_system_agent::viz_qt)   web/ — 웹 패널 (srf_system_agent::viz_web)   tui/ — 터미널 화면 (srf_system_agent::viz_tui)   tests/ — 시험
if(TARGET srf_viz::core AND TARGET srf_system_agent::srf_system_agent AND NOT TARGET srf_system_agent_viz_core)
  add_library(srf_system_agent_viz_core STATIC core/resource_monitor.cpp core/resource_report.cpp)
  add_library(srf_system_agent::viz_core ALIAS srf_system_agent_viz_core)
  target_include_directories(srf_system_agent_viz_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(srf_system_agent_viz_core PUBLIC srf_viz::core srf_system_agent::srf_system_agent)
  target_compile_options(srf_system_agent_viz_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(TARGET srf_viz::qt AND TARGET srf_system_agent_viz_core AND TARGET srf_system_agent::srf_system_agent AND NOT TARGET srf_system_agent_viz_qt)
  add_library(srf_system_agent_viz_qt STATIC qt/resources_plugin.cpp qt/terminal_panel.cpp)
  add_library(srf_system_agent::viz_qt ALIAS srf_system_agent_viz_qt)
  set_target_properties(srf_system_agent_viz_qt PROPERTIES AUTOMOC ON)
  target_include_directories(srf_system_agent_viz_qt PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/qt)
  target_link_libraries(srf_system_agent_viz_qt PUBLIC srf_viz::qt srf_system_agent::viz_core srf_system_agent::srf_system_agent)
  target_compile_options(srf_system_agent_viz_qt PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(TARGET srf_viz::web AND TARGET srf_system_agent::srf_system_agent AND NOT TARGET srf_system_agent_viz_web)
  add_library(srf_system_agent_viz_web STATIC web/srf_system_agent_web_plugins.cpp)
  add_library(srf_system_agent::viz_web ALIAS srf_system_agent_viz_web)
  target_include_directories(srf_system_agent_viz_web PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/web)
  target_link_libraries(srf_system_agent_viz_web PUBLIC srf_viz::web srf_system_agent::srf_system_agent)
  target_compile_definitions(srf_system_agent_viz_web PRIVATE SRF_SYSTEM_AGENT_VIZ_WEB_WWW="${CMAKE_CURRENT_SOURCE_DIR}/../artifacts/viz/web")
  target_compile_options(srf_system_agent_viz_web PRIVATE -Wall -Wextra -Wpedantic)
  srf_viz_web_library(srf_system_agent_viz_web)  # web/*.ts → ../artifacts/viz/web/srf_system_agent.js
  if(SRF_SYSTEM_AGENT_BUILD_TESTS AND NODE_EXECUTABLE)  # 진짜 Chrome 으로: 없으면 건너뛴다
    get_target_property(_srf_system_agent_viz_dir srf_viz_core SOURCE_DIR)
    add_executable(srf_system_agent_viz_web_viewer tests/web_viewer.cpp)
    target_link_libraries(srf_system_agent_viz_web_viewer PRIVATE srf_system_agent::viz_web)
    target_compile_options(srf_system_agent_viz_web_viewer PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME srf_system_agent_viz_web COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_web.mjs $<TARGET_FILE:srf_system_agent_viz_web_viewer> ${_srf_system_agent_viz_dir})
    set_tests_properties(srf_system_agent_viz_web PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
  endif()
endif()

if(TARGET srf_viz::tui AND TARGET srf_system_agent_viz_core AND NOT TARGET srf_system_agent_viz_tui)
  add_library(srf_system_agent_viz_tui STATIC tui/resources_page.cpp tui/resources_plugin.cpp)
  add_library(srf_system_agent::viz_tui ALIAS srf_system_agent_viz_tui)
  target_link_libraries(srf_system_agent_viz_tui PUBLIC srf_system_agent::viz_core srf_viz::tui)
  target_compile_options(srf_system_agent_viz_tui PRIVATE -Wall -Wextra -Wpedantic)
  if(SRF_SYSTEM_AGENT_VIZ_BUILD_TESTS)
    get_target_property(_srf_system_agent_viz_engine_dir srf_engine SOURCE_DIR)  # 엔진 시험 틀 (srf-engine/tests)
    add_executable(srf_system_agent_viz_tests tests/test_resources.cpp ${_srf_system_agent_viz_engine_dir}/tests/test_main.cpp)
    target_include_directories(srf_system_agent_viz_tests PRIVATE ${_srf_system_agent_viz_engine_dir}/tests)
    target_link_libraries(srf_system_agent_viz_tests PRIVATE srf_system_agent::viz_tui)
    target_compile_options(srf_system_agent_viz_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME srf_system_agent_viz_tests COMMAND srf_system_agent_viz_tests)
  endif()
endif()

srf_engine_translations(srf_system_agent_viz_core srf_system_agent_viz_qt srf_system_agent_viz_web)  # ../artifacts/lang
