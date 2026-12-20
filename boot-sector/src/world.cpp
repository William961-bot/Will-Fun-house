#include "world.hpp"

#include <cmath>
#include <random>

using namespace ui;

namespace
{

struct Station
{
    sf::FloatRect machine, terminal;
};

const Station kStations[TRACK_COUNT] = {
    {{{80.f, 70.f}, {260.f, 120.f}}, {{180.f, 228.f}, {64.f, 44.f}}},   // C++   generator
    {{{940.f, 70.f}, {260.f, 120.f}}, {{1040.f, 228.f}, {64.f, 44.f}}}, // Java  robot bay
    {{{80.f, 530.f}, {260.f, 120.f}}, {{180.f, 452.f}, {64.f, 44.f}}},  // JS    control panel
    {{{940.f, 530.f}, {260.f, 120.f}}, {{1040.f, 452.f}, {64.f, 44.f}}} // HTML  monitor wall
};
const sf::FloatRect kCore({570.f, 310.f}, {140.f, 100.f});
const sf::FloatRect kDoor({1240.f, 320.f}, {40.f, 80.f});

sf::Vector2f center(sf::FloatRect r) { return {r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f}; }

using Path = std::vector<sf::Vector2f>;
Path wirePath(Track t)
{
    switch (t)
    {
    case CPP: return {{270.f, 190.f}, {270.f, 350.f}, {570.f, 350.f}};
    case JAVA: return {{1170.f, 190.f}, {1170.f, 350.f}, {710.f, 350.f}};
    case JS: return {{310.f, 530.f}, {310.f, 375.f}, {570.f, 375.f}};
    default: return {{1130.f, 530.f}, {1130.f, 375.f}, {710.f, 375.f}};
    }
}

sf::Vector2f pointOn(const Path& p, float s)
{
    float total = 0.f;
    for (size_t i = 1; i < p.size(); ++i) total += std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
    float d = s * total;
    for (size_t i = 1; i < p.size(); ++i)
    {
        float seg = std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
        if (d <= seg) return p[i - 1] + (p[i] - p[i - 1]) * (d / seg);
        d -= seg;
    }
    return p.back();
}

std::uint32_t seedOf(float t, int k) { return static_cast<std::uint32_t>(t) * 2654435761U + static_cast<std::uint32_t>(k) * 40503U; }

} // namespace

World::World(Progress& p) : prog_(p)
{
    solids_ = {{{0.f, 0.f}, {W, 40.f}}, {{0.f, 680.f}, {W, 40.f}}, {{0.f, 0.f}, {40.f, H}}, {{1240.f, 0.f}, {40.f, H}}, kCore};
    for (int i = 0; i < TRACK_COUNT; ++i)
    {
        solids_.push_back(kStations[i].machine);
        solids_.push_back(kStations[i].terminal);
        things_.push_back({Kind::Terminal, static_cast<Track>(i), kStations[i].terminal});
    }
    things_.push_back({Kind::Core, CPP, kCore});
    things_.push_back({Kind::Door, CPP, kDoor});

    std::mt19937 rng(7);
    for (int i = 0; i < 70; ++i)
    {
        float x = static_cast<float>(60 + (rng() % 1150) / 40 * 40);
        float y = static_cast<float>(60 + (rng() % 600) / 40 * 40);
        bool horiz = rng() % 2;
        float len = static_cast<float>(40 + (rng() % 5) * 40);
        traces_.push_back({{x, y}, horiz ? sf::Vector2f{x + len, y} : sf::Vector2f{x, y + len}});
    }
}

bool World::blocked(sf::FloatRect r) const
{
    for (const auto& s : solids_)
        if (s.findIntersection(r)) return true;
    return false;
}

void World::burst(sf::Vector2f p, sf::Color c, int n, float speed)
{
    static std::mt19937 rng(1234);
    std::uniform_real_distribution<float> ang(0.f, 6.2831f), spd(0.3f, 1.f), life(0.6f, 1.4f);
    for (int i = 0; i < n; ++i)
    {
        float a = ang(rng), s = spd(rng) * speed;
        float l = life(rng);
        particles_.push_back({p, {std::cos(a) * s, std::sin(a) * s}, l, l, 2.f + spd(rng) * 4.f, c});
    }
}

void World::toast(const std::string& msg, sf::Color c)
{
    toasts_.push_back({msg, c, 4.5f});
    if (toasts_.size() > 4) toasts_.erase(toasts_.begin());
}

void World::onCompleted(Track t, int index)
{
    flash_[t] = 1.f;
    burst(center(kStations[t].machine), info(t).color, 80, 260.f);
    burst(center(kStations[t].terminal), pal::good, 30, 160.f);
    toast(std::string(info(t).station) + ": repair " + std::to_string(index + 1) + " of " + std::to_string(PER_TRACK) + " complete", info(t).color);
    if (prog_.trackComplete(t)) toast(std::string(coreName(t)) + " RESTORED!", pal::good);
    if (prog_.allComplete() && !prog_.coreRestored) toast("All cores online - use the Boot Console to restore the system!", pal::warn);
}

