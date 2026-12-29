#include "srf_system_agent_web_plugins.hpp"

#include <exception>
#include <memory>
#include <string>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_engine/qos.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_system_agent/nodes/system_agent_node.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/web/web_rpc.hpp"

namespace srf_system_agent::viz {

ResourcesWebPlugin::ResourcesWebPlugin() : VizWebPlugin({"resources", srf_viz::i18n::english("srf-system-agent.common.resources"), "/srf_system_agent.js"}) {}

void ResourcesWebPlugin::configure(srf_viz::web::VizWebHost& host) {
  host.add_www(SRF_SYSTEM_AGENT_VIZ_WEB_WWW);
  // web terminal output (batched every 40 ms — deep queue so nothing is dropped). From every App: a shell stays open while another App is chosen
  host.add_topic({"system/terminal/out", srf_engine::net::Kind::String, srf_engine::QoS{100}, true});
  srf_engine::Context& context = host.context();
  // machine commands (system_agent): one-shot command and web terminal. Passed through as is (moved from srf-viz's core RPCs)
  for (const char* service : {"system/command", "system/terminal/open", "system/terminal/in", "system/terminal/resize", "system/terminal/close"}) {
    host.rpc().add(service, [&context, service](const srf_engine::Json& params, const srf_viz::web::WebRpc::Notify&) {
      try {
        const auto response = context.services().call<srf_engine::msgs::String, srf_engine::msgs::String>(service, srf_engine::msgs::String{params.dump()});
        return srf_engine::Json::parse(response.data).value_or(srf_engine::Json(response.data));
      } catch (const std::exception& error) {
        srf_engine::Json result = srf_engine::Json::object();
        result["ok"] = false;
        result["error"] = srf_viz::i18n::text("srf-system-agent.common.not_there", service, error.what(), srf_viz::tr(SHELL_NEEDS_CLIENTS));
        return result;
      }
    });
  }
}

void register_web_plugins(srf_viz::web::VizWebPluginRegistry& registry, const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    if (id == "resources") registry.add(id, [] { return std::make_unique<ResourcesWebPlugin>(); });
  }
}

}  // namespace srf_system_agent::viz
