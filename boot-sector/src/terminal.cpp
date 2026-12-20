#include "terminal.hpp"

#include <sstream>

using namespace ui;

namespace
{
sf::Color modeColor(const std::string& m)
{
    if (m == "LEARN") return pal::good;
    if (m == "PRACTICE") return pal::accent;
    if (m == "DEBUG") return pal::warn;
    return rgb(255, 130, 200); // BUILD
}

int xpFor(const Challenge& c, int hints)
{
    int v = c.xp - hints * c.xp / 10;
    return std::max(v, c.xp / 2);
}

std::vector<std::string> splitLines(const std::string& s)
{
    std::vector<std::string> out;
    std::istringstream in(s);
    std::string ln;
    while (std::getline(in, ln)) out.push_back(ln);
    return out;
}
} // namespace

// ------------------------------------------------------------------ layout

sf::FloatRect Terminal::briefRect() { return {{16.f, 58.f}, {680.f, 252.f}}; }
sf::FloatRect Terminal::editorRect() { return {{16.f, 328.f}, {680.f, 324.f}}; }
sf::FloatRect Terminal::rightRect() { return {{712.f, 58.f}, {552.f, 594.f}}; }
sf::FloatRect Terminal::tabRect(int i) { return {{16.f + static_cast<float>(i) * 236.f, 10.f}, {228.f, 40.f}}; }
sf::FloatRect Terminal::rowRect(int i) { return {{16.f, 132.f + static_cast<float>(i) * 100.f}, {720.f, 90.f}}; }

// Four evenly spaced buttons filling the strip from x=732 to x=1264 (127 wide, 8 px gaps).
Button Terminal::copyBtn() const { return {{{732.f, 664.f}, {127.f, 40.f}}, "COPY", pal::accent, true}; }
Button Terminal::runBtn() const { return {{{867.f, 664.f}, {127.f, 40.f}}, "RUN (F5)", pal::good, true}; }
Button Terminal::hintBtn() const { return {{{1002.f, 664.f}, {127.f, 40.f}}, "HINT (F1)", pal::warn, true}; }
Button Terminal::backBtn() const { return {{{1137.f, 664.f}, {127.f, 40.f}}, "BACK (Esc)", pal::dim, true}; }
Button Terminal::modalNext() const
{
    bool last = cur_ + 1 >= PER_TRACK;
    return {{{640.f - 250.f, 540.f}, {240.f, 44.f}}, last ? "FINISH TRACK" : "NEXT MISSION", pal::good, true};
}
Button Terminal::modalBack() const { return {{{640.f + 10.f, 540.f}, {240.f, 44.f}}, "MISSION LIST", pal::accent, true}; }

// ------------------------------------------------------------------ logic

Terminal::Terminal(Progress& p, const Fonts& f, WorldView wv) : prog_(p), fonts_(f), worldView_(std::move(wv)) {}

void Terminal::open(Track t, int challengeIndex)
{
    track_ = t;
    modal_ = false;
    mode_ = Mode::List;
    sel_ = 0;
    for (int i = 0; i < PER_TRACK; ++i)
        if (!prog_.done[t][i])
        {
            sel_ = i;
            break;
        }
    if (challengeIndex >= 0) openChallenge(challengeIndex);
}

void Terminal::openChallenge(int i)
{
    cur_ = i;
    mode_ = Mode::Work;
    modal_ = false;
    if (!editorInit_[track_][i])
    {
        editorInit_[track_][i] = true;
        editors_[track_][i].setLang(cur().lang);
        editors_[track_][i].setText(cur().starter);
    }
    ran_ = false;
    states_.assign(cur().checks.size(), 0);
    say(cur().live ? "Requirements update as you type. Press RUN when you think you're done."
                   : "Build mode: no live checking. Press RUN to test your solution.",
        pal::dim);
    buildBrief();
    recheck();
}

void Terminal::switchTrack(int dir)
{
    int t = (static_cast<int>(track_) + dir + TRACK_COUNT) % TRACK_COUNT;
    open(static_cast<Track>(t));
}

