// BOOT SECTOR - a programming & web-development learning adventure.
// Milestone 1: one polished level teaching C++, Java, JavaScript and HTML through gameplay.
#include "common.hpp"
#include "progress.hpp"
#include "terminal.hpp"
#include "world.hpp"

#include <filesystem>
#include <iostream>
#include <optional>
#include <string>

int runSelfTest(); // selftest.cpp

using namespace ui;

namespace
{

enum class State
{
    Menu,
    Help,
    Intro,
    World,
    PathSelect,
    Terminal
};

class Game
{
public:
    Game() : world_(prog_), term_(prog_, fonts_, [this](sf::RenderTarget& t, Track tr, sf::FloatRect r) { world_.drawStationView(t, fonts_, tr, r); }) {}

    bool init()
    {
        if (!fonts_.load())
        {
            std::cerr << "Could not load fonts. Put a monospace font at assets/mono.ttf and a sans font at assets/sans.ttf.\n";
            return false;
        }
        prog_.load();
        return true;
    }

    Progress& progress() { return prog_; }
    Terminal& terminal() { return term_; }
    World& world() { return world_; }
    void setState(State s)
    {
        state_ = s;
        if (s == State::Intro) introT_ = 0.f;
    }
    void openTerminal(Track t, int idx = -1)
    {
        term_.open(t, idx);
        state_ = State::Terminal;
    }
    State state() const { return state_; }
    void setMenuSel(int i) { menuSel_ = i; }
    void setPathSel(int i) { pathSel_ = i; }

    void handle(const sf::Event& e, bool& quit)
    {
        using K = sf::Keyboard::Key;
        if (const auto* mv = e.getIf<sf::Event::MouseMoved>()) mouse_ = {static_cast<float>(mv->position.x), static_cast<float>(mv->position.y)};

        switch (state_)
        {
        case State::Menu: handleMenu(e, quit); break;
        case State::Help:
            if (e.is<sf::Event::KeyPressed>() || e.is<sf::Event::MouseButtonPressed>()) state_ = State::Menu;
            break;
        case State::Intro:
            if (const auto* k = e.getIf<sf::Event::KeyPressed>())
            {
                if (k->code == K::Escape) state_ = State::World;
                else if (k->code == K::Enter || k->code == K::Space)
                {
                    if (introChars() < introTotal()) introT_ = 1000.f;
                    else state_ = State::World;
                }
            }
            else if (e.is<sf::Event::MouseButtonPressed>())
            {
                if (introChars() < introTotal()) introT_ = 1000.f;
                else state_ = State::World;
            }
            break;
        case State::World:
            if (const auto* k = e.getIf<sf::Event::KeyPressed>())
            {
                if (k->code == K::Escape) state_ = State::Menu;
                else if (k->code == K::E || k->code == K::Enter)
                {
                    Track t = CPP;
                    switch (world_.interact(t))
                    {
                    case World::Action::Terminal: openTerminal(t); break;
                    case World::Action::PathSelect: state_ = State::PathSelect; break;
                    default: break;
                    }
                }
            }
            break;
        case State::PathSelect: handlePath(e); break;
        case State::Terminal:
            if (term_.handle(e)) state_ = State::World;
            if (auto c = term_.takeCompletion()) world_.onCompleted(c->track, c->index);
            break;
        }
    }

    void update(float dt, sf::Vector2f mouse)
    {
        time_ += dt;
        mouse_ = mouse;
        term_.setMouse(mouse);
        world_.update(dt, state_ == State::World);
        term_.update(dt);
        if (state_ == State::Intro) introT_ += dt;
        if (confirmErase_ > 0.f) confirmErase_ -= dt;
    }

    void draw(sf::RenderTarget& t)
    {
        switch (state_)
        {
        case State::Menu: drawMenu(t); break;
        case State::Help: drawHelp(t); break;
        case State::Intro: drawIntro(t); break;
        case State::World: world_.draw(t, fonts_); break;
        case State::PathSelect:
            world_.draw(t, fonts_);
            drawPathSelect(t);
            break;
        case State::Terminal: term_.draw(t); break;
        }
    }

private:
    Progress prog_;
    Fonts fonts_;
    World world_;
    Terminal term_;
    State state_ = State::Menu;
    int menuSel_ = 0, pathSel_ = 0;
    float time_ = 0.f, introT_ = 0.f, confirmErase_ = 0.f;
    sf::Vector2f mouse_{};