const World::Interactable* World::nearest() const
{
    const Interactable* best = nullptr;
    float bd = 58.f;
    for (const auto& th : things_)
    {
        float dx = std::max({th.area.position.x - pos_.x, 0.f, pos_.x - (th.area.position.x + th.area.size.x)});
        float dy = std::max({th.area.position.y - pos_.y, 0.f, pos_.y - (th.area.position.y + th.area.size.y)});
        float d = std::hypot(dx, dy);
        if (d < bd)
        {
            bd = d;
            best = &th;
        }
    }
    return best;
}

World::Action World::interact(Track& outTrack)
{
    const Interactable* n = nearest();
    if (!n) return Action::None;
    switch (n->kind)
    {
    case Kind::Terminal:
        outTrack = n->track;
        return Action::Terminal;
    case Kind::Core:
        if (prog_.allComplete() && !prog_.coreRestored)
        {
            prog_.coreRestored = true;
            prog_.save();
            restoreT_ = 0.01f;
            burst(center(kCore), rgb(255, 255, 255), 160, 380.f);
            toast("SYSTEM CORE RESTORED. The Boot Sector is back online!", pal::good);
            toast("The east door unlocks: AREA 2 - THE MEMORY HEAP (coming in a future update)", pal::warn);
            return Action::None;
        }
        return Action::PathSelect;
    case Kind::Door:
        if (prog_.coreRestored)
            toast("AREA 2: THE MEMORY HEAP - not built yet. Advanced courses arrive in a future milestone.", pal::warn);
        else
            toast("The door is sealed by the corrupted core. Repair all four subsystems first.", pal::bad);
        return Action::None;
    }
    return Action::None;
}

void World::update(float dt, bool active)
{
    time_ += dt;
    for (float& f : flash_) f = std::max(0.f, f - dt * 1.2f);
    if (restoreT_ > 0.f) restoreT_ += dt;

    if (active)
    {
        sf::Vector2f d{0.f, 0.f};
        using K = sf::Keyboard::Key;
        if (sf::Keyboard::isKeyPressed(K::A) || sf::Keyboard::isKeyPressed(K::Left)) d.x -= 1.f;
        if (sf::Keyboard::isKeyPressed(K::D) || sf::Keyboard::isKeyPressed(K::Right)) d.x += 1.f;
        if (sf::Keyboard::isKeyPressed(K::W) || sf::Keyboard::isKeyPressed(K::Up)) d.y -= 1.f;
        if (sf::Keyboard::isKeyPressed(K::S) || sf::Keyboard::isKeyPressed(K::Down)) d.y += 1.f;
        float len = std::hypot(d.x, d.y);
        if (len > 0.f)
        {
            d = d / len;
            facing_ = d;
            float speed = 230.f * dt;
            sf::FloatRect r({pos_.x + d.x * speed - 12.f, pos_.y - 12.f}, {24.f, 24.f});
            if (!blocked(r)) pos_.x += d.x * speed;
            r = sf::FloatRect({pos_.x - 12.f, pos_.y + d.y * speed - 12.f}, {24.f, 24.f});
            if (!blocked(r)) pos_.y += d.y * speed;
            dustT_ -= dt;
            if (dustT_ <= 0.f)
            {
                dustT_ = 0.05f;
                particles_.push_back({pos_ - d * 10.f, d * -18.f, 0.4f, 0.4f, 3.f, withAlpha(pal::accent, 160)});
            }
        }
    }

    for (auto& p : particles_)
    {
        p.pos += p.vel * dt;
        p.vel = p.vel * (1.f - 1.6f * dt);
        p.life -= dt;
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(), [](const Particle& p) { return p.life <= 0.f; }), particles_.end());
    for (auto& t : toasts_) t.t -= dt;
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [](const Toast& t) { return t.t <= 0.f; }), toasts_.end());
}

void World::glow(sf::RenderTarget& t, float x, float y, float r, sf::Color c, float strength) const
{
    sf::RenderStates add(sf::BlendAdd);
    for (int i = 0; i < 7; ++i)
    {
        float k = 1.f - static_cast<float>(i) / 7.f;
        circle(t, x, y, r * (0.25f + 0.75f * k), withAlpha(c, std::min(38, static_cast<int>(strength * 16.f))), sf::Color::Transparent, 0.f, add);
    }
}

// ------------------------------------------------------------------ drawing

void World::draw(sf::RenderTarget& t, const Fonts& f)
{
    drawScene(t, f, true);
    drawHud(t, f);
}