void Terminal::buildBrief()
{
    brief_.clear();
    for (const std::string& raw : splitLines(cur().brief))
    {
        if (raw.rfind("    ", 0) == 0)
        {
            brief_.push_back({raw, 1});
            continue;
        }
        int kind = (raw.rfind("MISSION", 0) == 0 || raw.rfind("REQUIREMENTS", 0) == 0) ? 2 : 0;
        for (auto& w : wrap(fonts_.sans, raw, 15, briefRect().size.x - 28.f, kind == 2)) brief_.push_back({w, kind});
    }
}

void Terminal::recheck()
{
    const Challenge& c = cur();
    std::string code = ed().text();
    if (c.lang == Lang::Html) doc_ = html::parse(code);
    if (c.live)
    {
        auto r = c.evaluate(code);
        states_.assign(r.size(), 0);
        for (size_t i = 0; i < r.size(); ++i) states_[i] = r[i] ? 1 : 2;
    }
    else if (ran_)
    {
        ran_ = false;
        states_.assign(c.checks.size(), 0);
    }
}

void Terminal::run()
{
    const Challenge& c = cur();
    auto r = c.evaluate(ed().text());
    states_.assign(r.size(), 0);
    size_t pass = 0;
    std::string firstFail;
    for (size_t i = 0; i < r.size(); ++i)
    {
        states_[i] = r[i] ? 1 : 2;
        if (r[i]) ++pass;
        else if (firstFail.empty()) firstFail = c.checks[i].label;
    }
    ran_ = true;
    if (pass == r.size())
    {
        if (!prog_.done[track_][cur_])
        {
            int xp = xpFor(c, prog_.hints[track_][cur_]);
            prog_.done[track_][cur_] = true;
            prog_.xp[track_] += xp;
            prog_.save();
            completion_ = Completion{track_, cur_, xp};
            modal_ = true;
            modalT_ = 0.f;
            modalXp_ = xp;
            say("ALL REQUIREMENTS MET!", pal::good);
        }
        else
            say("All requirements met! (Already repaired - practice run, no new XP.)", pal::good);
    }
    else
        say(std::to_string(pass) + " of " + std::to_string(r.size()) + " requirements met. Next: " + firstFail, pal::bad);
}

void Terminal::hint()
{
    int& h = prog_.hints[track_][cur_];
    if (h < static_cast<int>(cur().hints.size()))
    {
        ++h;
        prog_.save();
        say("Hint " + std::to_string(h) + " revealed (-10% XP each, minimum 50%).", pal::warn);
    }
    else
        say("No more hints - you can do this! Re-read the requirements.", pal::dim);
}

void Terminal::autoSolve()
{
    if (mode_ != Mode::Work) return;
    ed().setText(cur().reference);
    recheck();
    run();
}

void Terminal::closeModalNext()
{
    modal_ = false;
    if (cur_ + 1 < PER_TRACK)
        openChallenge(cur_ + 1);
    else
        open(track_);
}

