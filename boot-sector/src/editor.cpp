#include "editor.hpp"

#include <cctype>
#include <set>

using namespace ui;

namespace
{
constexpr unsigned kFont = 17;
constexpr float kLine = 22.f;
constexpr float kGutter = 46.f;

const std::set<std::string> kKeywords = {
    "int", "float", "double", "char", "bool", "boolean", "void", "if", "else", "for", "while", "do", "return", "include",
    "using", "namespace", "std", "class", "struct", "public", "private", "protected", "const", "new", "delete", "auto",
    "string", "String", "vector", "true", "false", "nullptr", "null", "undefined", "this", "virtual", "override",
    "template", "typename", "switch", "case", "break", "continue", "static", "final", "extends", "implements",
    "interface", "import", "package", "let", "var", "function", "of", "in", "async", "await", "try", "catch", "throw",
    "throws", "cout", "endl", "cin", "System", "console", "document", "long", "short"};
} // namespace

void Editor::setText(const std::string& s)
{
    lines_.clear();
    std::string cur;
    for (char c : s)
    {
        if (c == '\r') continue;
        if (c == '\n')
        {
            lines_.push_back(cur);
            cur.clear();
        }
        else
            cur += c;
    }
    lines_.push_back(cur);
    row_ = static_cast<int>(lines_.size()) - 1;
    col_ = static_cast<int>(lines_.back().size());
    for (size_t r = 0; r < lines_.size(); ++r)
    {
        size_t p = lines_[r].find("@@");
        if (p != std::string::npos)
        {
            lines_[r].erase(p, 2);
            row_ = static_cast<int>(r);
            col_ = static_cast<int>(p);
            break;
        }
    }
    scrollRow_ = scrollCol_ = 0;
    selRow_ = -1;
    undo_.clear();
    changed_ = true;
    follow();
}

std::string Editor::text() const
{
    std::string out;
    for (size_t i = 0; i < lines_.size(); ++i)
    {
        out += lines_[i];
        if (i + 1 < lines_.size()) out += '\n';
    }
    return out;
}

void Editor::snapshot()
{
    undo_.push_back({lines_, row_, col_});
    if (undo_.size() > 200) undo_.erase(undo_.begin());
}

void Editor::undo()
{
    if (undo_.empty()) return;
    Snap s = undo_.back();
    undo_.pop_back();
    lines_ = s.lines;
    row_ = s.row;
    col_ = s.col;
    changed_ = true;
    follow();
}

void Editor::clampCursor()
{
    row_ = std::clamp(row_, 0, static_cast<int>(lines_.size()) - 1);
    col_ = std::clamp(col_, 0, static_cast<int>(lines_[static_cast<size_t>(row_)].size()));
}

void Editor::follow()
{
    clampCursor();
    if (row_ < scrollRow_) scrollRow_ = row_;
    if (row_ >= scrollRow_ + visRows_) scrollRow_ = row_ - visRows_ + 1;
    if (col_ < scrollCol_) scrollCol_ = col_;
    if (col_ >= scrollCol_ + visCols_) scrollCol_ = col_ - visCols_ + 1;
    scrollRow_ = std::max(0, scrollRow_);
    scrollCol_ = std::max(0, scrollCol_);
}

void Editor::insertText(const std::string& s)
{
    for (char c : s)
    {
        if (c == '\n')
            newline();
        else if (c == '\t')
        {
            lines_[static_cast<size_t>(row_)].insert(static_cast<size_t>(col_), "    ");
            col_ += 4;
        }
        else if (c >= 32 && c < 127)
        {
            lines_[static_cast<size_t>(row_)].insert(static_cast<size_t>(col_), 1, c);
            ++col_;
        }
    }
    changed_ = true;
    follow();
}

void Editor::newline()
{
    std::string& cur = lines_[static_cast<size_t>(row_)];
    std::string head = cur.substr(0, static_cast<size_t>(col_));
    std::string tail = cur.substr(static_cast<size_t>(col_));
    size_t ind = 0;
    while (ind < head.size() && head[ind] == ' ') ++ind;
    std::string indent(ind, ' ');
    if (!head.empty() && head.back() == '{') indent += "    ";
    cur = head;
    lines_.insert(lines_.begin() + row_ + 1, indent + tail);
    ++row_;
    col_ = static_cast<int>(indent.size());
}

