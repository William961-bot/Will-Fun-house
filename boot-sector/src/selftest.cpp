#include "challenges.hpp"
#include "editor.hpp"

#include <iostream>

// Verifies every challenge: the starter must NOT pass, the reference solution MUST pass.
int runSelfTest()
{
    int failures = 0, total = 0;
    for (int t = 0; t < TRACK_COUNT; ++t)
    {
        const auto& list = challenges(static_cast<Track>(t));
        if (list.size() != PER_TRACK)
        {
            std::cout << "FAIL: " << info(static_cast<Track>(t)).name << " has " << list.size() << " challenges\n";
            ++failures;
        }
        for (size_t i = 0; i < list.size(); ++i)
        {
            const Challenge& c = list[i];
            ++total;
            Editor e;
            e.setText(c.starter);
            auto starter = c.evaluate(e.text());
            bool starterPasses = true;
            for (bool b : starter) starterPasses = starterPasses && b;
            auto ref = c.evaluate(c.reference);
            std::string bad;
            for (size_t k = 0; k < ref.size(); ++k)
                if (!ref[k]) bad += "\n      reference fails: " + c.checks[k].label;
            bool ok = !starterPasses && bad.empty() && c.hints.size() == 3;
            std::cout << (ok ? "ok   " : "FAIL ") << info(static_cast<Track>(t)).name << " #" << (i + 1) << " " << c.title << bad;
            if (starterPasses) std::cout << "\n      starter already passes!";
            if (c.hints.size() != 3) std::cout << "\n      needs exactly 3 hints";
            std::cout << "\n";
            if (!ok) ++failures;
        }
    }
    std::cout << (total - failures) << "/" << total << " challenges verified\n";
    return failures == 0 ? 0 : 1;
}
