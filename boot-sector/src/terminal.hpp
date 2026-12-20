#pragma once
// Full-screen programming terminal: mission list + code editor (+ live HTML preview).
#include "challenges.hpp"
#include "editor.hpp"
#include "html_preview.hpp"
#include "progress.hpp"

#include <functional>
#include <optional>

class Terminal
{
public:
    struct Completion
    {
        Track track;
        int index;
        int xp;
    };
    // Draws the world zoomed onto a station into the given pixel rect (for the "repaired" modal).
    using WorldView = std::function<void(sf::RenderTarget&, Track, sf::FloatRect)>;

    Terminal(Progress& p, const ui::Fonts& f, WorldView wv);

    void open(Track t, int challengeIndex = -1); // -1 => mission list
    bool handle(const sf::Event& e);             // returns true when the terminal wants to close
    void setMouse(sf::Vector2f m) { mouse_ = m; }
    void update(float dt);
    void draw(sf::RenderTarget& t);
    std::optional<Completion> takeCompletion()
    {
        auto c = completion_;
        completion_.reset();
        return c;
    }

    // Test hook (used by --shots): types the reference solution and presses RUN.
    void autoSolve();
    bool inWork() const { return mode_ == Mode::Work; }
    // Test hook: the current mission's editor text.
    std::string currentCode() const { return editors_[track_][cur_].text(); }

private:
    enum class Mode
    {
        List,
        Work
    };
    struct BriefLine
    {
        std::string text;
        int kind; // 0 text, 1 code, 2 mission
    };

    Progress& prog_;
    const ui::Fonts& fonts_;
    WorldView worldView_;
    Track track_ = CPP;
    Mode mode_ = Mode::List;
    int sel_ = 0, cur_ = 0;
    Editor editors_[TRACK_COUNT][PER_TRACK];
    bool editorInit_[TRACK_COUNT][PER_TRACK]{};
    std::vector<int> states_; // 0 unknown, 1 pass, 2 fail
    bool ran_ = false;
    std::string message_;
    sf::Color msgColor_ = ui::pal::dim;
    html::Document doc_;
    std::vector<BriefLine> brief_;
    bool modal_ = false;
    int modalXp_ = 0;
    float time_ = 0.f, modalT_ = 0.f;
    sf::Vector2f mouse_{};
    std::optional<Completion> completion_;

    // layout
    static sf::FloatRect briefRect();
    static sf::FloatRect editorRect();
    static sf::FloatRect rightRect();
    static sf::FloatRect tabRect(int i);
    static sf::FloatRect rowRect(int i);
    ui::Button copyBtn() const;
    ui::Button runBtn() const;
    ui::Button hintBtn() const;
    ui::Button backBtn() const;
    ui::Button modalNext() const;
    ui::Button modalBack() const;

    const Challenge& cur() const { return challenges(track_)[static_cast<size_t>(cur_)]; }
    Editor& ed() { return editors_[track_][cur_]; }
    void openChallenge(int i);
    void switchTrack(int dir);
    void recheck();
    void run();
    void hint();
    void say(const std::string& m, sf::Color c)
    {
        message_ = m;
        msgColor_ = c;
    }
    void buildBrief();
    void closeModalNext();

    void drawTitle(sf::RenderTarget& t, const std::string& left, const std::string& right);
    void drawList(sf::RenderTarget& t);
    void drawWork(sf::RenderTarget& t);
    void drawModal(sf::RenderTarget& t);
    void panel(sf::RenderTarget& t, sf::FloatRect r, const std::string& title, sf::Color accent);
};
