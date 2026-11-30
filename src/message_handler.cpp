#include "message_handler.h"

#include <nlohmann/json.hpp>
#include <chrono>
#include <iostream>

using json = nlohmann::json;

static void sendControlEvent(ClientChannel& channel, const std::string& event, const std::string& message = "") {
    json payload = {{"event", event}};
    if (!message.empty()) {
        payload["data"] = {{"message", message}};
    }
    channel.sendText(payload.dump());
}

static bool decodeDrawPayload(const json& data, double& x, double& y, double& lineWidth, std::string& color) {
    if (!data.is_object()) {
        return false;
    }
    if (!data.contains("x") || !data["x"].is_number()) return false;
    if (!data.contains("y") || !data["y"].is_number()) return false;
    if (!data.contains("lineWidth") || !data["lineWidth"].is_number()) return false;
    if (!data.contains("color") || !data["color"].is_string()) return false;

    x = data["x"].get<double>();
    y = data["y"].get<double>();
    lineWidth = data["lineWidth"].get<double>();
    color = data["color"].get<std::string>();
    return true;
}

static void handleCapture(ClientChannel& channel, RemotePad& pad) {
    sendControlEvent(channel, "capture_started");
    const uint64_t captureSeq = channel.nextCaptureSeq();
    const auto captureTs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    auto frame = pad.captureScreen();
    if (frame.png.empty()) {
        sendControlEvent(channel, "capture_failed", "Screen capture failed");
        return;
    }
    json ready = {
        {"event", "capture_ready"},
        {"data", {
            {"capture_seq", captureSeq},
            {"capture_ts", captureTs},
            {"sourceWidth", frame.sourceWidth},
            {"sourceHeight", frame.sourceHeight}
        }}
    };
    channel.sendText(ready.dump());
    channel.sendBinary(std::string_view(
        reinterpret_cast<const char*>(frame.png.data()),
        frame.png.size()));
}

void handleClientMessage(ClientChannel& channel, std::string_view message, RemotePad& pad) {
    try {
        auto msg = json::parse(message);
        const std::string event = msg.value("event", "");
        auto data = msg.value("data", json::object());

        if (event == "capture") {
            handleCapture(channel, pad);
        } else if (event == "drawstart") {
            double x = 0.0;
            double y = 0.0;
            double lineWidth = 3.0;
            std::string color;
            if (!decodeDrawPayload(data, x, y, lineWidth, color)) {
                sendControlEvent(channel, "error", "Invalid drawstart payload");
                return;
            }
            pad.activateOverlay();
            pad.drawStart(x, y, lineWidth, color);
        } else if (event == "drawmove") {
            double x = 0.0;
            double y = 0.0;
            double lineWidth = 3.0;
            std::string color;
            if (!decodeDrawPayload(data, x, y, lineWidth, color)) {
                sendControlEvent(channel, "error", "Invalid drawmove payload");
                return;
            }
            pad.drawMove(x, y, lineWidth, color);
        } else if (event == "drawmovebatch") {
            if (!data.contains("points") || !data["points"].is_array()) {
                sendControlEvent(channel, "error", "Invalid drawmovebatch payload");
                return;
            }
            for (const auto& point : data["points"]) {
                double x = 0.0;
                double y = 0.0;
                double lineWidth = 3.0;
                std::string color;
                if (!decodeDrawPayload(point, x, y, lineWidth, color)) {
                    sendControlEvent(channel, "error", "Invalid drawmovebatch point");
                    return;
                }
                pad.drawMove(x, y, lineWidth, color);
            }
        } else if (event == "drawend") {
            pad.drawEnd();
        } else if (event == "drawclear") {
            pad.drawClear();
        } else if (event == "undo") {
            pad.undo();
        } else if (event == "screenshot") {
            pad.takeScreenshot("./screenshots");
            sendControlEvent(channel, "screenshot_saved", "Screenshot saved");
        } else if (event == "end") {
            pad.drawClear();
            pad.deactivateOverlay();
        }
    } catch (const std::exception& e) {
        std::cerr << "WebSocket message error: " << e.what() << std::endl;
        sendControlEvent(channel, "error", "WebSocket message parse error");
    }
}