void Editor::backspace()
{
    if (col_ > 0)
    {
        // delete a whole indent step when only spaces precede the cursor
        std::string& cur = lines_[static_cast<size_t>(row_)];
        bool onlySpaces = cur.find_first_not_of(' ') == std::string::npos || cur.find_first_not_of(' ') >= static_cast<size_t>(col_);
        int n = (onlySpaces && col_ % 4 == 0) ? 4 : 1;
        cur.erase(static_cast<size_t>(col_ - n), static_cast<size_t>(n));
        col_ -= n;
    }
    else if (row_ > 0)
    {
        col_ = static_cast<int>(lines_[static_cast<size_t>(row_ - 1)].size());
        lines_[static_cast<size_t>(row_ - 1)] += lines_[static_cast<size_t>(row_)];
        lines_.erase(lines_.begin() + row_);
        --row_;
    }
    changed_ = true;
}

void Editor::del()
{
    std::string& cur = lines_[static_cast<size_t>(row_)];
    if (col_ < static_cast<int>(cur.size()))
        cur.erase(static_cast<size_t>(col_), 1);
    else if (row_ + 1 < static_cast<int>(lines_.size()))
    {
        cur += lines_[static_cast<size_t>(row_ + 1)];
        lines_.erase(lines_.begin() + row_ + 1);
    }
    changed_ = true;
}

void Editor::onText(char32_t ch)
{
    if (ch < 32 || ch >= 127) return;
    snapshot();
    if (hasSelection()) eraseSelectionRaw();
    insertText(std::string(1, static_cast<char>(ch)));
}

void Editor::selRange(int& r0, int& c0, int& r1, int& c1) const
{
    r0 = selRow_;
    c0 = selCol_;
    r1 = row_;
    c1 = col_;
    if (r0 > r1 || (r0 == r1 && c0 > c1))
    {
        std::swap(r0, r1);
        std::swap(c0, c1);
    }
}

bool Editor::hasSelection() const { return selRow_ >= 0 && !(selRow_ == row_ && selCol_ == col_); }

std::string Editor::selectedText() const
{
    if (!hasSelection()) return {};
    int r0, c0, r1, c1;
    selRange(r0, c0, r1, c1);
    if (r0 == r1) return lines_[static_cast<size_t>(r0)].substr(static_cast<size_t>(c0), static_cast<size_t>(c1 - c0));
    std::string out = lines_[static_cast<size_t>(r0)].substr(static_cast<size_t>(c0));
    for (int r = r0 + 1; r < r1; ++r)
    {
        out += '\n';
        out += lines_[static_cast<size_t>(r)];
    }
    out += '\n';
    out += lines_[static_cast<size_t>(r1)].substr(0, static_cast<size_t>(c1));
    return out;
}

void Editor::eraseSelectionRaw()
{
    int r0, c0, r1, c1;
    selRange(r0, c0, r1, c1);
    if (r0 == r1)
        lines_[static_cast<size_t>(r0)].erase(static_cast<size_t>(c0), static_cast<size_t>(c1 - c0));
    else
    {
        std::string merged = lines_[static_cast<size_t>(r0)].substr(0, static_cast<size_t>(c0)) + lines_[static_cast<size_t>(r1)].substr(static_cast<size_t>(c1));
        lines_.erase(lines_.begin() + r0 + 1, lines_.begin() + r1 + 1);
        lines_[static_cast<size_t>(r0)] = merged;
    }
    row_ = r0;
    col_ = c0;
    selRow_ = -1;
    changed_ = true;
}

void Editor::selectAll()
{
    selRow_ = 0;
    selCol_ = 0;
    row_ = static_cast<int>(lines_.size()) - 1;
    col_ = static_cast<int>(lines_.back().size());
    follow();
}

void Editor::copyToClipboard() const { sf::Clipboard::setString(hasSelection() ? selectedText() : text()); }
void Editor::copyAll() const { sf::Clipboard::setString(text()); }