    // ---------------------------------------------------------------- menu

    bool hasSave() const { return prog_.totalXp() > 0 || prog_.totalDone() > 0; }

    static sf::FloatRect menuRect(int i) { return {{490.f, 380.f + static_cast<float>(i) * 62.f}, {300.f, 50.f}}; }

    std::string menuLabel(int i) const
    {
        switch (i)
        {
        case 0: return hasSave() ? "CONTINUE" : "START";
        case 1: return confirmErase_ > 0.f ? "PRESS AGAIN TO ERASE!" : "NEW GAME";
        case 2: return "HOW TO PLAY";
        default: return "QUIT";
        }
    }

    void activateMenu(int i, bool& quit)
    {
        switch (i)
        {
        case 0:
            if (hasSave()) state_ = State::World;
            else introT_ = 0.f, state_ = State::Intro;
            break;
        case 1:
            if (!hasSave() || confirmErase_ > 0.f)
            {
                prog_.reset();
                prog_.save();
                world_.setPlayer({640.f, 560.f});
                introT_ = 0.f;
                state_ = State::Intro;
                confirmErase_ = 0.f;
            }
            else
                confirmErase_ = 3.f;
            break;
        case 2: state_ = State::Help; break;
        default: quit = true; break;
        }
    }

    void handleMenu(const sf::Event& e, bool& quit)
    {
        using K = sf::Keyboard::Key;
        if (const auto* k = e.getIf<sf::Event::KeyPressed>())
        {
            if (k->code == K::Up) menuSel_ = (menuSel_ + 3) % 4;
            else if (k->code == K::Down) menuSel_ = (menuSel_ + 1) % 4;
            else if (k->code == K::Enter || k->code == K::Space) activateMenu(menuSel_, quit);
            else if (k->code == K::Escape) quit = true;
        }
        else if (const auto* m = e.getIf<sf::Event::MouseButtonPressed>())
        {
            sf::Vector2f p(static_cast<float>(m->position.x), static_cast<float>(m->position.y));
            for (int i = 0; i < 4; ++i)
                if (menuRect(i).contains(p))
                {
                    menuSel_ = i;
                    activateMenu(i, quit);
                }
        }
    }

    void drawRain(sf::RenderTarget& t)
    {
        static const char* glyphs = "01{}();<>/=+*#&$[]";
        const size_t ng = std::char_traits<char>::length(glyphs);
        for (int c = 0; c < 46; ++c)
        {
            float x = 12.f + static_cast<float>(c) * 28.f;
            float speed = 40.f + hash01(static_cast<std::uint32_t>(c) * 77U) * 90.f;
            float head = std::fmod(time_ * speed + hash01(static_cast<std::uint32_t>(c)) * 900.f, 900.f) - 100.f;
            Track tr = static_cast<Track>(c % TRACK_COUNT);
            for (int k = 0; k < 12; ++k)
            {
                float y = head - static_cast<float>(k) * 20.f;
                if (y < -20.f || y > H) continue;
                int a = static_cast<int>(120.f * (1.f - static_cast<float>(k) / 12.f));
                std::uint32_t seed = static_cast<std::uint32_t>(c * 131 + k * 17) + static_cast<std::uint32_t>(time_ * (k == 0 ? 10.f : 1.f));
                char ch = glyphs[static_cast<size_t>(hash01(seed) * static_cast<float>(ng)) % ng];
                text(t, fonts_.mono, std::string(1, ch), x, y, 16, withAlpha(k == 0 ? rgb(255, 255, 255) : info(tr).color, a));
            }
        }
    }