void World::drawStationView(sf::RenderTarget& t, const Fonts& f, Track tr, sf::FloatRect target)
{
    sf::Vector2f c = (center(kStations[tr].machine) + center(kStations[tr].terminal)) / 2.f;
    const float zoom = 1.0f;
    sf::View v(sf::FloatRect({c.x - target.size.x / zoom / 2.f, c.y - target.size.y / zoom / 2.f}, {target.size.x / zoom, target.size.y / zoom}));
    sf::Vector2u sz = t.getSize();
    v.setViewport(sf::FloatRect({target.position.x / static_cast<float>(sz.x), target.position.y / static_cast<float>(sz.y)},
                                {target.size.x / static_cast<float>(sz.x), target.size.y / static_cast<float>(sz.y)}));
    t.setView(v);
    drawScene(t, f, false);
    t.setView(t.getDefaultView());
}

void World::drawScene(sf::RenderTarget& t, const Fonts& f, bool full)
{
    float integrity = static_cast<float>(prog_.totalDone()) / (TRACK_COUNT * PER_TRACK);
    rect(t, -400.f, -400.f, W + 800.f, H + 800.f, rgb(12, 15, 26));
    // floor tiles
    for (int x = 40; x < 1240; x += 40)
        rect(t, static_cast<float>(x), 40.f, 1.f, 640.f, rgb(255, 255, 255, 7));
    for (int y = 40; y < 680; y += 40)
        rect(t, 40.f, static_cast<float>(y), 1200.f, 1.f, rgb(255, 255, 255, 7));
    for (auto& tr : traces_) line(t, tr.first, tr.second, 2.f, rgb(24, 32, 56, 200));
    // walls
    rect(t, 0.f, 0.f, W, 40.f, rgb(22, 26, 42), rgb(60, 72, 110), 2.f);
    rect(t, 0.f, 680.f, W, 40.f, rgb(22, 26, 42), rgb(60, 72, 110), 2.f);
    rect(t, 0.f, 0.f, 40.f, H, rgb(22, 26, 42), rgb(60, 72, 110), 2.f);
    rect(t, 1240.f, 0.f, 40.f, H, rgb(22, 26, 42), rgb(60, 72, 110), 2.f);
    // corruption glitches fade as the system heals
    int glitches = static_cast<int>(10.f * (1.f - integrity));
    for (int k = 0; k < glitches; ++k)
    {
        std::uint32_t s = seedOf(time_ * 7.f, k);
        Track tr = static_cast<Track>(k % TRACK_COUNT);
        rect(t, 50.f + hash01(s) * 1100.f, 45.f + hash01(s + 1) * 620.f, 40.f + hash01(s + 2) * 220.f, 2.f + hash01(s + 3) * 4.f, withAlpha(info(tr).color, 70));
    }

    drawWires(t);
    drawGenerator(t, f);
    drawRobotBay(t, f);
    drawPanel(t, f);
    drawMonitorWall(t, f);
    for (int i = 0; i < TRACK_COUNT; ++i) drawTerminalDesk(t, f, static_cast<Track>(i));
    drawCore(t, f);
    drawDoor(t, f);
    if (full) drawPlayer(t);

    for (const auto& p : particles_)
    {
        float a = p.life / p.maxLife;
        rect(t, p.pos.x - p.size / 2.f, p.pos.y - p.size / 2.f, p.size * a + 1.f, p.size * a + 1.f, withAlpha(p.color, static_cast<int>(255 * a)));
    }

    // darkness lifts as systems come back; station glows punch through
    rect(t, -400.f, -400.f, W + 800.f, H + 800.f, rgb(2, 4, 10, static_cast<int>(150.f * (1.f - integrity))));
    for (int i = 0; i < TRACK_COUNT; ++i)
    {
        float frac = static_cast<float>(prog_.doneCount(static_cast<Track>(i))) / PER_TRACK;
        if (frac > 0.f) glow(t, center(kStations[i].machine).x, center(kStations[i].machine).y, 170.f, info(static_cast<Track>(i)).color, frac * 1.4f + flash_[i] * 1.2f);
    }
    if (prog_.coreRestored) glow(t, center(kCore).x, center(kCore).y, 260.f, rgb(255, 255, 255), 0.7f);
}