void Editor::onKey(const sf::Event::KeyPressed& k)
{
    using K = sf::Keyboard::Key;
    if (k.control)
    {
        if (k.code == K::Z) undo();
        else if (k.code == K::V)
        {
            snapshot();
            if (hasSelection()) eraseSelectionRaw();
            insertText(sf::Clipboard::getString().toAnsiString());
        }
        else if (k.code == K::C) copyToClipboard();
        else if (k.code == K::X && hasSelection())
        {
            snapshot();
            copyToClipboard();
            eraseSelectionRaw();
        }
        else if (k.code == K::A) selectAll();
        return;
    }

    // Shift extends (or starts) a selection from the cursor's position before it moves;
    // any other movement collapses whatever selection was active.
    switch (k.code)
    {
    case K::Left:
    case K::Right:
    case K::Up:
    case K::Down:
    case K::Home:
    case K::End:
    case K::PageUp:
    case K::PageDown:
        if (k.shift)
        {
            if (selRow_ < 0)
            {
                selRow_ = row_;
                selCol_ = col_;
            }
        }
        else
            selRow_ = -1;
        break;
    default: break;
    }

    switch (k.code)
    {
    case K::Left:
        if (col_ > 0) --col_;
        else if (row_ > 0)
        {
            --row_;
            col_ = static_cast<int>(lines_[static_cast<size_t>(row_)].size());
        }
        break;
    case K::Right:
        if (col_ < static_cast<int>(lines_[static_cast<size_t>(row_)].size())) ++col_;
        else if (row_ + 1 < static_cast<int>(lines_.size()))
        {
            ++row_;
            col_ = 0;
        }
        break;
    case K::Up: --row_; break;
    case K::Down: ++row_; break;
    case K::Home: col_ = 0; break;
    case K::End: col_ = static_cast<int>(lines_[static_cast<size_t>(row_)].size()); break;
    case K::PageUp: row_ -= visRows_; break;
    case K::PageDown: row_ += visRows_; break;
    case K::Enter:
        snapshot();
        if (hasSelection()) eraseSelectionRaw();
        newline();
        changed_ = true;
        break;
    case K::Backspace:
        snapshot();
        if (hasSelection()) eraseSelectionRaw();
        else backspace();
        break;
    case K::Delete:
        snapshot();
        if (hasSelection()) eraseSelectionRaw();
        else del();
        break;
    case K::Tab:
        snapshot();
        if (hasSelection()) eraseSelectionRaw();
        insertText("\t");
        break;
    default: return;
    }
    follow();
}

void Editor::onClick(sf::Vector2f p, sf::FloatRect area)
{
    selRow_ = -1;
    float x = p.x - area.position.x - kGutter - 6.f;
    float y = p.y - area.position.y - 6.f;
    row_ = scrollRow_ + static_cast<int>(std::floor(y / kLine));
    col_ = scrollCol_ + static_cast<int>(std::floor(x / charW_ + 0.5f));
    follow();
}

void Editor::onWheel(float delta)
{
    scrollRow_ = std::clamp(scrollRow_ - static_cast<int>(delta * 3), 0, std::max(0, static_cast<int>(lines_.size()) - visRows_));
}

std::vector<sf::Color> Editor::colorize(const std::string& ln) const
{
    const sf::Color cText = pal::text, cKw = rgb(120, 170, 255), cStr = rgb(140, 230, 150), cCom = rgb(100, 120, 110),
                    cNum = rgb(255, 170, 100), cPre = rgb(200, 140, 255), cTag = rgb(255, 120, 170);
    std::vector<sf::Color> col(ln.size(), cText);
    if (lang_ == Lang::Html)
    {
        bool inTag = false;
        char quote = 0;
        for (size_t i = 0; i < ln.size(); ++i)
        {
            char c = ln[i];
            if (!inTag)
            {
                if (ln.compare(i, 4, "<!--") == 0)
                {
                    for (size_t j = i; j < ln.size(); ++j) col[j] = cCom;
                    break;
                }
                if (c == '<')
                {
                    inTag = true;
                    col[i] = cTag;
                }
            }
            else if (quote)
            {
                col[i] = cStr;
                if (c == quote) quote = 0;
            }
            else if (c == '"' || c == '\'')
            {
                quote = c;
                col[i] = cStr;
            }
            else
            {
                col[i] = (c == '=') ? cText : cTag;
                if (c == '>') inTag = false;
            }
        }
        return col;
    }
    size_t i = 0;
    while (i < ln.size())
    {
        char c = ln[i];
        if (c == '/' && i + 1 < ln.size() && ln[i + 1] == '/')
        {
            for (size_t j = i; j < ln.size(); ++j) col[j] = cCom;
            break;
        }
        if (c == '#' && lang_ == Lang::Cpp)
        {
            for (size_t j = i; j < ln.size(); ++j) col[j] = cPre;
            break;
        }
        if (c == '"' || c == '\'' || c == '`')
        {
            size_t j = i + 1;
            while (j < ln.size() && ln[j] != c) j += (ln[j] == '\\') ? 2 : 1;
            for (size_t m = i; m <= j && m < ln.size(); ++m) col[m] = cStr;
            i = j + 1;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(c)))
        {
            size_t j = i;
            while (j < ln.size() && (std::isalnum(static_cast<unsigned char>(ln[j])) || ln[j] == '.')) ++j;
            for (size_t m = i; m < j; ++m) col[m] = cNum;
            i = j;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_')
        {
            size_t j = i;
            while (j < ln.size() && (std::isalnum(static_cast<unsigned char>(ln[j])) || ln[j] == '_')) ++j;
            if (kKeywords.count(ln.substr(i, j - i)))
                for (size_t m = i; m < j; ++m) col[m] = cKw;
            i = j;
            continue;
        }
        ++i;
    }
    return col;
}

