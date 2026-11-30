#pragma once

#include <string>

constexpr const char* REMOTEPAD_VERSION = "2.0.0-beta";
constexpr const char* REMOTEPAD_URL = "https://github.com/csegura/remotepad";

struct AppConfig {
    int port = 50005;

    // Internet relay (optional): RELAY_URL, RELAY_ROOM and RELAY_SECRET in .env or the environment
    std::string relayUrl;
    std::string relayRoom;
    std::string relaySecret;

    bool relayEnabled() const { return !relayUrl.empty(); }
};

// Relay used for Internet mode when RELAY_URL is not set in .env or the environment.
constexpr const char* kDefaultRelayUrl = "wss://remotepad-relay.romheat.workers.dev";

// Relay URL for Internet mode: RELAY_URL when set, otherwise kDefaultRelayUrl.
std::string internetRelayUrl(const AppConfig& config);

AppConfig loadConfig();

// Creates a random room and secret when the relay is enabled and they are missing or invalid.
// Exports them to the environment so a child process started later gets the same values.
void ensureRelayIdentity(AppConfig& config);
