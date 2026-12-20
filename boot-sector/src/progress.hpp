#pragma once
// Track metadata + per-track progress (separate for each learning track) with save/load.
#include "common.hpp"

#include <fstream>
#include <sstream>
#include <string>

enum Track
{
    CPP = 0,
    JAVA = 1,
    JS = 2,
    HTML = 3,
    TRACK_COUNT = 4
};

constexpr int PER_TRACK = 5;

enum class Lang
{
    Cpp,
    Java,
    Js,
    Html
};

struct TrackInfo
{
    const char* name;
    const char* tagline;
    const char* station; // what gets repaired in the world
    sf::Color color;
    Lang lang;
};

inline const TrackInfo& info(Track t)
{
    static const TrackInfo infos[TRACK_COUNT] = {
        {"C++", "Programming - Memory - Algorithms - Games", "Generator", ui::rgb(80, 150, 255), Lang::Cpp},
        {"JAVA", "Programming - OOP - Applications - Backend", "Security Robot", ui::rgb(255, 150, 60), Lang::Java},
        {"JAVASCRIPT", "Programming - Web - Interactivity - Apps", "Control Panel", ui::rgb(250, 220, 70), Lang::Js},
        {"HTML", "Web Structure - Forms - Accessibility - Sites", "System Interface", ui::rgb(240, 95, 155), Lang::Html},
    };
    return infos[t];
}

inline const char* coreName(Track t)
{
    static const char* n[TRACK_COUNT] = {"C++ CORE", "JAVA CORE", "JAVASCRIPT CORE", "HTML WEB TERMINAL"};
    return n[t];
}

struct Progress
{
    bool done[TRACK_COUNT][PER_TRACK]{};
    int hints[TRACK_COUNT][PER_TRACK]{};
    int xp[TRACK_COUNT]{};
    bool coreRestored = false;
    std::string path = "bootsector.sav";

    int doneCount(Track t) const
    {
        int n = 0;
        for (int i = 0; i < PER_TRACK; ++i) n += done[t][i] ? 1 : 0;
        return n;
    }
    int totalDone() const
    {
        int n = 0;
        for (int t = 0; t < TRACK_COUNT; ++t) n += doneCount(static_cast<Track>(t));
        return n;
    }
    bool trackComplete(Track t) const { return doneCount(t) == PER_TRACK; }
    bool allComplete() const { return totalDone() == TRACK_COUNT * PER_TRACK; }
    bool unlocked(Track t, int i) const { return i == 0 || done[t][i - 1]; }
    int totalXp() const
    {
        int n = 0;
        for (int v : xp) n += v;
        return n;
    }
    int level() const { return 1 + totalXp() / 120; }
    const char* rank() const
    {
        int l = level();
        if (l < 2) return "Corrupted Fragment";
        if (l < 3) return "Booting Process";
        if (l < 5) return "Junior Debugger";
        if (l < 7) return "Systems Tinkerer";
        if (l < 9) return "Code Engineer";
        return "Boot Sector Master";
    }
    void reset()
    {
        std::string p = path;
        *this = Progress();
        path = p;
    }

    bool save() const
    {
        std::ofstream f(path);
        if (!f) return false;
        f << "v1\n";
        for (int t = 0; t < TRACK_COUNT; ++t)
        {
            f << "track " << t << " xp " << xp[t] << " done";
            for (int i = 0; i < PER_TRACK; ++i) f << ' ' << (done[t][i] ? 1 : 0);
            f << " hints";
            for (int i = 0; i < PER_TRACK; ++i) f << ' ' << hints[t][i];
            f << '\n';
        }
        f << "core " << (coreRestored ? 1 : 0) << '\n';
        return true;
    }

    bool load()
    {
        std::ifstream f(path);
        if (!f) return false;
        std::string ln;
        std::getline(f, ln);
        if (ln != "v1") return false;
        while (std::getline(f, ln))
        {
            std::istringstream s(ln);
            std::string key;
            s >> key;
            if (key == "track")
            {
                int t = -1;
                std::string k2;
                s >> t >> k2;
                if (t < 0 || t >= TRACK_COUNT) continue;
                s >> xp[t] >> k2;
                for (int i = 0; i < PER_TRACK; ++i)
                {
                    int v = 0;
                    s >> v;
                    done[t][i] = v != 0;
                }
                s >> k2;
                for (int i = 0; i < PER_TRACK; ++i) s >> hints[t][i];
            }
            else if (key == "core")
            {
                int v = 0;
                s >> v;
                coreRestored = v != 0;
            }
        }
        return true;
    }
};
