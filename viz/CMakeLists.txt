# Viewer plugins (Qt · web · terminal). Each library is built only where its srf-viz target and srf_system_agent exist,
# so this folder can be added from srf-system-agent's own CMakeLists (after srf-viz) or straight from an app viewer:
#   add_subdirectory(<srf-system-agent>/viz ${CMAKE_CURRENT_BINARY_DIR}/srf_system_agent_viz)
# Adding it twice is safe (the targets are defined once).
if(TARGET srf_viz::qt AND TARGET srf_system_agent::srf_system_agent AND NOT TARGET srf_system_agent_viz_qt)
  add_library(srf_system_agent_viz_qt STATIC qt/resources_plugin.cpp)
  add_library(srf_system_agent::viz_qt ALIAS srf_system_agent_viz_qt)
  set_target_properties(srf_system_agent_viz_qt PROPERTIES AUTOMOC ON)
  target_include_directories(srf_system_agent_viz_qt PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/qt)
  target_link_libraries(srf_system_agent_viz_qt PUBLIC srf_viz::qt srf_system_agent::srf_system_agent)
  target_compile_options(srf_system_agent_viz_qt PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(TARGET srf_viz::web AND TARGET srf_system_agent::srf_system_agent AND NOT TARGET srf_system_agent_viz_web)
  add_library(srf_system_agent_viz_web STATIC web/srf_system_agent_web_plugins.cpp)
  add_library(srf_system_agent::viz_web ALIAS srf_system_agent_viz_web)
  target_include_directories(srf_system_agent_viz_web PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/web)
  target_link_libraries(srf_system_agent_viz_web PUBLIC srf_viz::web srf_system_agent::srf_system_agent)
  target_compile_definitions(srf_system_agent_viz_web PRIVATE SRF_SYSTEM_AGENT_VIZ_WEB_WWW="${CMAKE_CURRENT_SOURCE_DIR}/web/www")
  target_compile_options(srf_system_agent_viz_web PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(TARGET srf_viz::tui AND TARGET srf_system_agent::srf_system_agent AND NOT TARGET srf_system_agent_viz_tui)
  add_library(srf_system_agent_viz_tui STATIC tui/resources_plugin.cpp)
  add_library(srf_system_agent::viz_tui ALIAS srf_system_agent_viz_tui)
  target_include_directories(srf_system_agent_viz_tui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tui)
  target_link_libraries(srf_system_agent_viz_tui PUBLIC srf_viz::tui srf_system_agent::srf_system_agent)
  target_compile_options(srf_system_agent_viz_tui PRIVATE -Wall -Wextra -Wpedantic)
endif()
