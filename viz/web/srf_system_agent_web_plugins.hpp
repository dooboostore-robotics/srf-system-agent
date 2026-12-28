#pragma once

#include <string>
#include <vector>

#include "srf_viz/web/viz_web_plugins.hpp"

namespace srf_system_agent::viz {

// Web viewer panel "resources": /srf_system_agent.js (machine status + web terminal, made from viz/web/front/index.ts). configure() adds this
// repo's artifacts/viz/web, relays the topic system/terminal/out and attaches the gateway RPCs system/command and
// system/terminal/{open,in,resize,close} (passed straight to the system_agent node's services).
class ResourcesWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  ResourcesWebPlugin();
  void configure(srf_viz::web::VizWebHost& host) override;
};

// Adds the plugins named in ids ("resources") — like srf_viz::web::register_web_plugins.
void register_web_plugins(srf_viz::web::VizWebPluginRegistry& registry, const std::vector<std::string>& ids);

}  // namespace srf_system_agent::viz
