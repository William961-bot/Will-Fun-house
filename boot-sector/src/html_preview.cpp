#include "html_preview.hpp"

#include <cctype>
#include <set>

namespace html
{

using namespace ui;

namespace
{

const std::set<std::string> kVoid = {"br", "hr", "img", "input", "meta", "link", "area", "base", "col", "source", "wbr"};
const std::set<std::string> kOptionalClose = {"p", "li", "dt", "dd", "tr", "td", "th", "tbody", "thead", "tfoot", "option"};
const std::set<std::string> kSkip = {"head", "title", "script", "style", "meta", "link", "template"};
const std::set<std::string> kSemantic = {"header", "nav", "main", "section", "article", "footer", "aside", "form"};
const std::set<std::string> kBlock = {
    "html", "body", "div", "p", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "li", "table", "tr",
    "pre", "blockquote", "figure", "figcaption", "hr", "fieldset", "details", "summary", "address",
    "dl", "dt", "dd", "legend", "header", "nav", "main", "section", "article", "footer", "aside", "form"};
const std::set<std::string> kClosesP = {
    "p", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "div", "table", "section", "article",
    "header", "footer", "nav", "main", "aside", "form", "pre", "blockquote", "hr", "fieldset"};

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string decode(const std::string& s)
{
    static const std::pair<const char*, const char*> ent[] = {
        {"&lt;", "<"}, {"&gt;", ">"}, {"&amp;", "&"}, {"&quot;", "\""}, {"&nbsp;", " "}, {"&apos;", "'"}};
    std::string out = s;
    for (auto& e : ent)
    {
        size_t p = 0;
        std::string from = e.first;
        while ((p = out.find(from, p)) != std::string::npos)
        {
            out.replace(p, from.size(), e.second);
            p += 1;
        }
    }
    return out;
}

} // namespace

const std::string* Node::attr(const std::string& name) const
{
    for (auto& a : attrs)
        if (a.first == name) return &a.second;
    return nullptr;
}

Document parse(const std::string& src)
{
    Document doc;
    doc.root = std::make_unique<Node>();
    doc.root->tag = "#root";
    std::vector<Node*> st{doc.root.get()};

    const size_t n = src.size();
    std::vector<int> lineAt(n + 1, 1);
    for (size_t k = 0; k < n; ++k) lineAt[k + 1] = lineAt[k] + (src[k] == '\n' ? 1 : 0);

    auto err = [&](int line, const std::string& m) { doc.errors.push_back("Line " + std::to_string(line) + ": " + m); };
    std::string textBuf;
    int textLine = 1;
    auto flushText = [&]()
    {
        if (!textBuf.empty())
        {
            auto nd = std::make_unique<Node>();
            nd->isText = true;
            nd->text = decode(textBuf);
            nd->line = textLine;
            st.back()->kids.push_back(std::move(nd));
            textBuf.clear();
        }
    };
    auto closeTag = [&](const std::string& name, int ln)
    {
        int k = -1;
        for (int s = static_cast<int>(st.size()) - 1; s >= 1; --s)
            if (st[s]->tag == name)
            {
                k = s;
                break;
            }
        if (k < 0)
        {
            err(ln, "</" + name + "> has no matching <" + name + "> before it");
            return;
        }
        for (int s = static_cast<int>(st.size()) - 1; s > k; --s)
            if (!kOptionalClose.count(st[s]->tag))
                err(st[s]->line, "<" + st[s]->tag + "> is not closed before </" + name + ">");
        st.resize(static_cast<size_t>(k));
    };

    size_t i = 0;
    while (i < n)
    {
        char c = src[i];
        if (c == '<' && src.compare(i, 4, "<!--") == 0)
        {
            flushText();
            size_t e = src.find("-->", i + 4);
            if (e == std::string::npos)
            {
                err(lineAt[i], "comment <!-- is never closed with -->");
                i = n;
            }
            else
                i = e + 3;
            continue;
        }
        if (c == '<' && i + 1 < n && src[i + 1] == '!')
        {
            flushText();
            size_t e = src.find('>', i);
            i = (e == std::string::npos) ? n : e + 1;
            continue;
        }
        if (c == '<' && i + 1 < n && src[i + 1] == '/')
        {
            flushText();
            size_t e = src.find('>', i);
            if (e == std::string::npos)
            {
                err(lineAt[i], "closing tag is missing its >");
                break;
            }
            std::string name;
            for (size_t j = i + 2; j < e && !std::isspace(static_cast<unsigned char>(src[j])); ++j) name += src[j];
            closeTag(lower(name), lineAt[i]);
            i = e + 1;
            continue;
        }
        if (c == '<' && i + 1 < n && std::isalpha(static_cast<unsigned char>(src[i + 1])))
        {
            flushText();
            int ln = lineAt[i];
            size_t j = i + 1;
            std::string name;
            while (j < n && (std::isalnum(static_cast<unsigned char>(src[j])) || src[j] == '-'))
                name += static_cast<char>(std::tolower(static_cast<unsigned char>(src[j++])));
            std::vector<std::pair<std::string, std::string>> attrs;
            bool selfClose = false, closed = false;
            while (j < n)
            {
                while (j < n && std::isspace(static_cast<unsigned char>(src[j]))) ++j;
                if (j >= n) break;
                if (src[j] == '>')
                {
                    ++j;
                    closed = true;
                    break;
                }
                if (src[j] == '/')
                {
                    if (j + 1 < n && src[j + 1] == '>')
                    {
                        selfClose = true;
                        closed = true;
                        j += 2;
                        break;
                    }
                    ++j;
                    continue;
                }
                if (src[j] == '<') break; // malformed: next tag starts before this one ended
                std::string an;
                while (j < n && !std::isspace(static_cast<unsigned char>(src[j])) && src[j] != '=' && src[j] != '>' &&
                       src[j] != '/' && src[j] != '<')
                    an += static_cast<char>(std::tolower(static_cast<unsigned char>(src[j++])));
                if (an.empty())
                {
                    ++j;
                    continue;
                }
                while (j < n && std::isspace(static_cast<unsigned char>(src[j]))) ++j;
                std::string av;
                if (j < n && src[j] == '=')
                {
                    ++j;
                    while (j < n && std::isspace(static_cast<unsigned char>(src[j]))) ++j;
                    if (j < n && (src[j] == '"' || src[j] == '\''))
                    {
                        char q = src[j++];
                        size_t e = src.find(q, j);
                        if (e == std::string::npos)
                        {
                            err(ln, "a quote in <" + name + "> is never closed");
                            av = src.substr(j);
                            j = n;
                        }
                        else
                        {
                            av = src.substr(j, e - j);
                            j = e + 1;
                        }
                    }
                    else
                        while (j < n && !std::isspace(static_cast<unsigned char>(src[j])) && src[j] != '>') av += src[j++];
                }
                attrs.emplace_back(an, av);
            }
            if (!closed) err(ln, "<" + name + "> is missing its closing >");
            i = j;

            // implied end tags (p, li, td...) so beginner markup still renders sensibly
            if (kClosesP.count(name) && st.back()->tag == "p") st.pop_back();
            if (name == "li" && st.back()->tag == "li") st.pop_back();
            if (name == "tr")
                while (st.back()->tag == "td" || st.back()->tag == "th" || st.back()->tag == "tr") st.pop_back();
            if (name == "td" || name == "th")
                while (st.back()->tag == "td" || st.back()->tag == "th") st.pop_back();

            if (name == "script" || name == "style")
            {
                size_t e = src.find("</" + name, i);
                if (e == std::string::npos)
                {
                    err(ln, "<" + name + "> is never closed");
                    i = n;
                }
                else
                {
                    size_t g = src.find('>', e);
                    i = (g == std::string::npos) ? n : g + 1;
                }
                continue;
            }

            auto nd = std::make_unique<Node>();
            nd->tag = name;
            nd->attrs = std::move(attrs);
            nd->line = ln;
            Node* raw = nd.get();
            st.back()->kids.push_back(std::move(nd));
            if (!selfClose && !kVoid.count(name)) st.push_back(raw);
            continue;
        }
        if (textBuf.empty()) textLine = lineAt[i];
        textBuf += c;
        ++i;
    }
    flushText();
    for (int s = static_cast<int>(st.size()) - 1; s >= 1; --s)
        if (!kOptionalClose.count(st[s]->tag)) err(st[s]->line, "<" + st[s]->tag + "> is never closed");

    // title
    std::vector<const Node*> stack{doc.root.get()};
    while (!stack.empty())
    {
        const Node* nd = stack.back();
        stack.pop_back();
        if (nd->tag == "title")
        {
            for (auto& k : nd->kids)
                if (k->isText) doc.title += k->text;
            break;
        }
        for (auto& k : nd->kids) stack.push_back(k.get());
    }
    return doc;
}

std::vector<std::string> errorsOf(const std::string& src)
{
    return parse(src).errors;
}

// ---------------------------------------------------------------- rendering

namespace
{

struct Style
{
    float size = 15.f;
    bool bold = false, italic = false, underline = false;
    sf::Color color = rgb(28, 30, 40);
};

struct Item
{
    enum Kind { Word, Button, Input, Img, Break } kind = Word;
    std::string text;
    Style st;
    float w = 0.f, h = 0.f, gap = 0.f;
    bool hi = false, bad = false, check = false;
};

std::string innerText(const Node& n)
{
    std::string out;
    for (auto& k : n.kids)
    {
        if (k->isText)
            out += k->text;
        else
            out += innerText(*k);
    }
    // collapse whitespace
    std::string r;
    bool sp = false;
    for (char c : out)
    {
        if (std::isspace(static_cast<unsigned char>(c)))
            sp = true;
        else
        {
            if (sp && !r.empty()) r += ' ';
            sp = false;
            r += c;
        }
    }
    return r;
}

class Renderer
{
public:
    Renderer(sf::RenderTarget& t, const Fonts& f) : t_(t), f_(f) {}
    float y = 8.f;

