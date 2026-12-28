#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace core {
// Servers that recommend joining with Beta Evolutions instead of the vanilla client.
// Joining one from the server list offers to create a Beta Evolutions instance for it.
//
//TODO: Possibly this list should be presented by the BetaCraft API
struct BetaEvolutionsServer {
    const char *host;
    const char *name;
};

static const BetaEvolutionsServer BETA_EVOLUTIONS_SERVERS[] = {
    {"mc.retromc.org", "RetroMC"},
    {"betamc.org", "BetaMC"},
};

// address is "host" or "host:port". Returns nullptr when the server is not on the list.
inline const BetaEvolutionsServer *findBetaEvolutionsServer(const std::string &address) {
    auto host = address.substr(0, address.find(':'));
    std::transform(host.begin(), host.end(), host.begin(), [](unsigned char ch) { return std::tolower(ch); });

    for (const auto &server : BETA_EVOLUTIONS_SERVERS) {
        if (host == server.host) {
            return &server;
        }
    }
    return nullptr;
}
} // namespace core
