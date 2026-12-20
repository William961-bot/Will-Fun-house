#pragma once
// Tiny forgiving HTML parser + renderer used for the HTML track's live preview.
// The parser also reports mistakes (unclosed / mismatched tags) in plain language.
#include "common.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace html
{

struct Node
{
    std::string tag; // lower-case; "#root" for the document root
    std::vector<std::pair<std::string, std::string>> attrs;
    std::string text; // for text nodes
    bool isText = false;
    int line = 0;
    std::vector<std::unique_ptr<Node>> kids;

    const std::string* attr(const std::string& name) const;
};

struct Document
{
    std::unique_ptr<Node> root;
    std::vector<std::string> errors;
    std::string title;
};

Document parse(const std::string& src);

// Convenience for validators: list of structural problems (empty == well formed).
std::vector<std::string> errorsOf(const std::string& src);

// Draws a mini "browser" showing the page inside `area`.
void render(sf::RenderTarget& target, const ui::Fonts& fonts, const Document& doc,
            sf::FloatRect area);

} // namespace html
