#include "vco/runtime/zone_routes.hpp"
#include "vco/services/services.hpp"
#include <csignal>
int main(int argc, char **argv) {
    try {
        std::string role, zone_id, config_path = "config/server.json";
        bool health = false, metrics = false;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--health")
                health = true;
            else if (arg == "--metrics")
                metrics = true;
            else if (arg == "--role" && i + 1 < argc)
                role = argv[++i];
            else if (arg == "--config" && i + 1 < argc)
                config_path = argv[++i];
            else if (arg == "--zone" && i + 1 < argc)
                zone_id = argv[++i];
            else
                throw std::invalid_argument("Usage: vco-service --role gateway|auth|zone|social|storage "
                                            "[--config path] [--zone id] [--health|--metrics]");
        }
        auto config = vco::read_json(config_path);
        if (auto variant = std::getenv("VCO_CLIENT_PROTOCOL"))
            config["ClientProtocol"] = variant;
        if (!zone_id.empty() && role != "zone")
            throw std::invalid_argument("--zone only selects a world-zone process");
        if (role == "zone") {
            if (zone_id.empty())
                if (auto value = std::getenv("VCO_ZONE_ID"))
                    zone_id = value;
            if (!zone_id.empty())
                config["ZoneId"] = zone_id;
        }
        if (auto port = std::getenv("VCO_GAME_PORT")) {
            auto value = std::stoi(port);
            if (value < 1 || value > 65535)
                throw std::invalid_argument("VCO_GAME_PORT outside TCP port range");
            config["GamePort"] = value;
        }
        if (auto address = std::getenv("VCO_PUBLIC_ADDRESS"))
            config["PublicAddress"] = address;
        asio::io_context io;
        if (metrics) {
            if ((role != "zone" && role != "storage") || health)
                throw std::invalid_argument("--metrics inspects a running world zone or storage service");
            auto client = std::make_shared<vco::runtime::RpcClient>(io);
            client->connect("127.0.0.1", role == "zone"
                                             ? vco::runtime::ZoneRoutes(config).current().port
                                             : config.at("Endpoints").at("storage")[1].get<unsigned short>());
            bool ok = false;
            client->request({{"op", "metrics"}, {"session", ""}}, [&](vco::Json result) {
                ok = result.value("ok", false);
                std::cout << result.dump() << std::endl;
                io.stop();
            });
            io.run();
            return ok ? 0 : 1;
        }
        if (health) {
            vco::runtime::Tcp::socket socket(io);
            unsigned short port = role == "gateway" ? 7300
                                  : role == "zone"  ? vco::runtime::ZoneRoutes(config).current().port
                                                   : config.at("Endpoints").at(role)[1].get<unsigned short>();
            socket.connect({asio::ip::make_address("127.0.0.1"), port});
            return 0;
        }
        vco::services::ServiceLifetime service;
        if (role == "gateway")
            service = vco::services::gateway(io, config);
        else if (role == "auth")
            service = vco::services::auth(io, config);
        else if (role == "zone")
            service = vco::services::zone(io, config);
        else if (role == "social")
            service = vco::services::social(io, config);
        else if (role == "storage")
            service = vco::services::storage(io, config);
        else
            throw std::invalid_argument("Unknown role");
        asio::signal_set signals(io, SIGINT, SIGTERM);
        signals.async_wait([&](auto, int) {
            vco::log(role, "draining before shutdown");
            service->shutdown([&] { io.stop(); });
        });
        vco::log(role, "ready");
        io.run();
        return 0;
    } catch (const std::exception &e) {
        vco::log("fatal", e.what());
        return 1;
    }
}
