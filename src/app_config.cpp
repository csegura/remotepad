#include "app_config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <random>
#include <string>

namespace {

std::string trim(std::string value) {
    const auto start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }

    const auto end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

std::optional<int> parseInt(const std::string& raw) {
    try {
        size_t parsed = 0;
        const int value = std::stoi(raw, &parsed);
        if (parsed != raw.size()) {
            return std::nullopt;
        }
        return value;
    } catch (...) {
        return std::nullopt;
    }
}

bool applyRelayValue(AppConfig& config, const std::string& key, const std::string& value) {
    if (key == "RELAY_URL") {
        config.relayUrl = value;
        while (!config.relayUrl.empty() && config.relayUrl.back() == '/') {
            config.relayUrl.pop_back();
        }
    } else if (key == "RELAY_ROOM") {
        config.relayRoom = value;
    } else if (key == "RELAY_SECRET") {
        config.relaySecret = value;
    } else {
        return false;
    }
    return true;
}

void applyConfigValue(AppConfig& config, const std::string& key, const std::string& value) {
    if (applyRelayValue(config, key, value)) {
        return;
    }

    const auto parsed = parseInt(value);
    if (!parsed) {
        return;
    }

    if (key == "SERVER_PORT") {
        config.port = std::max(1, *parsed);
    }
}

void loadDotEnv(AppConfig& config) {
    std::ifstream env(".env");
    if (!env) {
        return;
    }

    std::string line;
    while (std::getline(env, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') {
            continue;
        }

        auto pos = line.find('=');
        if (pos == std::string::npos) {
            pos = line.find(':');
        }
        if (pos == std::string::npos) {
            continue;
        }

        const std::string key = trim(line.substr(0, pos));
        const std::string value = trim(line.substr(pos + 1));
        applyConfigValue(config, key, value);
    }
}

void loadEnvironment(AppConfig& config) {
    const struct {
        const char* name;
    } vars[] = {
        {"SERVER_PORT"},
        {"RELAY_URL"},
        {"RELAY_ROOM"},
        {"RELAY_SECRET"},
    };

    for (const auto& var : vars) {
        if (const char* raw = std::getenv(var.name)) {
            applyConfigValue(config, var.name, trim(raw));
        }
    }
}

bool validToken(const std::string& value, size_t minLength, size_t maxLength) {
    if (value.size() < minLength || value.size() > maxLength) {
        return false;
    }
    return std::all_of(value.begin(), value.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '-';
    });
}

std::string randomToken() {
    std::random_device rd;
    static constexpr char digits[] = "0123456789abcdef";
    std::string token;
    for (int i = 0; i < 32; ++i) {
        token += digits[rd() & 0xF];
    }
    return token;
}

void exportEnvironment(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

} // namespace

void ensureRelayIdentity(AppConfig& config) {
    if (!config.relayEnabled()) {
        return;
    }
    if (!validToken(config.relayRoom, 16, 64)) {
        config.relayRoom = randomToken();
    }
    if (!validToken(config.relaySecret, 16, 128)) {
        config.relaySecret = randomToken();
    }
    exportEnvironment("RELAY_ROOM", config.relayRoom);
    exportEnvironment("RELAY_SECRET", config.relaySecret);
}

std::string internetRelayUrl(const AppConfig& config) {
    return config.relayUrl.empty() ? std::string(kDefaultRelayUrl) : config.relayUrl;
}

AppConfig loadConfig() {
    AppConfig config;
    loadDotEnv(config);
    loadEnvironment(config);
    return config;
}