bool Terminal::handle(const sf::Event& e)
{
    using K = sf::Keyboard::Key;

    if (modal_)
    {
        if (const auto* k = e.getIf<sf::Event::KeyPressed>())
        {
            if (k->code == K::Enter) closeModalNext();
            else if (k->code == K::Escape) open(track_);
        }
        else if (const auto* m = e.getIf<sf::Event::MouseButtonPressed>())
        {
            sf::Vector2f p(static_cast<float>(m->position.x), static_cast<float>(m->position.y));
            if (modalNext().hit(p)) closeModalNext();
            else if (modalBack().hit(p)) open(track_);
        }
        return false;
    }

    if (mode_ == Mode::List)
    {
        if (const auto* k = e.getIf<sf::Event::KeyPressed>())
        {
            switch (k->code)
            {
            case K::Escape: return true;
            case K::Up: sel_ = (sel_ + PER_TRACK - 1) % PER_TRACK; break;
            case K::Down: sel_ = (sel_ + 1) % PER_TRACK; break;
            case K::Left: switchTrack(-1); break;
            case K::Right:
            case K::Tab: switchTrack(1); break;
            case K::Enter:
                if (prog_.unlocked(track_, sel_)) openChallenge(sel_);
                break;
            default: break;
            }
        }
        else if (const auto* m = e.getIf<sf::Event::MouseButtonPressed>())
        {
            sf::Vector2f p(static_cast<float>(m->position.x), static_cast<float>(m->position.y));
            for (int i = 0; i < TRACK_COUNT; ++i)
                if (tabRect(i).contains(p)) open(static_cast<Track>(i));
            for (int i = 0; i < PER_TRACK; ++i)
                if (rowRect(i).contains(p))
                {
                    sel_ = i;
                    if (prog_.unlocked(track_, i)) openChallenge(i);
                }
        }
        return false;
    }

    // ---- work mode
    if (const auto* k = e.getIf<sf::Event::KeyPressed>())
    {
        if (k->code == K::Escape)
        {
            open(track_);
            return false;
        }
        if (k->code == K::F1) { hint(); return false; }
        if (k->code == K::F5 || (k->control && k->code == K::Enter)) { run(); return false; }
        if (k->control && k->code == K::C)
            say(ed().hasSelection() ? "Selection copied to clipboard! Paste it anywhere with Ctrl+V." : "Code copied to clipboard! Paste it anywhere with Ctrl+V.", pal::good);
        else if (k->control && k->code == K::A)
            say("Selected all code. Press Ctrl+C to copy it.", pal::dim);
        ed().onKey(*k);
    }
    else if (const auto* t = e.getIf<sf::Event::TextEntered>())
        ed().onText(t->unicode);
    else if (const auto* m = e.getIf<sf::Event::MouseButtonPressed>())
    {
        sf::Vector2f p(static_cast<float>(m->position.x), static_cast<float>(m->position.y));
        if (copyBtn().hit(p))
        {
            ed().copyAll();
            say("Code copied to clipboard! Paste it anywhere with Ctrl+V.", pal::good);
        }
        else if (runBtn().hit(p)) run();
        else if (hintBtn().hit(p)) hint();
        else if (backBtn().hit(p)) open(track_);
        else if (editorRect().contains(p)) ed().onClick(p, editorRect());
    }
    else if (const auto* w = e.getIf<sf::Event::MouseWheelScrolled>())
    {
        if (editorRect().contains(mouse_)) ed().onWheel(w->delta);
    }
    if (ed().takeChanged()) recheck();
    return false;
}

void Terminal::update(float dt)
{
    time_ += dt;
    modalT_ += dt;
}

// ------------------------------------------------------------------ drawing

void Terminal::panel(sf::RenderTarget& t, sf::FloatRect r, const std::string& title, sf::Color accent)
{
    rect(t, r, pal::panel, pal::border, 2.f);
    rect(t, r.position.x, r.position.y, 4.f, r.size.y, withAlpha(accent, 200));
    if (!title.empty()) text(t, fonts_.sans, title, r.position.x + 14.f, r.position.y + 6.f, 12, accent, Bold);
}

void Terminal::drawTitle(sf::RenderTarget& t, const std::string& left, const std::string& right)
{
    rect(t, 0.f, 0.f, W, 50.f, rgb(14, 17, 28));
    rect(t, 0.f, 49.f, W, 2.f, withAlpha(info(track_).color, 180));
    text(t, fonts_.mono, left, 18.f, 13.f, 20, info(track_).color, Bold);
    float rw = textWidth(fonts_.sans, right, 15);
    text(t, fonts_.sans, right, W - 18.f - rw, 15.f, 15, pal::text);
}

void Terminal::draw(sf::RenderTarget& t)
{
    rect(t, 0.f, 0.f, W, H, pal::bg);
    for (int i = 0; i < 18; ++i) rect(t, 0.f, static_cast<float>(i) * 40.f, W, 1.f, rgb(255, 255, 255, 5));
    if (mode_ == Mode::List) drawList(t);
    else drawWork(t);
    if (modal_) drawModal(t);
}

