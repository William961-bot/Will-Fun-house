#pragma once
// Multi-line code editor widget used by the in-game programming terminals.
#include "common.hpp"
#include "progress.hpp"

#include <string>
#include <vector>

class Editor
{
public:
    Editor() : lines_{""} {}

    // Text may contain a single "@@" marker that positions the cursor.
    void setText(const std::string& s);
    std::string text() const;
    void setLang(Lang l) { lang_ = l; }
    bool takeChanged()
    {
        bool c = changed_;
        changed_ = false;
        return c;
    }

    void onText(char32_t ch);
    void onKey(const sf::Event::KeyPressed& k);
    void onClick(sf::Vector2f p, sf::FloatRect area);
    void onWheel(float delta);
    void draw(sf::RenderTarget& t, const ui::Fonts& f, sf::FloatRect area, bool focused, float time);

    // Selection & clipboard.
    bool hasSelection() const;
    std::string selectedText() const;
    void selectAll();
    void copyToClipboard() const; // copies the selection, or the whole buffer if nothing is selected
    void copyAll() const;         // always copies the whole buffer (used by the COPY button)

private:
    struct Snap
    {
        std::vector<std::string> lines;
        int row, col;
    };

    std::vector<std::string> lines_;
    int row_ = 0, col_ = 0;
    int scrollRow_ = 0, scrollCol_ = 0;
    int visRows_ = 14, visCols_ = 60;
    float charW_ = 10.f;
    bool changed_ = false;
    Lang lang_ = Lang::Cpp;
    std::vector<Snap> undo_;
    int selRow_ = -1, selCol_ = -1; // selection anchor; selRow_ < 0 means no selection

    void snapshot();
    void undo();
    void insertText(const std::string& s);
    void newline();
    void backspace();
    void del();
    void clampCursor();
    void follow();
    void selRange(int& r0, int& c0, int& r1, int& c1) const;
    void eraseSelectionRaw();
    std::vector<sf::Color> colorize(const std::string& ln) const;
};
