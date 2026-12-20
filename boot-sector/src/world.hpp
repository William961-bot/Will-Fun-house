#pragma once
// The Boot Sector level: exploration, interaction, and world reactions to solved challenges.
#include "common.hpp"
#include "progress.hpp"

#include <string>
#include <vector>

class World
{
public:
    enum class Action
    {
        None,
        Terminal,
        PathSelect
    };

    explicit World(Progress& p);

    void update(float dt, bool active);
    void draw(sf::RenderTarget& t, const ui::Fonts& f);
    // Renders the scene zoomed onto one station into a pixel rect (no HUD).
    void drawStationView(sf::RenderTarget& t, const ui::Fonts& f, Track tr, sf::FloatRect target);

    Action interact(Track& outTrack);
    void onCompleted(Track t, int index);
    void toast(const std::string& msg, sf::Color c);
    void setPlayer(sf::Vector2f p) { pos_ = p; }

private:
    struct Particle
    {
        sf::Vector2f pos, vel;
        float life, maxLife, size;
        sf::Color color;
    };
    struct Toast
    {
        std::string msg;
        sf::Color color;
        float t;
    };
    enum class Kind
    {
        Terminal,
        Core,
        Door
    };
    struct Interactable
    {
        Kind kind;
        Track track;
        sf::FloatRect area;
    };

    Progress& prog_;
    sf::Vector2f pos_{640.f, 560.f};
    sf::Vector2f facing_{0.f, 1.f};
    std::vector<sf::FloatRect> solids_;
    std::vector<Interactable> things_;
    std::vector<Particle> particles_;
    std::vector<Toast> toasts_;
    std::vector<std::pair<sf::Vector2f, sf::Vector2f>> traces_;
    float time_ = 0.f, dustT_ = 0.f, restoreT_ = 0.f;
    float flash_[TRACK_COUNT]{};

    const Interactable* nearest() const;
    bool blocked(sf::FloatRect r) const;
    void burst(sf::Vector2f p, sf::Color c, int n, float speed);
    void glow(sf::RenderTarget& t, float x, float y, float r, sf::Color c, float strength) const;

    void drawScene(sf::RenderTarget& t, const ui::Fonts& f, bool full);
    void drawWires(sf::RenderTarget& t);
    void drawGenerator(sf::RenderTarget& t, const ui::Fonts& f);
    void drawRobotBay(sf::RenderTarget& t, const ui::Fonts& f);
    void drawPanel(sf::RenderTarget& t, const ui::Fonts& f);
    void drawMonitorWall(sf::RenderTarget& t, const ui::Fonts& f);
    void drawTerminalDesk(sf::RenderTarget& t, const ui::Fonts& f, Track tr);
    void drawCore(sf::RenderTarget& t, const ui::Fonts& f);
    void drawDoor(sf::RenderTarget& t, const ui::Fonts& f);
    void drawPlayer(sf::RenderTarget& t);
    void drawHud(sf::RenderTarget& t, const ui::Fonts& f);
};
