// The web viewer with the resources panel, for test_web.mjs. No robot is attached: the test plays two Apps in the page
#include <cstdio>
#include <string>
#include <utility>

#include "srf_engine/app.hpp"
#include "srf_system_agent_web_plugins.hpp"
#include "srf_viz/web/viz_web.hpp"
#include "srf_viz/web/viz_web_cli.hpp"

int main(int argc, char** argv) {
  srf_viz::web::VizWebOptions options;
  bool help = false;
  std::string error;
  if (!srf_viz::web::parse_viz_web_options(argc, argv, options, help, error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
  srf_viz::web::VizWebPluginRegistry registry;
  srf_system_agent::viz::register_web_plugins(registry, {"resources"});
  srf_engine::App app(nullptr);
  srf_viz::web::VizWeb web(std::move(options), std::move(registry), app.context());
  if (!web.initialize(error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
  return web.run();
}
