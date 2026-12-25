#include "Bridge/TestBridge.hpp"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <httplib.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <thread>

namespace snake {

namespace {

void stbWriteCallback(void* context, void* data, int size) {
    auto* buf = static_cast<std::vector<uint8_t>*>(context);
    auto* bytes = static_cast<const uint8_t*>(data);
    buf->insert(buf->end(), bytes, bytes + size);
}

const char* kViewerHtml = R"HTML(<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="UTF-8">
<title>Snake Arena — Live C++ SFML View</title>
<style>
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body {
    background: #060913;
    color: #e2e8f0;
    font-family: "Segoe UI", sans-serif;
    display: flex;
    flex-direction: column;
    align-items: center;
    justify-content: center;
    min-height: 100vh;
  }
  #stage {
    position: relative;
    width: 1120px;
    height: 700px;
    border-radius: 12px;
    overflow: hidden;
    box-shadow: 0 20px 60px rgba(0,0,0,0.7);
  }
  #screen {
    width: 1120px;
    height: 700px;
    display: block;
    cursor: pointer;
    user-select: none;
  }
  #a11y-overlay {
    position: absolute;
    inset: 0;
    pointer-events: none;
  }
  #state-debug {
    position: fixed;
    bottom: 4px;
    right: 6px;
    font-size: 10px;
    opacity: 0.01;
    pointer-events: none;
  }
</style>
</head>
<body>
<div id="stage">
  <canvas id="screen" width="1120" height="700" tabindex="0"></canvas>
  <div id="a11y-overlay"></div>
</div>
<pre id="state-debug" data-screen="unknown">{}</pre>
<script>
const canvas = document.getElementById('screen');
const ctx = canvas.getContext('2d');
const stateEl = document.getElementById('state-debug');
let busy = false;

let logicalW = 1120;
let logicalH = 700;

function syncStageSize(w, h) {
  if (!w || !h) return;
  if (logicalW !== w || logicalH !== h || canvas.width !== w || canvas.height !== h) {
    logicalW = w;
    logicalH = h;
    canvas.width = w;
    canvas.height = h;
    canvas.style.width = w + 'px';
    canvas.style.height = h + 'px';
    const stg = document.getElementById('stage');
    stg.style.width = w + 'px';
    stg.style.height = h + 'px';
  }
}

async function refreshFrame() {
  if (busy) return;
  busy = true;
  try {
    const resp = await fetch('/frame.bmp?t=' + Date.now());
    if (resp.ok) {
      const blob = await resp.blob();
      const bmp = await createImageBitmap(blob);
      ctx.drawImage(bmp, 0, 0, canvas.width, canvas.height);
      bmp.close();
    }
  } catch (e) {}
  busy = false;
}

async function refreshState() {
  try {
    const r = await fetch('/state');
    if (r.ok) {
      const txt = await r.text();
      stateEl.textContent = txt;
      try {
        const obj = JSON.parse(txt);
        stateEl.dataset.screen = obj.screen || '';
        stateEl.dataset.score = String(obj.score ?? 0);
        stateEl.dataset.outcome = obj.outcome || '';
        if (obj.windowW && obj.windowH) {
          syncStageSize(obj.windowW, obj.windowH);
        }
      } catch (_) {}
    }
  } catch (e) {}
}

setInterval(refreshFrame, 33);
setInterval(refreshState, 80);

function sendInput(payload) {
  fetch('/input', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify(payload)
  }).catch(() => {});
}

function relCoords(ev) {
  const rect = canvas.getBoundingClientRect();
  return {
    x: Math.round((ev.clientX - rect.left) * (logicalW / Math.max(1, rect.width))),
    y: Math.round((ev.clientY - rect.top) * (logicalH / Math.max(1, rect.height)))
  };
}

canvas.addEventListener('mousemove', (ev) => {
  const p = relCoords(ev);
  sendInput({type: 'mousemove', x: p.x, y: p.y});
});
canvas.addEventListener('mousedown', (ev) => {
  canvas.focus();
  const p = relCoords(ev);
  sendInput({type: 'mousedown', x: p.x, y: p.y});
});
canvas.addEventListener('mouseup', (ev) => {
  const p = relCoords(ev);
  sendInput({type: 'mouseup', x: p.x, y: p.y});
});
canvas.addEventListener('wheel', (ev) => {
  ev.preventDefault();
  const p = relCoords(ev);
  const delta = ev.deltaY < 0 ? 1.0 : -1.0;
  sendInput({type: 'wheel', x: p.x, y: p.y, delta: delta});
}, {passive: false});

window.addEventListener('keydown', (ev) => {
  if (['ArrowUp','ArrowDown','ArrowLeft','ArrowRight','Space'].includes(ev.code)) {
    ev.preventDefault();
  }
  sendInput({type: 'keydown', key: ev.key, code: ev.code, ctrl: ev.ctrlKey, shift: ev.shiftKey});
  if (ev.key && ev.key.length === 1 && !ev.ctrlKey && !ev.metaKey && !ev.altKey) {
    sendInput({type: 'text', text: ev.key});
  }
});