void World::drawWires(sf::RenderTarget& t)
{
    for (int i = 0; i < TRACK_COUNT; ++i)
    {
        Track tr = static_cast<Track>(i);
        Path p = wirePath(tr);
        int n = prog_.doneCount(tr);
        float frac = static_cast<float>(n) / PER_TRACK;
        for (size_t k = 1; k < p.size(); ++k) line(t, p[k - 1], p[k], 6.f, rgb(30, 36, 58));
        if (n > 0)
        {
            sf::Color c = mix(rgb(40, 50, 80), info(tr).color, 0.35f + 0.65f * frac);
            for (size_t k = 1; k < p.size(); ++k) line(t, p[k - 1], p[k], 3.f, c);
            for (int pk = 0; pk < 3; ++pk)
            {
                float s = std::fmod(time_ * (0.15f + 0.1f * frac) + static_cast<float>(pk) / 3.f, 1.f);
                sf::Vector2f pt = pointOn(p, s);
                circle(t, pt.x, pt.y, 4.5f, info(tr).color, rgb(255, 255, 255), 1.f);
            }
        }
        else
        {
            // dead wire with an occasional spark
            if (hash01(seedOf(time_ * 3.f, i)) > 0.9f)
            {
                sf::Vector2f pt = pointOn(p, hash01(seedOf(time_ * 3.f, i + 9)));
                circle(t, pt.x, pt.y, 3.f, rgb(255, 210, 90));
            }
        }
    }
}

void World::drawTerminalDesk(sf::RenderTarget& t, const Fonts& f, Track tr)
{
    sf::FloatRect r = kStations[tr].terminal;
    sf::Color c = info(tr).color;
    rect(t, r, rgb(24, 28, 46), rgb(70, 84, 128), 2.f);
    bool done = prog_.trackComplete(tr);
    float pulse = 0.55f + 0.45f * std::sin(time_ * 3.f + static_cast<float>(tr));
    rect(t, r.position.x + 6.f, r.position.y + 5.f, r.size.x - 12.f, r.size.y - 16.f, mix(rgb(10, 12, 20), c, done ? 0.5f : 0.3f * pulse + 0.1f));
    std::string tag = tr == CPP ? "C++" : (tr == JAVA ? "JAVA" : (tr == JS ? "JS" : "HTML"));
    textCentered(t, f.mono, tag, r.position.x + r.size.x / 2.f, r.position.y + 7.f, 14, rgb(255, 255, 255), Bold);
    rect(t, r.position.x + 10.f, r.position.y + r.size.y - 8.f, r.size.x - 20.f, 4.f, rgb(60, 70, 100)); // keyboard
    // label
    textCentered(t, f.sans, coreName(tr), r.position.x + r.size.x / 2.f, (tr == CPP || tr == JAVA) ? r.position.y + r.size.y + 4.f : r.position.y - 20.f, 12, withAlpha(c, 230), Bold);
    if (done) circle(t, r.position.x + r.size.x - 8.f, r.position.y + 6.f, 4.f, pal::good);
}

void World::drawGenerator(sf::RenderTarget& t, const Fonts& f)
{
    sf::FloatRect m = kStations[CPP].machine;
    int n = prog_.doneCount(CPP);
    sf::Color c = info(CPP).color;
    rect(t, m, rgb(26, 32, 54), rgb(80, 100, 150), 3.f);
    text(t, f.sans, "GENERATOR", m.position.x + 6.f, m.position.y - 20.f, 13, c, Bold);
    // turbine
    sf::Vector2f tc(m.position.x + 62.f, m.position.y + 60.f);
    circle(t, tc.x, tc.y, 40.f, rgb(14, 17, 30), rgb(90, 110, 160), 3.f);
    float ang = time_ * (0.4f + static_cast<float>(n) * 1.5f) * (n == 0 ? 0.f : 1.f);
    if (n == 0) ang = hash01(seedOf(time_ * 6.f, 3)) * 0.2f;
    for (int b = 0; b < 6; ++b)
    {
        float a = ang + static_cast<float>(b) * 1.0472f;
        line(t, tc, {tc.x + std::cos(a) * 34.f, tc.y + std::sin(a) * 34.f}, 5.f, n ? mix(rgb(90, 100, 130), c, 0.7f) : rgb(70, 74, 92));
    }
    circle(t, tc.x, tc.y, 9.f, n ? c : rgb(60, 64, 80));
    // battery cells
    for (int i = 0; i < 5; ++i)
    {
        float x = m.position.x + 122.f + static_cast<float>(i) * 26.f, y = m.position.y + 24.f;
        rect(t, x, y, 20.f, 76.f, rgb(10, 12, 20), rgb(90, 100, 140), 2.f);
        if (i < n)
        {
            float pulse = 0.75f + 0.25f * std::sin(time_ * 4.f + static_cast<float>(i));
            rect(t, x + 3.f, y + 3.f, 14.f, 70.f, mix(c, rgb(255, 255, 255), 0.25f * pulse + flash_[CPP] * 0.5f));
        }
        else if (hash01(seedOf(time_ * 5.f, i)) > 0.86f)
            rect(t, x + 3.f, y + 55.f, 14.f, 18.f, rgb(255, 80, 60, 170));
    }
    if (n == 0)
        for (int s = 0; s < 3; ++s)
            if (hash01(seedOf(time_ * 8.f, s + 20)) > 0.6f)
                circle(t, tc.x + (hash01(seedOf(time_ * 8.f, s + 30)) - 0.5f) * 80.f, tc.y + (hash01(seedOf(time_ * 8.f, s + 40)) - 0.5f) * 80.f, 2.5f, rgb(255, 220, 90));
    if (flash_[CPP] > 0.f) rect(t, m, rgb(255, 255, 255, static_cast<int>(flash_[CPP] * 130)));
}