    void run(const Node& root, float w)
    {
        children(root, 10.f, w - 20.f, Style{});
        flush(10.f, w - 20.f);
    }

private:
    sf::RenderTarget& t_;
    const Fonts& f_;
    std::vector<Item> pend_;
    std::vector<std::pair<bool, int>> lists_;

    float wordW(const std::string& s, const Style& st) const { return textWidth(f_.sans, s, static_cast<unsigned>(st.size), st.bold); }

    void addWords(const std::string& s, const Style& st)
    {
        std::string w;
        auto push = [&]()
        {
            if (w.empty()) return;
            Item it;
            it.kind = Item::Word;
            it.text = w;
            it.st = st;
            it.w = wordW(w, st);
            it.h = st.size * 1.35f;
            it.gap = st.size * 0.28f;
            pend_.push_back(it);
            w.clear();
        };
        for (char c : s)
        {
            if (std::isspace(static_cast<unsigned char>(c)))
                push();
            else
                w += c;
        }
        push();
    }

    void inlineNode(const Node& n, Style st)
    {
        const std::string& tg = n.tag;
        if (kSkip.count(tg)) return;
        if (tg == "br")
        {
            Item it;
            it.kind = Item::Break;
            it.h = st.size * 1.35f;
            pend_.push_back(it);
            return;
        }
        if (tg == "button")
        {
            Item it;
            it.kind = Item::Button;
            it.text = innerText(n);
            it.st = st;
            it.w = wordW(it.text, st) + 24.f;
            it.h = st.size + 14.f;
            it.gap = 6.f;
            const std::string* id = n.attr("id");
            it.hi = id && *id == "powerButton";
            pend_.push_back(it);
            return;
        }
        if (tg == "input")
        {
            Item it;
            it.kind = Item::Input;
            const std::string* ty = n.attr("type");
            const std::string* ph = n.attr("placeholder");
            const std::string* va = n.attr("value");
            std::string type = ty ? lower(*ty) : "text";
            it.st = st;
            it.gap = 6.f;
            if (type == "checkbox" || type == "radio")
            {
                it.check = true;
                it.w = it.h = 16.f;
            }
            else if (type == "submit" || type == "button")
            {
                it.kind = Item::Button;
                it.text = va ? *va : "Submit";
                it.w = wordW(it.text, st) + 24.f;
                it.h = st.size + 14.f;
            }
            else
            {
                it.text = va ? *va : (ph ? *ph : "");
                it.hi = !va && ph; // placeholder style
                it.w = 160.f;
                it.h = 26.f;
            }
            pend_.push_back(it);
            return;
        }
        if (tg == "img")
        {
            Item it;
            it.kind = Item::Img;
            const std::string* alt = n.attr("alt");
            it.text = alt ? *alt : "";
            it.bad = !alt;
            it.st = st;
            it.w = 110.f;
            it.h = 66.f;
            it.gap = 6.f;
            pend_.push_back(it);
            return;
        }
        if (tg == "a")
        {
            st.color = rgb(30, 90, 220);
            st.underline = true;
        }
        else if (tg == "b" || tg == "strong")
            st.bold = true;
        else if (tg == "i" || tg == "em" || tg == "cite")
            st.italic = true;
        else if (tg == "code")
            st.color = rgb(170, 40, 90);
        else if (tg == "small")
            st.size *= 0.85f;
        for (auto& k : n.kids)
        {
            if (k->isText)
                addWords(k->text, st);
            else
                inlineNode(*k, st);
        }
    }

