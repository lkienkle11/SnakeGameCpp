#include "UI/Icons.hpp"
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/ConvexShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <cmath>

namespace snake::ui {

namespace {

void drawLine(sf::RenderTarget& target, sf::Vector2f a, sf::Vector2f b, float thickness, sf::Color col) {
    sf::Vector2f d = b - a;
    float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 0.001f) return;
    sf::RectangleShape rect({len, thickness});
    rect.setOrigin({0.0f, thickness * 0.5f});
    rect.setPosition(a);
    float angleDeg = std::atan2(d.y, d.x) * 180.0f / 3.14159265f;
    rect.setRotation(sf::degrees(angleDeg));
    rect.setFillColor(col);
    target.draw(rect);
}

} // namespace

void drawIcon(sf::RenderTarget& target,
              IconType icon,
              sf::Vector2f c,
              float s,
              sf::Color col) {
    if (icon == IconType::None || col.a == 0) return;
    const float r = s * 0.42f;
    const float stroke = std::max(1.8f, s * 0.10f);

    switch (icon) {
        case IconType::Play: {
            sf::ConvexShape tri(3);
            tri.setPoint(0, {c.x - r * 0.55f, c.y - r * 0.8f});
            tri.setPoint(1, {c.x + r * 0.9f, c.y});
            tri.setPoint(2, {c.x - r * 0.55f, c.y + r * 0.8f});
            tri.setFillColor(col);
            target.draw(tri);
            break;
        }
        case IconType::Settings: {
            sf::CircleShape ring(r * 0.62f);
            ring.setOrigin({r * 0.62f, r * 0.62f});
            ring.setPosition(c);
            ring.setFillColor(sf::Color::Transparent);
            ring.setOutlineColor(col);
            ring.setOutlineThickness(stroke);
            target.draw(ring);
            for (int i = 0; i < 6; ++i) {
                float ang = i * 3.14159265f / 3.0f;
                sf::Vector2f p1{c.x + std::cos(ang) * r * 0.62f, c.y + std::sin(ang) * r * 0.62f};
                sf::Vector2f p2{c.x + std::cos(ang) * r * 1.0f, c.y + std::sin(ang) * r * 1.0f};
                drawLine(target, p1, p2, stroke * 1.15f, col);
            }
            break;
        }
        case IconType::Info: {
            sf::CircleShape circ(r * 0.9f);
            circ.setOrigin({r * 0.9f, r * 0.9f});
            circ.setPosition(c);
            circ.setFillColor(sf::Color::Transparent);
            circ.setOutlineColor(col);
            circ.setOutlineThickness(stroke);
            target.draw(circ);
            sf::CircleShape dot(stroke * 0.65f);
            dot.setOrigin({stroke * 0.65f, stroke * 0.65f});
            dot.setPosition({c.x, c.y - r * 0.42f});
            dot.setFillColor(col);
            target.draw(dot);
            drawLine(target, {c.x, c.y - r * 0.1f}, {c.x, c.y + r * 0.52f}, stroke, col);
            break;
        }
        case IconType::Back: {
            drawLine(target, {c.x - r * 0.65f, c.y}, {c.x + r * 0.75f, c.y}, stroke, col);
            drawLine(target, {c.x - r * 0.65f, c.y}, {c.x - r * 0.05f, c.y - r * 0.55f}, stroke, col);
            drawLine(target, {c.x - r * 0.65f, c.y}, {c.x - r * 0.05f, c.y + r * 0.55f}, stroke, col);
            break;
        }
        case IconType::Exit: {
            drawLine(target, {c.x - r * 0.8f, c.y - r * 0.8f}, {c.x + r * 0.1f, c.y - r * 0.8f}, stroke, col);
            drawLine(target, {c.x - r * 0.8f, c.y - r * 0.8f}, {c.x - r * 0.8f, c.y + r * 0.8f}, stroke, col);
            drawLine(target, {c.x - r * 0.8f, c.y + r * 0.8f}, {c.x + r * 0.1f, c.y + r * 0.8f}, stroke, col);
            drawLine(target, {c.x - r * 0.15f, c.y}, {c.x + r * 0.85f, c.y}, stroke, col);
            drawLine(target, {c.x + r * 0.45f, c.y - r * 0.42f}, {c.x + r * 0.85f, c.y}, stroke, col);
            drawLine(target, {c.x + r * 0.45f, c.y + r * 0.42f}, {c.x + r * 0.85f, c.y}, stroke, col);
            break;
        }
        case IconType::User: {
            sf::CircleShape head(r * 0.36f);
            head.setOrigin({r * 0.36f, r * 0.36f});
            head.setPosition({c.x, c.y - r * 0.4f});
            head.setFillColor(col);
            target.draw(head);
            sf::RectangleShape body({r * 1.1f, r * 0.65f});
            body.setOrigin({r * 0.55f, 0.0f});
            body.setPosition({c.x, c.y + r * 0.1f});
            body.setFillColor(col);
            target.draw(body);
            break;
        }
        case IconType::Users: {
            for (float ox : {-r * 0.38f, r * 0.38f}) {
                sf::CircleShape h(r * 0.28f);
                h.setOrigin({r * 0.28f, r * 0.28f});
                h.setPosition({c.x + ox, c.y - r * 0.35f});
                h.setFillColor(col);
                target.draw(h);
                sf::RectangleShape b({r * 0.72f, r * 0.52f});
                b.setOrigin({r * 0.36f, 0.0f});
                b.setPosition({c.x + ox, c.y + r * 0.08f});
                b.setFillColor(col);
                target.draw(b);
            }
            break;
        }
        case IconType::Clock: {
            sf::CircleShape circ(r * 0.88f);
            circ.setOrigin({r * 0.88f, r * 0.88f});
            circ.setPosition(c);
            circ.setFillColor(sf::Color::Transparent);
            circ.setOutlineColor(col);
            circ.setOutlineThickness(stroke);
            target.draw(circ);
            drawLine(target, c, {c.x, c.y - r * 0.52f}, stroke, col);
            drawLine(target, c, {c.x + r * 0.42f, c.y + r * 0.15f}, stroke, col);
            break;
        }
        case IconType::Infinity: {
            for (float ox : {-r * 0.42f, r * 0.42f}) {
                sf::CircleShape loop(r * 0.42f);
                loop.setOrigin({r * 0.42f, r * 0.42f});
                loop.setPosition({c.x + ox, c.y});
                loop.setFillColor(sf::Color::Transparent);
                loop.setOutlineColor(col);
                loop.setOutlineThickness(stroke);
                target.draw(loop);
            }
            break;
        }
        case IconType::Star: {
            sf::ConvexShape star(10);
            for (int i = 0; i < 10; ++i) {
                float ang = -3.14159265f * 0.5f + i * 3.14159265f / 5.0f;
                float rad = (i % 2 == 0) ? r * 0.95f : r * 0.42f;
                star.setPoint(i, {c.x + std::cos(ang) * rad, c.y + std::sin(ang) * rad});
            }
            star.setFillColor(col);
            target.draw(star);
            break;
        }
        case IconType::Zap: {
            sf::ConvexShape bolt(6);
            bolt.setPoint(0, {c.x + r * 0.15f, c.y - r * 0.95f});
            bolt.setPoint(1, {c.x - r * 0.55f, c.y + r * 0.08f});
            bolt.setPoint(2, {c.x + r * 0.05f, c.y + r * 0.08f});
            bolt.setPoint(3, {c.x - r * 0.2f, c.y + r * 0.95f});
            bolt.setPoint(4, {c.x + r * 0.55f, c.y - r * 0.1f});
            bolt.setPoint(5, {c.x - r * 0.02f, c.y - r * 0.1f});
            bolt.setFillColor(col);
            target.draw(bolt);
            break;
        }
        case IconType::Grid: {
            float g = r * 0.68f;
            for (int gx : {-1, 1}) {
                for (int gy : {-1, 1}) {
                    sf::RectangleShape cell({g, g});
                    cell.setOrigin({g * 0.5f, g * 0.5f});
                    cell.setPosition({c.x + gx * g * 0.68f, c.y + gy * g * 0.68f});
                    cell.setFillColor(col);
                    target.draw(cell);
                }
            }
            break;
        }
        case IconType::Shield: {
            sf::ConvexShape sh(5);
            sh.setPoint(0, {c.x, c.y - r * 0.9f});
            sh.setPoint(1, {c.x + r * 0.78f, c.y - r * 0.52f});
            sh.setPoint(2, {c.x + r * 0.6f, c.y + r * 0.35f});
            sh.setPoint(3, {c.x, c.y + r * 0.92f});
            sh.setPoint(4, {c.x - r * 0.6f, c.y + r * 0.35f});
            sh.setPointCount(6);
            sh.setPoint(5, {c.x - r * 0.78f, c.y - r * 0.52f});
            sh.setFillColor(sf::Color::Transparent);
            sh.setOutlineColor(col);
            sh.setOutlineThickness(stroke);
            target.draw(sh);
            break;
        }
        case IconType::Volume: {
            sf::ConvexShape spk(6);
            spk.setPoint(0, {c.x - r * 0.8f, c.y - r * 0.32f});
            spk.setPoint(1, {c.x - r * 0.35f, c.y - r * 0.32f});
            spk.setPoint(2, {c.x + r * 0.15f, c.y - r * 0.78f});
            spk.setPoint(3, {c.x + r * 0.15f, c.y + r * 0.78f});
            spk.setPoint(4, {c.x - r * 0.35f, c.y + r * 0.32f});
            spk.setPoint(5, {c.x - r * 0.8f, c.y + r * 0.32f});
            spk.setFillColor(col);
            target.draw(spk);
            drawLine(target, {c.x + r * 0.48f, c.y - r * 0.38f}, {c.x + r * 0.48f, c.y + r * 0.38f}, stroke, col);
            drawLine(target, {c.x + r * 0.82f, c.y - r * 0.62f}, {c.x + r * 0.82f, c.y + r * 0.62f}, stroke, col);
            break;
        }
        case IconType::Keyboard: {
            sf::RectangleShape kb({r * 1.85f, r * 1.15f});
            kb.setOrigin({r * 0.925f, r * 0.575f});
            kb.setPosition(c);
            kb.setFillColor(sf::Color::Transparent);
            kb.setOutlineColor(col);
            kb.setOutlineThickness(stroke);
            target.draw(kb);
            drawLine(target, {c.x - r * 0.45f, c.y + r * 0.25f}, {c.x + r * 0.45f, c.y + r * 0.25f}, stroke, col);
            break;
        }
        case IconType::Trophy: {
            sf::RectangleShape cup({r * 1.1f, r * 0.85f});
            cup.setOrigin({r * 0.55f, r * 0.75f});
            cup.setPosition(c);
            cup.setFillColor(col);
            target.draw(cup);
            drawLine(target, {c.x, c.y + r * 0.1f}, {c.x, c.y + r * 0.75f}, stroke, col);
            drawLine(target, {c.x - r * 0.45f, c.y + r * 0.75f}, {c.x + r * 0.45f, c.y + r * 0.75f}, stroke, col);
            break;
        }
        case IconType::Eye: {
            sf::CircleShape outer(r * 0.75f);
            outer.setOrigin({r * 0.75f, r * 0.75f});
            outer.setPosition(c);
            outer.setScale({1.25f, 0.72f});
            outer.setFillColor(sf::Color::Transparent);
            outer.setOutlineColor(col);
            outer.setOutlineThickness(stroke);
            target.draw(outer);
            sf::CircleShape pupil(r * 0.28f);
            pupil.setOrigin({r * 0.28f, r * 0.28f});
            pupil.setPosition(c);
            pupil.setFillColor(col);
            target.draw(pupil);
            break;
        }
        case IconType::Check: {
            drawLine(target, {c.x - r * 0.68f, c.y + r * 0.05f}, {c.x - r * 0.15f, c.y + r * 0.58f}, stroke * 1.1f, col);
            drawLine(target, {c.x - r * 0.15f, c.y + r * 0.58f}, {c.x + r * 0.78f, c.y - r * 0.52f}, stroke * 1.1f, col);
            break;
        }
        case IconType::Close: {
            drawLine(target, {c.x - r * 0.65f, c.y - r * 0.65f}, {c.x + r * 0.65f, c.y + r * 0.65f}, stroke, col);
            drawLine(target, {c.x + r * 0.65f, c.y - r * 0.65f}, {c.x - r * 0.65f, c.y + r * 0.65f}, stroke, col);
            break;
        }
        case IconType::Palette: {
            sf::CircleShape ring(r * 0.85f);
            ring.setOrigin({r * 0.85f, r * 0.85f});
            ring.setPosition(c);
            ring.setFillColor(sf::Color::Transparent);
            ring.setOutlineColor(col);
            ring.setOutlineThickness(stroke);
            target.draw(ring);
            sf::CircleShape d1(r * 0.2f);
            d1.setOrigin({r * 0.2f, r * 0.2f});
            d1.setPosition({c.x - r * 0.3f, c.y - r * 0.25f});
            d1.setFillColor(col);
            target.draw(d1);
            sf::CircleShape d2(r * 0.2f);
            d2.setOrigin({r * 0.2f, r * 0.2f});
            d2.setPosition({c.x + r * 0.3f, c.y - r * 0.2f});
            d2.setFillColor(col);
            target.draw(d2);
            break;
        }
        case IconType::Pause: {
            float barW = std::max(2.6f, r * 0.42f);
            float barH = r * 1.45f;
            for (float ox : {-r * 0.42f, r * 0.42f}) {
                sf::RectangleShape bar({barW, barH});
                bar.setOrigin({barW * 0.5f, barH * 0.5f});
                bar.setPosition({c.x + ox, c.y});
                bar.setFillColor(col);
                target.draw(bar);
            }
            break;
        }
        case IconType::WarningTriangle: {
            sf::ConvexShape tri(3);
            tri.setPoint(0, {c.x, c.y - r * 0.95f});
            tri.setPoint(1, {c.x + r * 0.95f, c.y + r * 0.82f});
            tri.setPoint(2, {c.x - r * 0.95f, c.y + r * 0.82f});
            tri.setFillColor(col);
            target.draw(tri);
            sf::Color bangCol(15, 23, 42, col.a);
            float stemW = std::max(2.0f, r * 0.22f);
            sf::RectangleShape stem({stemW, r * 0.65f});
            stem.setOrigin({stemW * 0.5f, r * 0.42f});
            stem.setPosition({c.x, c.y + r * 0.02f});
            stem.setFillColor(bangCol);
            target.draw(stem);
            sf::CircleShape dot(stemW * 0.62f);
            dot.setOrigin({stemW * 0.62f, stemW * 0.62f});
            dot.setPosition({c.x, c.y + r * 0.50f});
            dot.setFillColor(bangCol);
            target.draw(dot);
            break;
        }
        case IconType::System: {
            sf::RectangleShape mon({r * 1.65f, r * 1.18f});
            mon.setOrigin({r * 0.825f, r * 0.72f});
            mon.setPosition(c);
            mon.setFillColor(sf::Color::Transparent);
            mon.setOutlineColor(col);
            mon.setOutlineThickness(stroke);
            target.draw(mon);
            drawLine(target, {c.x, c.y + r * 0.46f}, {c.x, c.y + r * 0.84f}, stroke, col);
            drawLine(target, {c.x - r * 0.5f, c.y + r * 0.84f}, {c.x + r * 0.5f, c.y + r * 0.84f}, stroke, col);
            break;
        }
        default:
            break;
    }
}

} // namespace snake::ui