void World::drawRobotBay(sf::RenderTarget& t, const Fonts& f)
{
    sf::FloatRect m = kStations[JAVA].machine;
    int n = prog_.doneCount(JAVA);
    sf::Color c = info(JAVA).color;
    rect(t, m, rgb(30, 28, 40), rgb(140, 100, 70), 3.f);
    text(t, f.sans, "SECURITY BAY", m.position.x + 6.f, m.position.y - 20.f, 13, c, Bold);
    for (int i = 0; i < 13; ++i) // hazard stripes
        rect(t, m.position.x + 6.f + static_cast<float>(i) * 20.f, m.position.y + m.size.y - 12.f, 10.f, 6.f, rgb(220, 170, 40));

    float cx = m.position.x + m.size.x / 2.f + (n >= 4 ? std::sin(time_ * 0.8f) * 85.f : 0.f);
    float by = m.position.y + m.size.y - 16.f;
    sf::Color grey = rgb(72, 72, 86);
    sf::Color body = n >= 1 ? c : grey;
    // treads
    rect(t, cx - 24.f, by - 10.f, 48.f, 10.f, n >= 4 ? rgb(90, 60, 30) : rgb(50, 50, 60), rgb(20, 20, 24), 2.f);
    // arms
    if (n >= 3)
    {
        float sw = std::sin(time_ * 3.f) * 6.f;
        rect(t, cx - 30.f, by - 44.f + sw, 9.f, 26.f, mix(c, rgb(0, 0, 0), 0.2f));
        rect(t, cx + 21.f, by - 44.f - sw, 9.f, 26.f, mix(c, rgb(0, 0, 0), 0.2f));
    }
    else if (n >= 1)
    {
        rect(t, cx - 26.f, by - 30.f, 7.f, 14.f, grey);
        rect(t, cx + 19.f, by - 30.f, 7.f, 14.f, grey);
    }
    rect(t, cx - 20.f, by - 48.f, 40.f, 38.f, body, rgb(20, 20, 24), 2.f);
    rect(t, cx - 15.f, by - 74.f, 30.f, 24.f, n >= 1 ? mix(c, rgb(255, 255, 255), 0.15f) : grey, rgb(20, 20, 24), 2.f);
    // eyes follow the player once the optics are repaired
    float look = n >= 2 ? std::clamp((pos_.x - cx) / 200.f, -1.f, 1.f) * 2.f : 0.f;
    if (n >= 2)
    {
        rect(t, cx - 10.f + look, by - 68.f, 7.f, 8.f, rgb(120, 240, 255));
        rect(t, cx + 3.f + look, by - 68.f, 7.f, 8.f, rgb(120, 240, 255));
    }
    else
    {
        line(t, {cx - 10.f, by - 68.f}, {cx - 4.f, by - 61.f}, 2.f, rgb(200, 60, 60));
        line(t, {cx - 4.f, by - 68.f}, {cx - 10.f, by - 61.f}, 2.f, rgb(200, 60, 60));
        line(t, {cx + 3.f, by - 68.f}, {cx + 9.f, by - 61.f}, 2.f, rgb(200, 60, 60));
        line(t, {cx + 9.f, by - 68.f}, {cx + 3.f, by - 61.f}, 2.f, rgb(200, 60, 60));
    }
    line(t, {cx, by - 74.f}, {cx, by - 84.f}, 2.f, rgb(150, 150, 165));
    circle(t, cx, by - 86.f, 3.5f, n >= 5 ? (std::fmod(time_, 1.f) < 0.5f ? pal::good : rgb(30, 80, 50)) : rgb(90, 30, 30));
    if (n >= 4)
        circle(t, cx, by - 42.f, 52.f + std::sin(time_ * 3.f) * 2.f, sf::Color::Transparent, withAlpha(rgb(120, 240, 255), 90), 2.f);
    if (n == 0)
        for (int s = 0; s < 2; ++s)
            if (hash01(seedOf(time_ * 8.f, s + 50)) > 0.5f)
                circle(t, cx + (hash01(seedOf(time_ * 8.f, s + 60)) - 0.5f) * 50.f, by - 40.f + (hash01(seedOf(time_ * 8.f, s + 70)) - 0.5f) * 50.f, 2.5f, rgb(255, 220, 90));
    if (n == 5) text(t, f.mono, "SENTRY ONLINE", m.position.x + m.size.x - textWidth(f.mono, "SENTRY ONLINE", 13, true) - 4.f, m.position.y - 19.f, 13, pal::good, Bold);
    // pulsing status ring under robot
    for (int i = 0; i < 5; ++i) circle(t, m.position.x + 20.f + static_cast<float>(i) * 14.f, m.position.y + 12.f, 4.f, i < n ? c : rgb(50, 46, 60));
    if (flash_[JAVA] > 0.f) rect(t, m, rgb(255, 255, 255, static_cast<int>(flash_[JAVA] * 130)));
}