    void children(const Node& n, float x, float w, Style st)
    {
        for (auto& k : n.kids)
        {
            if (k->isText)
            {
                addWords(k->text, st);
                continue;
            }
            if (kSkip.count(k->tag)) continue;
            if (kBlock.count(k->tag))
            {
                flush(x, w);
                block(*k, x, w, st);
            }
            else
                inlineNode(*k, st);
        }
    }

    void block(const Node& n, float x, float w, Style st)
    {
        const std::string& tg = n.tag;
        if (tg.size() == 2 && tg[0] == 'h' && tg[1] >= '1' && tg[1] <= '6')
        {
            static const float sizes[] = {32, 26, 21, 18, 16, 14};
            st.size = sizes[tg[1] - '1'];
            st.bold = true;
            y += 8.f;
            children(n, x, w, st);
            flush(x, w);
            y += 6.f;
        }
        else if (tg == "p")
        {
            y += 3.f;
            children(n, x, w, st);
            flush(x, w);
            y += 5.f;
        }
        else if (tg == "ul" || tg == "ol")
        {
            y += 3.f;
            lists_.push_back({tg == "ol", 0});
            children(n, x, w, st);
            flush(x, w);
            lists_.pop_back();
            y += 4.f;
        }
        else if (tg == "li")
        {
            bool ordered = !lists_.empty() && lists_.back().first;
            int num = lists_.empty() ? 0 : ++lists_.back().second;
            float y0 = y;
            children(n, x + 28.f, w - 28.f, st);
            flush(x + 28.f, w - 28.f);
            if (ordered)
                text(t_, f_.sans, std::to_string(num) + ".", x + 6.f, y0 + 2.f, static_cast<unsigned>(st.size), st.color);
            else
                circle(t_, x + 12.f, y0 + st.size * 0.72f, 3.2f, st.color);
            y += 1.f;
        }
        else if (tg == "hr")
        {
            y += 6.f;
            rect(t_, x, y, w, 1.5f, rgb(170, 175, 190));
            y += 8.f;
        }
        else if (tg == "table")
            table(n, x, w, st);
        else if (kSemantic.count(tg))
        {
            float y0 = y;
            y += 15.f;
            children(n, x + 8.f, w - 16.f, st);
            flush(x + 8.f, w - 16.f);
            y += 6.f;
            rect(t_, x, y0, w, y - y0, sf::Color::Transparent, rgb(110, 130, 210), 1.5f);
            text(t_, f_.mono, "<" + tg + ">", x + 5.f, y0 + 1.f, 11, rgb(90, 110, 200));
            y += 4.f;
        }
        else
        {
            children(n, x, w, st);
            flush(x, w);
        }
    }