void Terminal::drawList(sf::RenderTarget& t)
{
    // track tabs
    for (int i = 0; i < TRACK_COUNT; ++i)
    {
        Track tr = static_cast<Track>(i);
        sf::FloatRect r = tabRect(i);
        bool on = tr == track_;
        bool hover = r.contains(mouse_);
        sf::Color c = info(tr).color;
        rect(t, r, withAlpha(c, on ? 70 : (hover ? 40 : 18)), withAlpha(c, on ? 255 : 110), on ? 3.f : 2.f);
        text(t, fonts_.sans, info(tr).name, r.position.x + 12.f, r.position.y + 9.f, 18, on ? rgb(255, 255, 255) : c, Bold);
        std::string prog = std::to_string(prog_.doneCount(tr)) + "/" + std::to_string(PER_TRACK);
        text(t, fonts_.mono, prog, r.position.x + r.size.x - 12.f - textWidth(fonts_.mono, prog, 16), r.position.y + 11.f, 16, prog_.trackComplete(tr) ? pal::good : pal::dim);
    }
    text(t, fonts_.sans, "Tab / Left / Right: switch track   -   Up / Down: choose   -   Enter: open   -   Esc: leave terminal", 18.f, 62.f, 14, pal::dim);

    text(t, fonts_.mono, std::string(coreName(track_)) + " > MISSIONS", 18.f, 84.f, 20, info(track_).color, Bold);
    text(t, fonts_.sans, info(track_).tagline, 18.f, 110.f, 14, pal::dim);

    for (int i = 0; i < PER_TRACK; ++i)
    {
        const Challenge& c = challenges(track_)[static_cast<size_t>(i)];
        sf::FloatRect r = rowRect(i);
        bool done = prog_.done[track_][i];
        bool open = prog_.unlocked(track_, i);
        bool selected = i == sel_;
        sf::Color tc = info(track_).color;
        rect(t, r, selected ? pal::panelHi : pal::panel, selected ? tc : pal::border, selected ? 3.f : 2.f);
        // number badge
        sf::Color badge = done ? pal::good : (open ? tc : pal::dim);
        circle(t, r.position.x + 40.f, r.position.y + 45.f, 24.f, withAlpha(badge, 40), badge, 3.f);
        if (done)
        {
            line(t, {r.position.x + 30.f, r.position.y + 45.f}, {r.position.x + 37.f, r.position.y + 53.f}, 4.f, pal::good);
            line(t, {r.position.x + 37.f, r.position.y + 53.f}, {r.position.x + 52.f, r.position.y + 36.f}, 4.f, pal::good);
        }
        else
            textCentered(t, fonts_.mono, open ? std::to_string(i + 1) : "-", r.position.x + 40.f, r.position.y + 30.f, 26, badge, Bold);

        text(t, fonts_.sans, c.title, r.position.x + 84.f, r.position.y + 12.f, 22, open ? pal::text : pal::dim, Bold);
        text(t, fonts_.sans, c.topic, r.position.x + 84.f, r.position.y + 44.f, 15, pal::dim);
        std::string status = done ? "REPAIRED" : (open ? "AVAILABLE" : "LOCKED - finish the previous mission");
        text(t, fonts_.sans, status, r.position.x + 84.f, r.position.y + 64.f, 13, done ? pal::good : (open ? tc : pal::dim), Bold);
        // mode tag + xp
        sf::Color mc = modeColor(c.mode);
        sf::FloatRect tag({r.position.x + r.size.x - 130.f, r.position.y + 12.f}, {110.f, 26.f});
        rect(t, tag, withAlpha(mc, 30), mc, 2.f);
        textCentered(t, fonts_.mono, c.mode, tag.position.x + tag.size.x / 2.f, tag.position.y + 3.f, 16, mc, Bold);
        std::string xp = (done ? std::to_string(xpFor(c, prog_.hints[track_][i])) : std::to_string(c.xp)) + " XP";
        text(t, fonts_.mono, xp, r.position.x + r.size.x - 20.f - textWidth(fonts_.mono, xp, 16), r.position.y + 52.f, 16, pal::warn);
    }

    // right side: learning ladder + station status
    sf::FloatRect side({760.f, 132.f}, {504.f, 490.f});
    panel(t, side, "HOW THE MISSIONS WORK", info(track_).color);
    float y = side.position.y + 34.f;
    const char* steps[5] = {"LEARN  - a guided example", "LEARN  - build it step by step", "PRACTICE - fewer hints", "DEBUG  - fix broken code", "BUILD  - requirements only"};
    for (int i = 0; i < 5; ++i)
    {
        sf::Color c = modeColor(challenges(track_)[static_cast<size_t>(i)].mode);
        rect(t, side.position.x + 20.f + static_cast<float>(i) * 22.f, y, 18.f, 18.f, prog_.done[track_][i] ? c : withAlpha(c, 60), c, 2.f);
        text(t, fonts_.sans, std::to_string(i + 1) + ". " + steps[i], side.position.x + 140.f, y - 2.f, 15, pal::text);
        y += 26.f;
    }
    y += 12.f;
    text(t, fonts_.sans, "Learn -> Practice -> Debug -> Apply -> Build", side.position.x + 20.f, y, 15, pal::accent, Bold);
    y += 34.f;
    text(t, fonts_.sans, std::string("Repairs: ") + info(track_).station, side.position.x + 20.f, y, 17, info(track_).color, Bold);
    y += 26.f;
    float frac = static_cast<float>(prog_.doneCount(track_)) / PER_TRACK;
    rect(t, side.position.x + 20.f, y, 464.f, 16.f, rgb(10, 12, 20), pal::border, 2.f);
    rect(t, side.position.x + 22.f, y + 2.f, 460.f * frac, 12.f, info(track_).color);
    y += 30.f;
    std::string xpLine = "Track XP: " + std::to_string(prog_.xp[track_]) + "     Overall: LV " + std::to_string(prog_.level()) + " (" + prog_.rank() + ")";
    text(t, fonts_.sans, xpLine, side.position.x + 20.f, y, 15, pal::warn);
    y += 34.f;
    std::string note = track_ == HTML ? "HTML is MARKUP, not a programming language. You'll see the page you're building update live in a preview - and later, JavaScript will bring it to life."
                                      : "Requirements tell you exactly what a correct solution must do. Early missions show the pattern; later ones only give you the goal.";
    int ly = 0;
    for (auto& l : wrap(fonts_.sans, note, 14, 464.f)) text(t, fonts_.sans, l, side.position.x + 20.f, y + static_cast<float>(ly++) * 19.f, 14, pal::dim);
}