void Editor::draw(sf::RenderTarget& t, const Fonts& f, sf::FloatRect area, bool focused, float time)
{
    charW_ = advance(f.mono, U'M', kFont);
    visRows_ = std::max(1, static_cast<int>((area.size.y - 12.f) / kLine));
    visCols_ = std::max(1, static_cast<int>((area.size.x - kGutter - 16.f) / charW_));
    follow();

    rect(t, area, rgb(12, 15, 26), focused ? pal::accent : pal::border, 2.f);
    rect(t, area.position.x + 2.f, area.position.y + 2.f, kGutter - 4.f, area.size.y - 4.f, rgb(17, 21, 35));

    bool sel = hasSelection();
    int selR0 = 0, selC0 = 0, selR1 = 0, selC1 = 0;
    if (sel) selRange(selR0, selC0, selR1, selC1);

    for (int r = 0; r < visRows_; ++r)
    {
        int idx = scrollRow_ + r;
        if (idx >= static_cast<int>(lines_.size())) break;
        float y = area.position.y + 6.f + static_cast<float>(r) * kLine;
        if (idx == row_ && focused) rect(t, area.position.x + kGutter, y, area.size.x - kGutter - 3.f, kLine, rgb(24, 30, 50));
        if (sel && idx >= selR0 && idx <= selR1)
        {
            int startCol = (idx == selR0) ? selC0 : 0;
            int endCol = (idx == selR1) ? selC1 : static_cast<int>(lines_[static_cast<size_t>(idx)].size()) + 1;
            int visStart = std::max(startCol, scrollCol_);
            int visEnd = std::min(endCol, scrollCol_ + visCols_);
            if (visEnd > visStart)
                rect(t, area.position.x + kGutter + 6.f + static_cast<float>(visStart - scrollCol_) * charW_, y,
                     static_cast<float>(visEnd - visStart) * charW_, kLine, withAlpha(pal::accent, 80));
        }
        ui::text(t, f.mono, std::to_string(idx + 1), area.position.x + kGutter - 8.f - charW_ * static_cast<float>(std::to_string(idx + 1).size()), y + 1.f, 14,
             idx == row_ ? pal::accent : pal::dim);

        const std::string& ln = lines_[static_cast<size_t>(idx)];
        if (static_cast<int>(ln.size()) <= scrollCol_) continue;
        std::vector<sf::Color> cols = colorize(ln);
        size_t end = std::min(ln.size(), static_cast<size_t>(scrollCol_ + visCols_));
        size_t i = static_cast<size_t>(scrollCol_);
        while (i < end)
        {
            size_t j = i;
            while (j < end && cols[j] == cols[i]) ++j;
            ui::text(t, f.mono, ln.substr(i, j - i), area.position.x + kGutter + 6.f + static_cast<float>(i - static_cast<size_t>(scrollCol_)) * charW_, y, kFont, cols[i]);
            i = j;
        }
    }

    if (focused && std::fmod(time, 1.0f) < 0.6f)
    {
        float cx = area.position.x + kGutter + 6.f + static_cast<float>(col_ - scrollCol_) * charW_;
        float cy = area.position.y + 6.f + static_cast<float>(row_ - scrollRow_) * kLine;
        rect(t, cx, cy + 1.f, 2.f, kLine - 2.f, pal::accent);
    }
    if (static_cast<int>(lines_.size()) > visRows_)
    {
        float frac = static_cast<float>(visRows_) / static_cast<float>(lines_.size());
        float top = static_cast<float>(scrollRow_) / static_cast<float>(lines_.size());
        rect(t, area.position.x + area.size.x - 7.f, area.position.y + 4.f + top * (area.size.y - 8.f), 4.f, frac * (area.size.y - 8.f), rgb(70, 82, 120));
    }
}