    void collectRows(const Node& n, std::vector<const Node*>& rows) const
    {
        for (auto& k : n.kids)
        {
            if (k->isText) continue;
            if (k->tag == "tr")
                rows.push_back(k.get());
            else if (k->tag == "thead" || k->tag == "tbody" || k->tag == "tfoot")
                collectRows(*k, rows);
        }
    }

    void table(const Node& n, float x, float w, const Style& st)
    {
        std::vector<const Node*> rows;
        collectRows(n, rows);
        size_t cols = 1;
        for (auto* r : rows)
        {
            size_t c = 0;
            for (auto& k : r->kids)
                if (!k->isText && (k->tag == "td" || k->tag == "th")) ++c;
            cols = std::max(cols, c);
        }
        float cw = w / static_cast<float>(cols);
        y += 4.f;
        for (auto* r : rows)
        {
            std::vector<std::pair<std::vector<std::string>, bool>> cells;
            size_t maxLines = 1;
            for (auto& k : r->kids)
            {
                if (k->isText || (k->tag != "td" && k->tag != "th")) continue;
                bool th = k->tag == "th";
                auto lines = wrap(f_.sans, innerText(*k), static_cast<unsigned>(st.size), cw - 12.f, th);
                maxLines = std::max(maxLines, lines.size());
                cells.push_back({lines, th});
            }
            float rh = static_cast<float>(maxLines) * st.size * 1.35f + 8.f;
            for (size_t c = 0; c < cells.size(); ++c)
            {
                float cx = x + static_cast<float>(c) * cw;
                rect(t_, cx, y, cw, rh, cells[c].second ? rgb(228, 232, 245) : rgb(255, 255, 255), rgb(150, 155, 175), 1.f);
                for (size_t l = 0; l < cells[c].first.size(); ++l)
                    text(t_, f_.sans, cells[c].first[l], cx + 6.f, y + 4.f + static_cast<float>(l) * st.size * 1.35f,
                         static_cast<unsigned>(st.size), st.color, cells[c].second ? Bold : 0);
            }
            y += rh;
        }
        y += 6.f;
    }