void Terminal::drawWork(sf::RenderTarget& t)
{
    const Challenge& c = cur();
    sf::Color tc = info(track_).color;
    drawTitle(t, std::string(coreName(track_)) + " > " + std::to_string(cur_ + 1) + ". " + c.title,
              std::string("[") + c.mode + "]   " + c.topic + "   -   " + std::to_string(xpFor(c, prog_.hints[track_][cur_])) + " XP");

    // brief
    panel(t, briefRect(), "MISSION BRIEFING", tc);
    float y = briefRect().position.y + 26.f;
    float maxY = briefRect().position.y + briefRect().size.y - 12.f;
    for (auto& b : brief_)
    {
        if (y + 18.f > maxY) break;
        if (b.kind == 1)
        {
            rect(t, briefRect().position.x + 14.f, y - 1.f, briefRect().size.x - 28.f, 19.f, rgb(10, 13, 24));
            text(t, fonts_.mono, b.text, briefRect().position.x + 18.f, y, 14, pal::accent);
            y += 19.f;
        }
        else
        {
            text(t, fonts_.sans, b.text, briefRect().position.x + 14.f, y, 15, b.kind == 2 ? pal::warn : pal::text, b.kind == 2 ? Bold : 0);
            y += 20.f;
        }
    }

    ed().draw(t, fonts_, editorRect(), !modal_, time_);
    text(t, fonts_.sans, "EDITOR  -  Ctrl+Z undo  -  Ctrl+C copy  -  Ctrl+V paste  -  Ctrl+A select all  -  Shift+arrows select", editorRect().position.x + 6.f, editorRect().position.y - 15.f, 11, pal::dim);

    // right column
    sf::FloatRect rr = rightRect();
    float ry = rr.position.y;
    if (c.lang == Lang::Html)
    {
        text(t, fonts_.sans, "LIVE PREVIEW", rr.position.x, ry - 1.f, 12, tc, Bold);
        sf::FloatRect pr({rr.position.x, ry + 16.f}, {rr.size.x, 228.f});
        html::render(t, fonts_, doc_, pr);
        ry = pr.position.y + pr.size.y + 8.f;
        // parser notes
        int nErr = static_cast<int>(doc_.errors.size());
        float nh = 26.f + static_cast<float>(std::min(nErr, 3)) * 17.f + (nErr > 3 ? 16.f : 0.f);
        if (nErr == 0) nh = 26.f;
        sf::FloatRect nr({rr.position.x, ry}, {rr.size.x, nh});
        panel(t, nr, "PARSER NOTES", nErr ? pal::bad : pal::good);
        if (nErr == 0)
            text(t, fonts_.sans, "No structural problems found.", nr.position.x + 150.f, nr.position.y + 4.f, 13, pal::good);
        for (int i = 0; i < std::min(nErr, 3); ++i)
        {
            std::string e = doc_.errors[static_cast<size_t>(i)];
            while (textWidth(fonts_.sans, e, 13) > nr.size.x - 30.f) e.pop_back();
            text(t, fonts_.sans, e, nr.position.x + 14.f, nr.position.y + 24.f + static_cast<float>(i) * 17.f, 13, pal::bad);
        }
        if (nErr > 3) text(t, fonts_.sans, "... and " + std::to_string(nErr - 3) + " more", nr.position.x + 14.f, nr.position.y + 24.f + 51.f, 13, pal::dim);
        ry += nh + 8.f;
    }

    // requirements
    {
        std::vector<std::vector<std::string>> labels;
        float h = 32.f;
        for (auto& ck : c.checks)
        {
            labels.push_back(wrap(fonts_.sans, ck.label, 14, rr.size.x - 62.f));
            h += 8.f + 18.f * static_cast<float>(labels.back().size());
        }
        sf::FloatRect qr({rr.position.x, ry}, {rr.size.x, h});
        panel(t, qr, c.live ? "REQUIREMENTS (live)" : "REQUIREMENTS (checked when you press RUN)", tc);
        float qy = qr.position.y + 30.f;
        for (size_t i = 0; i < labels.size(); ++i)
        {
            int s = i < states_.size() ? states_[i] : 0;
            sf::Color sc = s == 1 ? pal::good : (s == 2 ? pal::bad : pal::dim);
            float cx = qr.position.x + 26.f, cy = qy + 9.f;
            circle(t, cx, cy, 9.f, withAlpha(sc, s ? 50 : 15), sc, 2.f);
            if (s == 1)
            {
                line(t, {cx - 4.f, cy}, {cx - 1.f, cy + 4.f}, 2.5f, sc);
                line(t, {cx - 1.f, cy + 4.f}, {cx + 5.f, cy - 4.f}, 2.5f, sc);
            }
            else if (s == 2)
            {
                line(t, {cx - 4.f, cy - 4.f}, {cx + 4.f, cy + 4.f}, 2.5f, sc);
                line(t, {cx + 4.f, cy - 4.f}, {cx - 4.f, cy + 4.f}, 2.5f, sc);
            }
            for (size_t l = 0; l < labels[i].size(); ++l)
                text(t, fonts_.sans, labels[i][l], qr.position.x + 46.f, qy + static_cast<float>(l) * 18.f, 14, s == 1 ? pal::text : (s == 2 ? rgb(255, 170, 175) : pal::dim));
            qy += 8.f + 18.f * static_cast<float>(labels[i].size());
        }
        ry += h + 8.f;
    }

    // cross-check (non-HTML) and hint
    float bottom = rr.position.y + rr.size.y;
    if (c.lang != Lang::Html && !c.compare.empty())
    {
        std::vector<std::string> lines;
        for (auto& raw : splitLines(c.compare))
            for (auto& w : wrap(fonts_.mono, raw, 12, rr.size.x - 28.f)) lines.push_back(w);
        // mono wrap uses sans metrics via wrap(); good enough for short notes
        float h = 30.f + 16.f * static_cast<float>(lines.size());
        if (ry + h < bottom - 70.f)
        {
            sf::FloatRect cr({rr.position.x, ry}, {rr.size.x, h});
            panel(t, cr, "CROSS-CHECK: the same idea in other technologies", pal::accent);
            for (size_t i = 0; i < lines.size(); ++i) text(t, fonts_.mono, lines[i], cr.position.x + 14.f, cr.position.y + 28.f + static_cast<float>(i) * 16.f, 12, pal::dim);
            ry += h + 8.f;
        }
    }
    {
        int h = prog_.hints[track_][cur_];
        sf::FloatRect hr({rr.position.x, ry}, {rr.size.x, std::max(40.f, bottom - ry)});
        if (hr.size.y > 150.f) hr.size.y = 150.f;
        panel(t, hr, h ? "HINT " + std::to_string(h) + " OF 3" : "HINTS", pal::warn);
        std::string msg = h ? c.hints[static_cast<size_t>(h - 1)] : "Stuck? Press F1 for a hint. Each hint costs 10% of the XP (never below 50%).";
        float hy = hr.position.y + 28.f;
        for (auto& raw : splitLines(msg))
            for (auto& w : wrap(fonts_.sans, raw, 14, rr.size.x - 28.f))
            {
                if (hy + 18.f > hr.position.y + hr.size.y) break;
                text(t, fonts_.sans, w, hr.position.x + 14.f, hy, 14, h ? pal::text : pal::dim);
                hy += 18.f;
            }
    }

    // bottom strip: message + buttons
    rect(t, 16.f, 660.f, 700.f, 48.f, pal::panel, pal::border, 2.f);
    {
        auto lines = wrap(fonts_.sans, message_, 15, 676.f);
        for (size_t i = 0; i < lines.size() && i < 2; ++i) text(t, fonts_.sans, lines[i], 28.f, 664.f + static_cast<float>(i) * 20.f, 15, msgColor_, Bold);
    }
    copyBtn().draw(t, fonts_, mouse_);
    runBtn().draw(t, fonts_, mouse_);
    hintBtn().draw(t, fonts_, mouse_);
    backBtn().draw(t, fonts_, mouse_);
}

