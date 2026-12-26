#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <algorithm>

namespace snake::ui {

enum class DeviceClass {
    Mobile,
    Tablet,
    Desktop
};

struct UiViewportMetrics {
    float windowW = 1120.0f;
    float windowH = 700.0f;
    float viewW = 1120.0f;
    float viewH = 700.0f;
    DeviceClass device = DeviceClass::Desktop;

    bool isMobile() const { return device == DeviceClass::Mobile; }
    bool isTablet() const { return device == DeviceClass::Tablet; }
    bool isDesktop() const { return device == DeviceClass::Desktop; }
    bool isCompactHeight() const { return viewH < 640.0f; }

    float outerMargin() const {
        if (isMobile()) return 14.0f;
        if (isTablet()) return 22.0f;
        return 28.0f;
    }

    float logoTop() const {
        if (isMobile()) return 14.0f;
        if (isTablet()) return 18.0f;
        return 22.0f;
    }

    float logoScale() const {
        if (isMobile()) return (viewW < 410.0f) ? 0.74f : 0.84f;
        if (isTablet()) return 0.92f;
        return 1.0f;
    }

    float logoReservedBottom() const {
        return logoTop() + 74.0f * logoScale() + (isMobile() ? 10.0f : 18.0f);
    }
};

inline DeviceClass classifyDeviceWidth(float logicalWidth) {
    if (logicalWidth < 600.0f) return DeviceClass::Mobile;
    if (logicalWidth < 960.0f) return DeviceClass::Tablet;
    return DeviceClass::Desktop;
}

inline UiViewportMetrics computeUiMetrics(float winW, float winH) {
    float w = std::max(320.0f, winW);
    float h = std::max(420.0f, winH);

    UiViewportMetrics m;
    m.windowW = w;
    m.windowH = h;

    // On short landscape windows (e.g. 800x520 or tiny heights), gently expand virtual height
    // to ~640 while preserving the exact window aspect ratio so vertical forms never clip offscreen.
    const float minPreferredH = (w < 600.0f) ? 600.0f : 640.0f;
    if (h < minPreferredH) {
        float scale = std::clamp(h / minPreferredH, 0.55f, 1.0f);
        m.viewW = w / scale;
        m.viewH = minPreferredH;
    } else {
        m.viewW = w;
        m.viewH = h;
    }

    m.device = classifyDeviceWidth(m.viewW);
    return m;
}

inline sf::FloatRect responsivePanelRect(const UiViewportMetrics& m,
                                         float maxDesktopW,
                                         float panelH,
                                         float desktopTopY,
                                         bool hasLogoAbove = true) {
    float margin = m.outerMargin();
    float availW = std::max(260.0f, m.viewW - margin * 2.0f);
    float w = std::min(maxDesktopW, availW);

    float minTop = hasLogoAbove ? m.logoReservedBottom() : margin;
    float maxH = std::max(180.0f, m.viewH - minTop - margin);
    float h = std::min(panelH, maxH);

    float top = desktopTopY;
    if (m.isMobile() || m.isTablet() || m.viewH != 700.0f) {
        float centeredTop = minTop + std::max(0.0f, (m.viewH - minTop - margin - h) * 0.35f);
        // Preserve exact desktop topY on default 1120x700 while adapting smoothly elsewhere
        top = (m.viewW == 1120.0f && m.viewH == 700.0f) ? desktopTopY : std::max(minTop, centeredTop);
    }
    if (top + h > m.viewH - margin) {
        top = std::max(minTop, m.viewH - margin - h);
    }
    return {{(m.viewW - w) * 0.5f, top}, {w, h}};
}

inline sf::FloatRect responsiveModalRect(const UiViewportMetrics& m,
                                         float maxDesktopW,
                                         float targetH) {
    float margin = m.isMobile() ? 12.0f : 24.0f;
    float w = std::min(maxDesktopW, std::max(280.0f, m.viewW - margin * 2.0f));
    float h = std::min(targetH, std::max(200.0f, m.viewH - margin * 2.0f));
    return {{(m.viewW - w) * 0.5f, (m.viewH - h) * 0.5f}, {w, h}};
}

} // namespace snake::ui