    void flush(float x, float w)
    {
        size_t i = 0;
        while (i < pend_.size())
        {
            float used = 0.f, lh = 0.f;
            size_t k = i;
            bool broke = false;
            while (k < pend_.size())
            {
                Item& it = pend_[k];
                if (it.kind == Item::Break)
                {
                    lh = std::max(lh, it.h);
                    ++k;
                    broke = true;
                    break;
                }
                if (used + it.w > w && k > i) break;
                used += it.w + it.gap;
                lh = std::max(lh, it.h);
                ++k;
            }
            (void)broke;
            float cx = x;
            for (size_t m = i; m < k; ++m)
            {
                Item& it = pend_[m];
                float top = y + (lh - it.h) / 2.f;
                unsigned sz = static_cast<unsigned>(it.st.size);
                switch (it.kind)
                {
                case Item::Word:
                {
                    std::uint32_t style = (it.st.bold ? Bold : 0) | (it.st.italic ? Italic : 0) | (it.st.underline ? Underline : 0);
                    text(t_, f_.sans, it.text, cx, top, sz, it.st.color, style);
                    break;
                }
                case Item::Button:
                {
                    sf::Color fill = it.hi ? rgb(60, 200, 130) : rgb(232, 234, 240);
                    rect(t_, cx, top, it.w, it.h, fill, it.hi ? rgb(20, 120, 70) : rgb(110, 115, 130), 1.5f);
                    textCentered(t_, f_.sans, it.text, cx + it.w / 2.f, top + 6.f, sz, rgb(25, 28, 38));
                    break;
                }
                case Item::Input:
                    if (it.check)
                        rect(t_, cx, top, 16.f, 16.f, rgb(255, 255, 255), rgb(100, 105, 120), 1.5f);
                    else
                    {
                        rect(t_, cx, top, it.w, it.h, rgb(255, 255, 255), rgb(120, 125, 140), 1.5f);
                        text(t_, f_.sans, it.text, cx + 6.f, top + 3.f, sz, it.hi ? rgb(150, 155, 170) : rgb(30, 30, 40));
                    }
                    break;
                case Item::Img:
                    rect(t_, cx, top, it.w, it.h, rgb(205, 212, 228), rgb(140, 150, 175), 1.5f);
                    line(t_, {cx, top}, {cx + it.w, top + it.h}, 1.f, rgb(170, 180, 205));
                    line(t_, {cx + it.w, top}, {cx, top + it.h}, 1.f, rgb(170, 180, 205));
                    if (it.bad)
                        text(t_, f_.sans, "no alt text!", cx + 8.f, top + it.h / 2.f - 8.f, 13, rgb(200, 30, 50), Bold);
                    else
                    {
                        auto ls = wrap(f_.sans, it.text, 12, it.w - 10.f);
                        rect(t_, cx + 3.f, top + it.h - 20.f, it.w - 6.f, 17.f, rgb(255, 255, 255, 200));
                        text(t_, f_.sans, ls[0], cx + 6.f, top + it.h - 20.f, 12, rgb(40, 45, 60));
                    }
                    break;
                case Item::Break:
                    break;
                }
                cx += it.w + it.gap;
            }
            y += lh;
            i = k;
        }
        pend_.clear();
    }
};

} // namespace

void render(sf::RenderTarget& t, const Fonts& fonts, const Document& doc, sf::FloatRect area)
{
    const float x = area.position.x, y = area.position.y, w = area.size.x, h = area.size.y;
    // browser chrome
    rect(t, x, y, w, 26.f, rgb(38, 42, 58));
    rect(t, x + 8.f, y + 4.f, 200.f, 22.f, rgb(238, 240, 246));
    std::string title = doc.title;
    while (!title.empty() && textWidth(fonts.sans, title, 12) > 176.f) title.pop_back();
    text(t, fonts.sans, title.empty() ? "(no title)" : title, x + 16.f, y + 6.f, 12, title.empty() ? rgb(140, 145, 160) : rgb(30, 32, 44));
    rect(t, x, y + 26.f, w, 22.f, rgb(56, 62, 84));
    rect(t, x + 8.f, y + 29.f, w - 16.f, 16.f, rgb(30, 34, 50));
    text(t, fonts.mono, "system://boot-sector/page.html", x + 14.f, y + 30.f, 11, rgb(140, 190, 240));

    sf::FloatRect content({x, y + 48.f}, {w, h - 48.f});
    rect(t, content, rgb(255, 255, 255));

    sf::Vector2u sz = t.getSize();
    sf::View view(sf::FloatRect({0.f, 0.f}, {content.size.x, content.size.y}));
    view.setViewport(sf::FloatRect({content.position.x / static_cast<float>(sz.x), content.position.y / static_cast<float>(sz.y)},
                                   {content.size.x / static_cast<float>(sz.x), content.size.y / static_cast<float>(sz.y)}));
    t.setView(view);
    Renderer r(t, fonts);
    r.run(*doc.root, content.size.x);
    if (r.y <= 20.f) text(t, fonts.sans, "(empty page - write some HTML!)", 12.f, 12.f, 14, rgb(150, 155, 170), Italic);
    t.setView(t.getDefaultView());
    rect(t, area, sf::Color::Transparent, rgb(80, 90, 130), 2.f);
}

} // namespace html