void Terminal::drawModal(sf::RenderTarget& t)
{
    rect(t, 0.f, 0.f, W, H, rgb(0, 0, 0, 175));
    sf::Color tc = info(track_).color;
    sf::FloatRect box({150.f, 60.f}, {980.f, 540.f});
    rect(t, box, rgb(14, 18, 30), tc, 3.f);
    bool trackDone = prog_.trackComplete(track_);
    float pulse = 0.5f + 0.5f * std::sin(modalT_ * 6.f);
    textCentered(t, fonts_.mono, trackDone ? "TRACK COMPLETE" : "SYSTEM REPAIRED", 640.f, 74.f, 34, mix(tc, rgb(255, 255, 255), pulse * 0.5f), Bold);
    textCentered(t, fonts_.sans, "+" + std::to_string(modalXp_) + " XP     LV " + std::to_string(prog_.level()) + "  " + prog_.rank(), 640.f, 118.f, 18, pal::warn, Bold);

    sf::FloatRect view({190.f, 156.f}, {900.f, 260.f});
    worldView_(t, track_, view);
    rect(t, view, sf::Color::Transparent, tc, 3.f);

    const Challenge& c = challenges(track_)[static_cast<size_t>(cur_)];
    float y = 428.f;
    for (auto& l : wrap(fonts_.sans, c.success, 19, 880.f))
    {
        textCentered(t, fonts_.sans, l, 640.f, y, 19, pal::text);
        y += 26.f;
    }
    if (prog_.allComplete())
        textCentered(t, fonts_.sans, "All four cores are online! Walk to the central Boot Console and press E to restore the system.", 640.f, y + 4.f, 16, pal::good, Bold);
    else if (trackDone)
        textCentered(t, fonts_.sans, std::string(info(track_).station) + " fully restored. Switch to another track to repair the rest of the Boot Sector.", 640.f, y + 4.f, 16, pal::good, Bold);
    modalNext().draw(t, fonts_, mouse_);
    modalBack().draw(t, fonts_, mouse_);
}