    void drawMenu(sf::RenderTarget& t)
    {
        rect(t, 0.f, 0.f, W, H, rgb(6, 8, 14));
        drawRain(t);
        rect(t, 0.f, 0.f, W, H, rgb(4, 6, 12, 120));
        float flick = hash01(static_cast<std::uint32_t>(time_ * 12.f)) > 0.96f ? 4.f : 0.f;
        textCentered(t, fonts_.mono, "BOOT SECTOR", 640.f + flick, 90.f, 84, pal::accent, Bold);
        textCentered(t, fonts_.mono, "BOOT SECTOR", 640.f - 3.f, 87.f, 84, withAlpha(rgb(255, 80, 150), 90), Bold);
        textCentered(t, fonts_.sans, "A programming & web development adventure", 640.f, 190.f, 24, pal::text);
        // the four technologies
        for (int i = 0; i < TRACK_COUNT; ++i)
        {
            Track tr = static_cast<Track>(i);
            sf::FloatRect r({355.f + static_cast<float>(i) * 155.f, 250.f}, {145.f, 40.f});
            rect(t, r, withAlpha(info(tr).color, 30), info(tr).color, 2.f);
            textCentered(t, fonts_.mono, info(tr).name, r.position.x + r.size.x / 2.f, r.position.y + 8.f, 18, info(tr).color, Bold);
        }
        textCentered(t, fonts_.sans, "Learn -> Practice -> Debug -> Apply -> Build -> Master", 640.f, 312.f, 18, pal::dim);
        for (int i = 0; i < 4; ++i)
        {
            sf::FloatRect r = menuRect(i);
            bool sel = i == menuSel_ || r.contains(mouse_);
            sf::Color c = (i == 1 && confirmErase_ > 0.f) ? pal::bad : pal::accent;
            rect(t, r, withAlpha(c, sel ? 60 : 20), withAlpha(c, sel ? 255 : 120), sel ? 3.f : 2.f);
            textCentered(t, fonts_.mono, menuLabel(i), 640.f, r.position.y + 11.f, 22, sel ? rgb(255, 255, 255) : c, Bold);
        }
        if (hasSave())
        {
            std::string s = "Save found: LV " + std::to_string(prog_.level()) + " " + prog_.rank() + "  -  " + std::to_string(prog_.totalDone()) + "/20 repairs  -  " + std::to_string(prog_.totalXp()) + " XP";
            textCentered(t, fonts_.sans, s, 640.f, 640.f, 16, pal::warn);
        }
        textCentered(t, fonts_.sans, "Up / Down + Enter, or click", 640.f, 680.f, 14, pal::dim);
    }

    void drawHelp(sf::RenderTarget& t)
    {
        rect(t, 0.f, 0.f, W, H, pal::bg);
        textCentered(t, fonts_.mono, "HOW TO PLAY", 640.f, 40.f, 40, pal::accent, Bold);
        const char* lines[] = {
            "You are the last running process inside a corrupted computer: the BOOT SECTOR.",
            "Four subsystems are broken. Each one teaches a technology - repair them by writing real code.",
            "",
            "WASD / Arrow keys .......... move around the room",
            "E or Enter ................. use a terminal or the central Boot Console",
            "Terminal: type your code, then RUN (F5 or Ctrl+Enter).  F1 = hint (-10% XP each).",
            "Ctrl+C or the COPY button copies your code (Ctrl+A selects all; Shift+arrows select text).",
            "Tab / Left / Right ......... switch learning track (progress is saved separately for each)",
            "Esc ........................ back / leave a terminal / return to the menu",
            "",
            "C++ Core  -> repairs the GENERATOR         Java Core -> repairs the SECURITY ROBOT",
            "JavaScript Core -> programs the CONTROL PANEL   HTML Web Terminal -> rebuilds the INTERFACE",
            "",
            "Each track has 5 missions: LEARN -> LEARN -> PRACTICE -> DEBUG -> BUILD.",
            "Early missions show you the pattern. The final one only gives you requirements.",
            "HTML is markup, not a programming language - you'll watch your page appear in a live preview.",
            "Repair all four to restore the system core and unlock the next area.",
            "",
            "Press any key to return.",
        };
        float y = 120.f;
        for (const char* l : lines)
        {
            text(t, fonts_.sans, l, 150.f, y, 19, pal::text);
            y += 30.f;
        }
    }

    // ---------------------------------------------------------------- intro

