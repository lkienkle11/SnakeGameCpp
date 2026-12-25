#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace snake {

struct BridgeInputEvent {
    enum class Type { MouseMove, MouseDown, MouseUp, MouseWheel, KeyPress, TextUtf8, Resize };
    Type type = Type::MouseMove;
    int x = 0;
    int y = 0;
    float wheelDelta = 0.0f;
    bool ctrl = false;
    bool shift = false;
    std::string keyName;
    std::string textUtf8;
};

// Optional local HTTP + HTML5 Canvas bridge when `--test-bridge <port>` is passed.
// Allows Playwright to view live SFML-rendered frames, send real clicks/keys/UTF-8 text,
// inspect live game telemetry, and capture real video/frames of the C++ application.
class TestBridge {
public:
    TestBridge();
    ~TestBridge();

    bool start(int port, int width, int height);
    void stop();
    bool isRunning() const;

    // Called from main SFML loop to update frame & telemetry JSON
    void publishFrameRGBA(const uint8_t* rgbaPixels, int width, int height);
    void publishStateJson(const std::string& jsonStr);

    // Drains queued input events from browser into main SFML loop
    std::vector<BridgeInputEvent> drainInputs();

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace snake