void World::drawPanel(sf::RenderTarget& t, const Fonts& f)
{
    sf::FloatRect m = kStations[JS].machine;
    int n = prog_.doneCount(JS);
    sf::Color c = info(JS).color;
    rect(t, m, rgb(30, 30, 40), rgb(140, 130, 70), 3.f);
    text(t, f.sans, "CONTROL PANEL", m.position.x + 6.f, m.position.y - 20.f, 13, c, Bold);
    for (int i = 0; i < 5; ++i)
    {
        float x = m.position.x + 22.f + static_cast<float>(i) * 46.f;
        bool on = i < n;
        // LED
        sf::Color led = on ? c : rgb(50, 50, 40);
        if (!on && hash01(seedOf(time_ * 6.f, i + 100)) > 0.93f) led = rgb(255, 100, 60);
        circle(t, x + 16.f, m.position.y + 22.f, 7.f, led, rgb(10, 10, 14), 2.f);
        // switch slot + lever
        rect(t, x, m.position.y + 38.f, 32.f, 66.f, rgb(14, 14, 22), rgb(90, 90, 120), 2.f);
        float ly = on ? m.position.y + 42.f : m.position.y + 74.f;
        if (on) ly -= flash_[JS] * 0.f;
        rect(t, x + 8.f, ly, 16.f, 26.f, on ? c : rgb(120, 110, 90), rgb(10, 10, 14), 2.f);
        text(t, f.mono, std::string(1, static_cast<char>('A' + i)), x + 11.f, m.position.y + 104.f - 2.f, 11, pal::dim);
    }
    // tiny power meter
    rect(t, m.position.x + 240.f - 10.f, m.position.y + 38.f, 12.f, 66.f, rgb(10, 10, 14), rgb(90, 90, 120), 2.f);
    rect(t, m.position.x + 230.f + 2.f, m.position.y + 40.f + 62.f * (1.f - static_cast<float>(n) / 5.f), 8.f, 62.f * static_cast<float>(n) / 5.f, c);
    if (flash_[JS] > 0.f) rect(t, m, rgb(255, 255, 255, static_cast<int>(flash_[JS] * 130)));
}

void World::drawMonitorWall(sf::RenderTarget& t, const Fonts& f)
{
    sf::FloatRect m = kStations[HTML].machine;
    int n = prog_.doneCount(HTML);
    sf::Color c = info(HTML).color;
    rect(t, m, rgb(30, 24, 34), rgb(150, 80, 120), 3.f);
    text(t, f.sans, "SYSTEM INTERFACE", m.position.x + 6.f, m.position.y - 20.f, 13, c, Bold);
    sf::FloatRect s({m.position.x + 8.f, m.position.y + 8.f}, {m.size.x - 16.f, m.size.y - 16.f});
    if (n == 0)
    {
        rect(t, s, rgb(20, 20, 26));
        for (int i = 0; i < 40; ++i)
        {
            std::uint32_t k = seedOf(time_ * 12.f, i);
            int g = 60 + static_cast<int>(hash01(k) * 120.f);
            rect(t, s.position.x + hash01(k + 1) * (s.size.x - 12.f), s.position.y + hash01(k + 2) * (s.size.y - 6.f), 6.f + hash01(k + 3) * 24.f, 3.f, rgb(g, g, g + 20));
        }
        textCentered(t, f.mono, "404 NO SIGNAL", s.position.x + s.size.x / 2.f, s.position.y + s.size.y / 2.f - 8.f, 14, rgb(255, 90, 100), Bold);
    }
    else
    {
        rect(t, s, rgb(245, 246, 250));
        rect(t, s.position.x, s.position.y, s.size.x, 12.f, rgb(60, 66, 90)); // tab bar (skeleton)
        rect(t, s.position.x + 6.f, s.position.y + 2.f, 60.f, 10.f, rgb(230, 232, 240));
        float y = s.position.y + 18.f;
        if (n >= 5) // semantic header + nav
        {
            rect(t, s.position.x + 4.f, y, s.size.x - 8.f, 16.f, rgb(255, 255, 255), rgb(110, 130, 210), 1.f);
            for (int i = 0; i < 3; ++i) rect(t, s.position.x + s.size.x - 60.f + static_cast<float>(i) * 18.f, y + 5.f, 12.f, 3.f, rgb(30, 90, 220));
            y += 20.f;
        }
        if (n >= 2)
        {
            rect(t, s.position.x + 8.f, y, 110.f, 9.f, rgb(30, 32, 44));
            rect(t, s.position.x + 8.f, y + 13.f, 70.f, 5.f, rgb(150, 154, 170));
            rect(t, s.position.x + 8.f, y + 21.f, 130.f, 3.f, rgb(190, 194, 205));
            y += 30.f;
        }
        if (n >= 3)
        {
            for (int i = 0; i < 3; ++i)
            {
                circle(t, s.position.x + 12.f, y + 3.f + static_cast<float>(i) * 9.f, 2.f, rgb(30, 32, 44));
                rect(t, s.position.x + 20.f, y + static_cast<float>(i) * 9.f + 1.f, 42.f + static_cast<float>(i) * 8.f, 4.f, rgb(30, 90, 220));
            }
            rect(t, s.position.x + s.size.x - 62.f, y - 2.f, 52.f, 32.f, rgb(200, 206, 226), rgb(140, 150, 175), 1.f);
            y += 32.f;
        }
        if (n >= 5)
        {
            bool blink = std::fmod(time_, 1.2f) < 0.8f;
            rect(t, s.position.x + 8.f, s.position.y + s.size.y - 22.f, 54.f, 12.f, blink ? rgb(60, 200, 130) : rgb(40, 150, 100), rgb(20, 120, 70), 1.f);
        }
        else if (n >= 4)
            rect(t, s.position.x + 8.f, s.position.y + s.size.y - 22.f, 54.f, 12.f, rgb(232, 234, 240), rgb(110, 115, 130), 1.f);
        // remaining corruption on the unrepaired part of the screen
        if (n < 4)
            for (int i = 0; i < (4 - n) * 5; ++i)
            {
                std::uint32_t k = seedOf(time_ * 9.f, i + 300);
                rect(t, s.position.x + hash01(k) * (s.size.x - 30.f), s.position.y + 14.f + hash01(k + 1) * (s.size.y - 20.f), 8.f + hash01(k + 2) * 30.f, 2.f + hash01(k + 3) * 4.f, withAlpha(c, 150));
            }
    }
    if (flash_[HTML] > 0.f) rect(t, m, rgb(255, 255, 255, static_cast<int>(flash_[HTML] * 130)));
}