    static const std::vector<std::string>& introLines()
    {
        static const std::vector<std::string> l = {
            "> BOOT SEQUENCE INITIATED...",
            "> ERROR 0xC0DE: SYSTEM CORE CORRUPTED",
            "> 4 SUBSYSTEMS OFFLINE:  C++ CORE  /  JAVA CORE  /  JAVASCRIPT CORE  /  HTML WEB TERMINAL",
            "> SCANNING FOR RUNNING PROCESSES...",
            "> ONE PROCESS FOUND: YOU.",
            "> OBJECTIVE: learn the languages. repair the machine. restore the core.",
            "",
            "[ press Enter ]"};
        return l;
    }
    int introTotal() const
    {
        int n = 0;
        for (auto& l : introLines()) n += static_cast<int>(l.size());
        return n;
    }
    int introChars() const { return static_cast<int>(introT_ * 45.f); }

    void drawIntro(sf::RenderTarget& t)
    {
        rect(t, 0.f, 0.f, W, H, rgb(4, 6, 10));
        int left = introChars();
        float y = 160.f;
        for (auto& l : introLines())
        {
            if (left <= 0) break;
            std::string s = l.substr(0, static_cast<size_t>(std::min<int>(left, static_cast<int>(l.size()))));
            left -= static_cast<int>(l.size());
            bool err = l.find("ERROR") != std::string::npos;
            text(t, fonts_.mono, s, 120.f, y, 22, err ? pal::bad : (l[0] == '[' ? pal::dim : pal::good));
            y += 40.f;
        }
        if (introChars() < introTotal() && std::fmod(time_, 0.8f) < 0.4f) rect(t, 120.f, y - 36.f, 12.f, 22.f, pal::good);
    }

    // ---------------------------------------------------------------- path select

    static sf::FloatRect cardRect(int i) { return {{39.f + static_cast<float>(i) * 304.f, 110.f}, {290.f, 500.f}}; }

    void handlePath(const sf::Event& e)
    {
        using K = sf::Keyboard::Key;
        if (const auto* k = e.getIf<sf::Event::KeyPressed>())
        {
            if (k->code == K::Escape) state_ = State::World;
            else if (k->code == K::Left) pathSel_ = (pathSel_ + 3) % 4;
            else if (k->code == K::Right) pathSel_ = (pathSel_ + 1) % 4;
            else if (k->code == K::Num1 || k->code == K::Numpad1) openTerminal(CPP);
            else if (k->code == K::Num2 || k->code == K::Numpad2) openTerminal(JAVA);
            else if (k->code == K::Num3 || k->code == K::Numpad3) openTerminal(JS);
            else if (k->code == K::Num4 || k->code == K::Numpad4) openTerminal(HTML);
            else if (k->code == K::Enter || k->code == K::Space) openTerminal(static_cast<Track>(pathSel_));
        }
        else if (const auto* m = e.getIf<sf::Event::MouseButtonPressed>())
        {
            sf::Vector2f p(static_cast<float>(m->position.x), static_cast<float>(m->position.y));
            for (int i = 0; i < TRACK_COUNT; ++i)
                if (cardRect(i).contains(p)) openTerminal(static_cast<Track>(i));
        }
    }

