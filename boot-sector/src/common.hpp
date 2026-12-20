#pragma once
// Shared drawing helpers, palette and fonts for BOOT SECTOR.
#include <SFML/Graphics.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ui
{

constexpr float W = 1280.f;
constexpr float H = 720.f;

inline sf::Color rgb(int r, int g, int b, int a = 255)
{
    return sf::Color(static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g),
                     static_cast<std::uint8_t>(b), static_cast<std::uint8_t>(a));
}

inline sf::Color withAlpha(sf::Color c, int a)
{
    c.a = static_cast<std::uint8_t>(std::clamp(a, 0, 255));
    return c;
}

inline sf::Color mix(sf::Color a, sf::Color b, float t)
{
    t = std::clamp(t, 0.f, 1.f);
    auto l = [t](int x, int y) { return static_cast<int>(x + (y - x) * t); };
    return rgb(l(a.r, b.r), l(a.g, b.g), l(a.b, b.b), l(a.a, b.a));
}

namespace pal
{
inline const sf::Color bg = rgb(9, 11, 18);
inline const sf::Color panel = rgb(17, 21, 34);
inline const sf::Color panelHi = rgb(27, 33, 52);
inline const sf::Color border = rgb(52, 62, 92);
inline const sf::Color text = rgb(214, 222, 240);
inline const sf::Color dim = rgb(120, 132, 160);
inline const sf::Color accent = rgb(90, 200, 255);
inline const sf::Color good = rgb(90, 230, 140);
inline const sf::Color bad = rgb(255, 90, 100);
inline const sf::Color warn = rgb(255, 200, 80);
} // namespace pal

struct Fonts
{
    sf::Font mono;
    sf::Font sans;

    bool load()
    {
        const char* monos[] = {"assets/mono.ttf", "C:/Windows/Fonts/consola.ttf",
                               "C:/Windows/Fonts/lucon.ttf", "C:/Windows/Fonts/cour.ttf",
                               "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"};
        const char* sanses[] = {"assets/sans.ttf", "C:/Windows/Fonts/segoeui.ttf",
                                "C:/Windows/Fonts/arial.ttf", "C:/Windows/Fonts/tahoma.ttf",
                                "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
        bool okMono = false, okSans = false;
        for (const char* p : monos)
            if (std::filesystem::exists(p) && (okMono = mono.openFromFile(p))) break;
        for (const char* p : sanses)
            if (std::filesystem::exists(p) && (okSans = sans.openFromFile(p))) break;
        if (okMono && !okSans) okSans = sans.openFromFile("C:/Windows/Fonts/consola.ttf");
        if (okSans && !okMono) okMono = mono.openFromFile("C:/Windows/Fonts/arial.ttf");
        return okMono && okSans;
    }
};

inline void rect(sf::RenderTarget& t, float x, float y, float w, float h, sf::Color fill,
                 sf::Color line = sf::Color::Transparent, float th = 0.f)
{
    sf::RectangleShape r({w, h});
    r.setPosition({x, y});
    r.setFillColor(fill);
    if (th > 0.f)
    {
        r.setOutlineColor(line);
        r.setOutlineThickness(-th);
    }
    t.draw(r);
}

inline void rect(sf::RenderTarget& t, sf::FloatRect r, sf::Color fill,
                 sf::Color line = sf::Color::Transparent, float th = 0.f)
{
    rect(t, r.position.x, r.position.y, r.size.x, r.size.y, fill, line, th);
}

inline void circle(sf::RenderTarget& t, float cx, float cy, float r, sf::Color fill,
                   sf::Color line = sf::Color::Transparent, float th = 0.f,
                   const sf::RenderStates& st = sf::RenderStates::Default)
{
    sf::CircleShape c(r, 40);
    c.setOrigin({r, r});
    c.setPosition({cx, cy});
    c.setFillColor(fill);
    if (th > 0.f)
    {
        c.setOutlineColor(line);
        c.setOutlineThickness(-th);
    }
    t.draw(c, st);
}

inline void line(sf::RenderTarget& t, sf::Vector2f a, sf::Vector2f b, float th, sf::Color c)
{
    sf::Vector2f d = b - a;
    float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 0.001f) return;
    sf::RectangleShape r({len, th});
    r.setOrigin({0.f, th / 2.f});
    r.setPosition(a);
    r.setRotation(sf::radians(std::atan2(d.y, d.x)));
    r.setFillColor(c);
    t.draw(r);
}

constexpr std::uint32_t Bold = sf::Text::Bold;
constexpr std::uint32_t Italic = sf::Text::Italic;
constexpr std::uint32_t Underline = sf::Text::Underlined;

inline void text(sf::RenderTarget& t, const sf::Font& f, const std::string& s, float x, float y,
                 unsigned size, sf::Color c, std::uint32_t style = 0)
{
    if (s.empty()) return;
    sf::Text tx(f, s, size);
    tx.setFillColor(c);
    tx.setStyle(style);
    tx.setPosition({std::floor(x), std::floor(y)});
    t.draw(tx);
}

inline float advance(const sf::Font& f, char32_t c, unsigned size, bool bold = false)
{
    return f.getGlyph(c, size, bold).advance;
}

inline float textWidth(const sf::Font& f, const std::string& s, unsigned size, bool bold = false)
{
    float w = 0.f;
    for (unsigned char c : s) w += advance(f, c, size, bold);
    return w;
}

inline void textCentered(sf::RenderTarget& t, const sf::Font& f, const std::string& s, float cx,
                         float y, unsigned size, sf::Color c, std::uint32_t style = 0)
{
    text(t, f, s, cx - textWidth(f, s, size, (style & Bold) != 0) / 2.f, y, size, c, style);
}

// Word-wraps a paragraph (no embedded newlines) to maxW pixels.
inline std::vector<std::string> wrap(const sf::Font& f, const std::string& s, unsigned size,
                                     float maxW, bool bold = false)
{
    std::vector<std::string> out;
    std::string cur, word;
    auto pushWord = [&]()
    {
        if (word.empty()) return;
        std::string trial = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && textWidth(f, trial, size, bold) > maxW)
        {
            out.push_back(cur);
            cur = word;
        }
        else
            cur = trial;
        word.clear();
    };
    for (char c : s)
    {
        if (c == ' ')
            pushWord();
        else
            word += c;
    }
    pushWord();
    out.push_back(cur);
    return out;
}

struct Button
{
    sf::FloatRect r;
    std::string label;
    sf::Color color = pal::accent;
    bool enabled = true;

    bool hit(sf::Vector2f p) const { return enabled && r.contains(p); }

    void draw(sf::RenderTarget& t, const Fonts& f, sf::Vector2f mouse) const
    {
        bool hover = hit(mouse);
        sf::Color c = enabled ? color : pal::dim;
        rect(t, r, withAlpha(c, hover ? 70 : 28), withAlpha(c, hover ? 255 : 150), 2.f);
        textCentered(t, f.sans, label, r.position.x + r.size.x / 2.f,
                     r.position.y + r.size.y / 2.f - 11.f, 16, enabled ? c : pal::dim, Bold);
    }
};

// Cheap deterministic hash -> [0,1) for flicker / static effects.
inline float hash01(std::uint32_t a)
{
    a ^= a >> 16;
    a *= 0x7feb352dU;
    a ^= a >> 15;
    a *= 0x846ca68bU;
    a ^= a >> 16;
    return static_cast<float>(a & 0xFFFFFF) / static_cast<float>(0x1000000);
}

} // namespace ui