void World::drawCore(sf::RenderTarget& t, const Fonts& f)
{
    sf::Vector2f c = center(kCore);
    bool all = prog_.allComplete();
    rect(t, kCore, rgb(22, 26, 46), all ? rgb(240, 240, 255) : rgb(90, 100, 150), 3.f);
    // one socket per subsystem
    for (int i = 0; i < TRACK_COUNT; ++i)
    {
        Track tr = static_cast<Track>(i);
        float sx = kCore.position.x + ((i % 2) ? kCore.size.x - 22.f : 22.f);
        float sy = kCore.position.y + ((i / 2) ? kCore.size.y - 20.f : 20.f);
        bool on = prog_.trackComplete(tr);
        circle(t, sx, sy, 9.f, on ? info(tr).color : rgb(30, 34, 52), on ? rgb(255, 255, 255) : rgb(90, 100, 140), 2.f);
    }
    float pulse = 0.5f + 0.5f * std::sin(time_ * (all ? 4.f : 1.5f));
    sf::Color orb = all ? mix(rgb(200, 220, 255), rgb(255, 255, 255), pulse) : mix(rgb(40, 46, 70), rgb(120, 140, 200), static_cast<float>(prog_.totalDone()) / 20.f);
    circle(t, c.x, c.y, 24.f + (all ? pulse * 3.f : 0.f), orb, rgb(255, 255, 255, all ? 255 : 90), 2.f);
    textCentered(t, f.mono, "CORE", c.x, c.y - 9.f, 14, all ? rgb(20, 24, 40) : pal::dim, Bold);
    textCentered(t, f.sans, "BOOT CONSOLE", c.x, kCore.position.y + kCore.size.y + 6.f, 13, all && !prog_.coreRestored ? pal::warn : pal::accent, Bold);
    if (restoreT_ > 0.f)
        for (int i = 0; i < 4; ++i)
        {
            float r = std::fmod(restoreT_ * 220.f + static_cast<float>(i) * 90.f, 360.f);
            circle(t, c.x, c.y, r, sf::Color::Transparent, rgb(255, 255, 255, static_cast<int>(200.f * (1.f - r / 360.f))), 3.f);
        }
}

void World::drawDoor(sf::RenderTarget& t, const Fonts& f)
{
    bool open = prog_.coreRestored;
    rect(t, kDoor, open ? rgb(20, 70, 50) : rgb(70, 24, 30), open ? pal::good : pal::bad, 3.f);
    for (int i = 0; i < 4; ++i)
        line(t, {kDoor.position.x + 6.f, kDoor.position.y + 8.f + static_cast<float>(i) * 20.f}, {kDoor.position.x + 34.f, kDoor.position.y + 28.f + static_cast<float>(i) * 20.f - 20.f}, 2.f, open ? rgb(60, 200, 130, 120) : rgb(255, 90, 100, 90));
    text(t, f.sans, open ? "AREA 2 >>" : "SEALED", 1240.f - 78.f, kDoor.position.y + 30.f, 14, open ? pal::good : pal::bad, Bold);
}