    void drawPathSelect(sf::RenderTarget& t)
    {
        rect(t, 0.f, 0.f, W, H, rgb(4, 6, 12, 215));
        textCentered(t, fonts_.mono, "SELECT LEARNING PATH", 640.f, 40.f, 36, pal::accent, Bold);
        textCentered(t, fonts_.sans, "Each track keeps its own progress - switch any time without losing anything.", 640.f, 84.f, 16, pal::dim);
        static const char* projects[TRACK_COUNT] = {"Number Guessing Game", "Calculator", "Interactive Quiz", "Personal Website"};
        static const char* topics[TRACK_COUNT] = {"Variables - Output - Conditions - Loops - Functions", "Types - Classes - Loops - Debugging - Objects",
                                                  "let/const - Functions - Arrays - Bugs - DOM events", "Structure - Headings - Links - Fixing markup - Semantics"};
        for (int i = 0; i < TRACK_COUNT; ++i)
        {
            Track tr = static_cast<Track>(i);
            sf::FloatRect r = cardRect(i);
            bool sel = i == pathSel_ || r.contains(mouse_);
            sf::Color c = info(tr).color;
            rect(t, r, rgb(14, 18, 30), withAlpha(c, sel ? 255 : 130), sel ? 4.f : 2.f);
            rect(t, r.position.x, r.position.y, r.size.x, 64.f, withAlpha(c, sel ? 90 : 45));
            textCentered(t, fonts_.mono, info(tr).name, r.position.x + r.size.x / 2.f, r.position.y + 14.f, 30, sel ? rgb(255, 255, 255) : c, Bold);
            textCentered(t, fonts_.sans, "[" + std::to_string(i + 1) + "]", r.position.x + r.size.x / 2.f, r.position.y + 46.f, 12, pal::dim);
            float y = r.position.y + 80.f;
            for (auto& l : wrap(fonts_.sans, info(tr).tagline, 16, r.size.x - 32.f))
            {
                text(t, fonts_.sans, l, r.position.x + 16.f, y, 16, pal::text);
                y += 22.f;
            }
            y += 8.f;
            text(t, fonts_.sans, "Repairs:", r.position.x + 16.f, y, 14, pal::dim);
            text(t, fonts_.sans, info(tr).station, r.position.x + 82.f, y, 14, c, Bold);
            y += 30.f;
            for (auto& l : wrap(fonts_.sans, topics[i], 14, r.size.x - 32.f))
            {
                text(t, fonts_.sans, l, r.position.x + 16.f, y, 14, pal::dim);
                y += 19.f;
            }
            y += 14.f;
            float frac = static_cast<float>(prog_.doneCount(tr)) / PER_TRACK;
            rect(t, r.position.x + 16.f, y, r.size.x - 32.f, 16.f, rgb(8, 10, 16), pal::border, 2.f);
            rect(t, r.position.x + 18.f, y + 2.f, (r.size.x - 36.f) * frac, 12.f, c);
            y += 24.f;
            text(t, fonts_.mono, std::to_string(prog_.doneCount(tr)) + "/5 repaired   " + std::to_string(prog_.xp[tr]) + " XP", r.position.x + 16.f, y, 15, prog_.trackComplete(tr) ? pal::good : pal::text);
            y += 36.f;
            text(t, fonts_.sans, "Beginner project:", r.position.x + 16.f, y, 13, pal::dim);
            text(t, fonts_.sans, projects[i], r.position.x + 16.f, y + 18.f, 16, pal::warn, Bold);
            if (tr == HTML)
            {
                float ny = y + 52.f;
                for (auto& l : wrap(fonts_.sans, "HTML is markup, not code: you'll watch your page build live in a preview.", 14, r.size.x - 32.f))
                {
                    text(t, fonts_.sans, l, r.position.x + 16.f, ny, 14, pal::accent, Italic);
                    ny += 19.f;
                }
            }
        }
        textCentered(t, fonts_.sans, "Left / Right + Enter, press 1-4, or click a card.   Esc: back", 640.f, 630.f, 16, pal::dim);
    }
};

// Drives the real event path (menu -> world -> terminal -> typing -> RUN) and asserts on the result.
int runPlaytest()
{
    using K = sf::Keyboard::Key;
    Game g;
    g.progress().path = "playtest.sav";
    std::filesystem::remove(g.progress().path);
    if (!g.init()) return 1;
    g.progress().reset();

    int failures = 0;
    auto expect = [&](bool ok, const char* what)
    {
        std::cout << (ok ? "PASS  " : "FAIL  ") << what << "\n";
        if (!ok) ++failures;
    };
    bool q = false;
    auto key = [&](K k, bool ctrl = false)
    {
        sf::Event::KeyPressed kp{};
        kp.code = k;
        kp.control = ctrl;
        g.handle(sf::Event(kp), q);
    };
    auto type = [&](const std::string& s)
    {
        for (char c : s)
        {
            if (c == '\n') key(K::Enter);
            else
            {
                sf::Event::TextEntered te{};
                te.unicode = static_cast<char32_t>(c);
                g.handle(sf::Event(te), q);
            }
        }
    };
    auto tick = [&](int n = 2) { for (int i = 0; i < n; ++i) g.update(1.f / 60.f, {0.f, 0.f}); };

    expect(g.state() == State::Menu, "starts on the main menu");
    key(K::Enter);
    expect(g.state() == State::Intro, "START begins the intro");
    key(K::Enter);
    key(K::Enter);
    expect(g.state() == State::World, "intro leads into the Boot Sector");

    // walk up to the C++ terminal and use it
    g.world().setPlayer({212.f, 300.f});
    tick();
    key(K::E);
    expect(g.state() == State::Terminal, "E at the C++ terminal opens it");
    key(K::Enter);
    type("int power = 100;");
    key(K::F5);
    expect(g.progress().done[CPP][0], "typed 'int power = 100;' repairs C++ mission 1");
    expect(g.progress().xp[CPP] == 40, "mission 1 awards 40 XP");
    key(K::Enter); // modal -> next mission
    key(K::Enter); // (mission 2 is open) - stray Enter just adds a newline in the editor
    type("std::cout << \"POWER ONLINE\";");
    key(K::Enter, true);
    expect(g.progress().done[CPP][1], "Ctrl+Enter runs code; cout mission solved by typing");
    tick();

    // a wrong answer must NOT pass
    key(K::Enter);       // next mission (Fuel Gate)
    key(K::F5);          // run untouched starter
    expect(!g.progress().done[CPP][2], "running the untouched starter does not pass");

    // hints cost XP
    key(K::F1);
    expect(g.progress().hints[CPP][2] == 1, "F1 reveals a hint and records it");

    // leave, switch to JavaScript via the Boot Console path-select
    key(K::Escape);
    key(K::Escape);
    expect(g.state() == State::World, "Esc twice returns to the world");
    g.world().setPlayer({640.f, 440.f});
    tick();
    key(K::E);
    expect(g.state() == State::PathSelect, "E at the Boot Console opens path selection");
    key(K::Num3);
    expect(g.state() == State::Terminal, "pressing 3 opens the JavaScript track");
    key(K::Enter);
    type("let voltage = 220;\nconst panelName = \"MAIN\";");

    // Ctrl+A + Ctrl+C copies the whole buffer to the clipboard.
    key(K::A, true);
    key(K::C, true);
    std::string clip = sf::Clipboard::getString().toAnsiString();
    expect(clip.find("voltage") != std::string::npos && clip.find("panelName") != std::string::npos, "Ctrl+A + Ctrl+C copies the code to the clipboard");

    // The COPY button copies the whole buffer too, regardless of selection.
    sf::Clipboard::setString("cleared");
    {
        sf::Event::MouseButtonPressed mp{};
        mp.button = sf::Mouse::Button::Left;
        mp.position = {800, 680};
        g.handle(sf::Event(mp), q);
    }
    std::string clip2 = sf::Clipboard::getString().toAnsiString();
    expect(clip2.find("panelName") != std::string::npos, "clicking COPY copies the whole editor buffer to the clipboard");

    key(K::F5);
    expect(g.progress().done[JS][0], "JavaScript mission 1 solved by typing");
    expect(g.progress().doneCount(CPP) == 2 && g.progress().doneCount(JS) == 1, "progress is tracked separately per track");

    // locked missions cannot be opened
    key(K::Escape); // close modal -> list
    key(K::Down); key(K::Down); key(K::Down);
    key(K::Enter);
    expect(!g.terminal().inWork(), "a locked mission cannot be opened");

    // HTML: the live preview parses what is typed
    key(K::Tab);
    key(K::Enter);
    type("<!DOCTYPE html>\n<html>\n<head>\n<title>System</title>\n</head>\n<body>\n</body>\n</html>");
    key(K::F5);
    expect(g.progress().done[HTML][0], "HTML mission 1 solved by typing markup");

    // save file round-trips
    Progress p2;
    p2.path = g.progress().path;
    expect(p2.load() && p2.done[CPP][1] && p2.done[JS][0] && p2.done[HTML][0] && p2.xp[CPP] == 80, "progress saves and reloads");
    std::filesystem::remove("playtest.sav");
    std::cout << (failures == 0 ? "ALL PLAYTEST CHECKS PASSED\n" : "PLAYTEST FAILURES\n");
    return failures == 0 ? 0 : 1;
}

int runShots(const std::string& dir)
{
    std::filesystem::create_directories(dir);
    Game g;
    g.progress().path = dir + "/test.sav";
    std::filesystem::remove(g.progress().path);
    if (!g.init()) return 1;
    g.progress().reset();

    sf::RenderTexture rt(sf::Vector2u{1280u, 720u});
    auto snap = [&](const std::string& name, int frames = 6)
    {
        for (int i = 0; i < frames; ++i) g.update(1.f / 60.f, {0.f, 0.f});
        rt.clear();
        g.draw(rt);
        rt.display();
        bool ok = rt.getTexture().copyToImage().saveToFile(dir + "/" + name + ".png");
        std::cout << (ok ? "wrote " : "FAILED ") << name << ".png\n";
    };
    auto feed = [&](const sf::Event& e)
    {
        bool q = false;
        g.handle(e, q);
    };

    snap("01_menu");
    g.setState(State::Intro);
    snap("02_intro", 150);
    g.setState(State::World);
    snap("03_world_fresh");
    g.setState(State::PathSelect);
    snap("04_path_select");
    g.openTerminal(CPP);
    snap("05_terminal_list");
    for (int t = 0; t < TRACK_COUNT; ++t)
    {
        g.openTerminal(static_cast<Track>(t), 0);
        snap(std::string("06_work_") + info(static_cast<Track>(t)).name + "_1");
    }
    // a broken HTML debug mission shows parser notes
    g.progress().done[HTML][0] = g.progress().done[HTML][1] = g.progress().done[HTML][2] = true;
    g.openTerminal(HTML, 3);
    snap("07_work_html_debug");
    g.openTerminal(HTML, 4);
    snap("08_work_html_build");
    // solve mission 1 -> repaired modal
    g.progress().done[HTML][0] = g.progress().done[HTML][1] = g.progress().done[HTML][2] = false;
    g.openTerminal(CPP, 0);
    g.terminal().autoSolve();
    if (auto c = g.terminal().takeCompletion()) g.world().onCompleted(c->track, c->index);
    snap("09_modal_repaired", 20);

    // partially repaired world
    for (int i = 0; i < 5; ++i) g.progress().done[CPP][i] = true;
    for (int i = 0; i < 4; ++i) g.progress().done[JAVA][i] = true;
    for (int i = 0; i < 3; ++i) g.progress().done[JS][i] = true;
    for (int i = 0; i < 2; ++i) g.progress().done[HTML][i] = true;
    g.setState(State::World);
    g.world().setPlayer({640.f, 480.f});
    snap("10_world_partial");
    // everything repaired
    for (int t = 0; t < TRACK_COUNT; ++t)
        for (int i = 0; i < PER_TRACK; ++i) g.progress().done[t][i] = true;
    g.progress().coreRestored = true;
    g.world().setPlayer({640.f, 470.f});
    snap("11_world_restored", 30);
    (void)feed;
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1 && std::string(argv[1]) == "--selftest") return runSelfTest();
    if (argc > 1 && std::string(argv[1]) == "--playtest") return runPlaytest();
    if (argc > 1 && std::string(argv[1]) == "--shots") return runShots(argc > 2 ? argv[2] : "shots");

    Game game;
    if (!game.init()) return 1;

    sf::RenderWindow window(sf::VideoMode({1280u, 720u}), "BOOT SECTOR - learn C++, Java, JavaScript & HTML", sf::Style::Titlebar | sf::Style::Close);
    window.setFramerateLimit(60);

    sf::Clock clock;
    bool quit = false;
    while (window.isOpen() && !quit)
    {
        while (const std::optional ev = window.pollEvent())
        {
            if (ev->is<sf::Event::Closed>()) quit = true;
            else game.handle(*ev, quit);
        }
        float dt = std::min(clock.restart().asSeconds(), 0.05f);
        sf::Vector2i mp = sf::Mouse::getPosition(window);
        game.update(dt, {static_cast<float>(mp.x), static_cast<float>(mp.y)});
        window.clear();
        game.draw(window);
        window.display();
    }
    game.progress().save();
    return 0;
}
