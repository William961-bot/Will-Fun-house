#pragma once
// Curriculum data + validators for the four learning tracks.
#include "progress.hpp"

#include <functional>
#include <string>
#include <vector>

struct Check
{
    std::string label; // shown to the player as a requirement
    std::function<bool(const std::string&)> test;
};

struct Challenge
{
    std::string title;
    std::string topic;
    std::string mode; // LEARN / PRACTICE / DEBUG / BUILD
    Lang lang;
    std::string brief;
    std::string starter;   // may contain "@@" cursor marker
    std::string reference; // a known-good solution (used by --selftest)
    std::string compare;   // cross-language / web note
    std::string success;   // what changes in the world
    std::vector<std::string> hints;
    std::vector<Check> checks;
    bool live = true; // show requirement status while typing (false = only after RUN)
    int xp = 40;

    // One bool per check (comments are stripped first).
    std::vector<bool> evaluate(const std::string& code) const;
};

const std::vector<Challenge>& challenges(Track t);