void World::drawPlayer(sf::RenderTarget& t)
{
    glow(t, pos_.x, pos_.y, 46.f, pal::accent, 0.9f);
    rect(t, pos_.x - 12.f, pos_.y - 12.f, 24.f, 24.f, rgb(24, 46, 74), pal::accent, 2.f);
    rect(t, pos_.x - 8.f, pos_.y - 8.f, 16.f, 12.f, rgb(10, 20, 34));
    sf::Vector2f look = facing_ * 2.f;
    rect(t, pos_.x - 6.f + look.x, pos_.y - 6.f + look.y, 4.f, 4.f, pal::good);
    rect(t, pos_.x + 2.f + look.x, pos_.y - 6.f + look.y, 4.f, 4.f, pal::good);
    rect(t, pos_.x - 6.f, pos_.y + 6.f, 12.f, 3.f, withAlpha(pal::accent, 160));
}

void World::drawHud(sf::RenderTarget& t, const Fonts& f)
{
    rect(t, 0.f, 0.f, W, 34.f, rgb(8, 10, 18, 235));
    rect(t, 0.f, 33.f, W, 2.f, rgb(60, 72, 110));
    text(t, f.mono, "THE BOOT SECTOR", 16.f, 6.f, 20, pal::accent, Bold);

    float integrity = static_cast<float>(prog_.totalDone()) / (TRACK_COUNT * PER_TRACK);
    text(t, f.sans, "SYSTEM INTEGRITY", 380.f, 8.f, 14, pal::dim, Bold);
    rect(t, 520.f, 9.f, 300.f, 16.f, rgb(10, 12, 20), pal::border, 2.f);
    rect(t, 522.f, 11.f, 296.f * integrity, 12.f, mix(pal::bad, pal::good, integrity));
    text(t, f.mono, std::to_string(static_cast<int>(integrity * 100.f + 0.5f)) + "%", 832.f, 7.f, 16, pal::text, Bold);
    for (int i = 0; i < TRACK_COUNT; ++i)
    {
        Track tr = static_cast<Track>(i);
        float x = 900.f + static_cast<float>(i) * 44.f;
        sf::Color c = info(tr).color;
        rect(t, x, 8.f, 38.f, 18.f, withAlpha(c, prog_.trackComplete(tr) ? 140 : 30), c, 2.f);
        std::string s = std::to_string(prog_.doneCount(tr));
        textCentered(t, f.mono, s, x + 19.f, 8.f, 14, rgb(255, 255, 255), Bold);
    }
    std::string right = "LV " + std::to_string(prog_.level()) + "  " + std::to_string(prog_.totalXp()) + " XP";
    text(t, f.mono, right, W - 16.f - textWidth(f.mono, right, 16), 8.f, 16, pal::warn, Bold);

    // interaction prompt
    if (const Interactable* n = nearest())
    {
        std::string s;
        switch (n->kind)
        {
        case Kind::Terminal:
            s = std::string("[E] Use ") + coreName(n->track) + " terminal   (" + std::to_string(prog_.doneCount(n->track)) + "/5 repaired)";
            break;
        case Kind::Core:
            s = (prog_.allComplete() && !prog_.coreRestored) ? "[E] RESTORE THE SYSTEM CORE" : "[E] Boot Console - choose a learning path";
            break;
        case Kind::Door: s = prog_.coreRestored ? "[E] Open door to AREA 2" : "[E] Inspect sealed door"; break;
        }
        float w = textWidth(f.sans, s, 18, true) + 40.f;
        rect(t, W / 2.f - w / 2.f, 634.f, w, 36.f, rgb(8, 12, 22, 230), pal::accent, 2.f);
        textCentered(t, f.sans, s, W / 2.f, 640.f, 18, pal::text, Bold);
    }
    else
        textCentered(t, f.sans, "WASD / Arrows: move     E: interact     Esc: main menu", W / 2.f, 690.f, 14, pal::dim);

    float ty = 44.f;
    for (const auto& ts : toasts_)
    {
        float w = textWidth(f.sans, ts.msg, 16, true) + 32.f;
        int a = static_cast<int>(std::clamp(ts.t * 2.f, 0.f, 1.f) * 255.f);
        rect(t, W / 2.f - w / 2.f, ty, w, 30.f, rgb(8, 12, 22, a * 9 / 10), withAlpha(ts.color, a), 2.f);
        textCentered(t, f.sans, ts.msg, W / 2.f, ty + 4.f, 16, withAlpha(ts.color, a), Bold);
        ty += 36.f;
    }
}
