#pragma once

#include <string>
#include <vector>

enum class ItemKind {
    Heading,
    Text,
    Link,
    SearchBox,
    Divider
};

struct PageItem {
    ItemKind kind = ItemKind::Text;
    std::string text;
    std::string href;       // for Link or form action for SearchBox
    std::string param_name; // for SearchBox (e.g. "q")
};

struct ParsedPage {
    std::string title;
    std::string base_url;
    std::vector<PageItem> items;
};

ParsedPage parse_html(const std::string& html, const std::string& base_url);
std::string resolve_url(const std::string& base_url, const std::string& rel);
std::string url_encode(const std::string& value);