// Helper for UTF-8 direct text injection (e.g. Vietnamese / Japanese / Korean)
window.sendUtf8Text = function(str) {
  sendInput({type: 'text', text: str});
};
window.resizeGameWindow = function(w, h) {
  syncStageSize(w, h);
  sendInput({type: 'resize', w: w, h: h});
};
</script>
</body>
</html>)HTML";

} // namespace

struct TestBridge::Impl {
    httplib::Server server;
    std::thread serverThread;
    std::atomic<bool> running{false};

    std::mutex frameMtx;
    std::vector<uint8_t> bmpBytes;
    int width = 1120;
    int height = 700;

    std::mutex stateMtx;
    std::string stateJson = "{}";

    std::mutex inputMtx;
    std::vector<BridgeInputEvent> inputQueue;
};

TestBridge::TestBridge() : impl_(new Impl()) {}

TestBridge::~TestBridge() {
    stop();
    delete impl_;
    impl_ = nullptr;
}

bool TestBridge::start(int port, int width, int height) {
    if (impl_->running.load()) return true;
    impl_->width = width;
    impl_->height = height;

    impl_->server.Get("/", [](const httplib::Request&, httplib::Response& res) {
        res.set_content(kViewerHtml, "text/html; charset=utf-8");
    });

    impl_->server.Get("/frame.bmp", [this](const httplib::Request&, httplib::Response& res) {
        std::vector<uint8_t> copy;
        {
            std::lock_guard<std::mutex> lk(impl_->frameMtx);
            copy = impl_->bmpBytes;
        }
        if (copy.empty()) {
            res.status = 503;
            return;
        }
        res.set_content(reinterpret_cast<const char*>(copy.data()), copy.size(), "image/bmp");
    });

    impl_->server.Get("/state", [this](const httplib::Request&, httplib::Response& res) {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        res.set_content(impl_->stateJson, "application/json; charset=utf-8");
    });

    impl_->server.Post("/input", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto j = nlohmann::json::parse(req.body);
            std::string type = j.value("type", "");
            BridgeInputEvent ev;
            if (type == "mousemove") {
                ev.type = BridgeInputEvent::Type::MouseMove;
                ev.x = j.value("x", 0);
                ev.y = j.value("y", 0);
            } else if (type == "mousedown") {
                ev.type = BridgeInputEvent::Type::MouseDown;
                ev.x = j.value("x", 0);
                ev.y = j.value("y", 0);
            } else if (type == "mouseup") {
                ev.type = BridgeInputEvent::Type::MouseUp;
                ev.x = j.value("x", 0);
                ev.y = j.value("y", 0);
            } else if (type == "wheel") {
                ev.type = BridgeInputEvent::Type::MouseWheel;
                ev.x = j.value("x", 0);
                ev.y = j.value("y", 0);
                ev.wheelDelta = j.value("delta", 0.0f);
            } else if (type == "keydown") {
                ev.type = BridgeInputEvent::Type::KeyPress;
                ev.keyName = j.value("code", j.value("key", ""));
                ev.ctrl = j.value("ctrl", false);
                ev.shift = j.value("shift", false);
            } else if (type == "text") {
                ev.type = BridgeInputEvent::Type::TextUtf8;
                ev.textUtf8 = j.value("text", "");
            } else if (type == "resize") {
                ev.type = BridgeInputEvent::Type::Resize;
                ev.x = j.value("w", 1120);
                ev.y = j.value("h", 700);
            }
            {
                std::lock_guard<std::mutex> lk(impl_->inputMtx);
                impl_->inputQueue.push_back(std::move(ev));
            }
            res.set_content("{\"ok\":true}", "application/json");
        } catch (...) {
            res.status = 400;
        }
    });

    if (!impl_->server.bind_to_port("127.0.0.1", port)) {
        return false;
    }

    impl_->running.store(true);
    impl_->serverThread = std::thread([this]() {
        impl_->server.listen_after_bind();
    });
    return true;
}

void TestBridge::stop() {
    if (!impl_->running.load()) return;
    impl_->running.store(false);
    impl_->server.stop();
    if (impl_->serverThread.joinable()) {
        impl_->serverThread.join();
    }
}

bool TestBridge::isRunning() const {
    return impl_->running.load();
}

void TestBridge::publishFrameRGBA(const uint8_t* rgbaPixels, int width, int height) {
    if (!impl_->running.load() || !rgbaPixels) return;
    std::vector<uint8_t> encoded;
    encoded.reserve(width * height * 3 + 128);
    // BMP encoding is instantaneous (<1ms) and lossless, ideal for local Playwright frame streaming!
    stbi_write_bmp_to_func(stbWriteCallback, &encoded, width, height, 4, rgbaPixels);
    std::lock_guard<std::mutex> lk(impl_->frameMtx);
    impl_->bmpBytes.swap(encoded);
}

void TestBridge::publishStateJson(const std::string& jsonStr) {
    std::lock_guard<std::mutex> lk(impl_->stateMtx);
    impl_->stateJson = jsonStr;
}

std::vector<BridgeInputEvent> TestBridge::drainInputs() {
    std::lock_guard<std::mutex> lk(impl_->inputMtx);
    std::vector<BridgeInputEvent> out;
    out.swap(impl_->inputQueue);
    return out;
}

} // namespace snake
