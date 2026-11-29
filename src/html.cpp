#include "html.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace {

std::string to_lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string collapse_ws(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    bool prev_space = false;
    for (char c : s) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!prev_space) {
                out.push_back(' ');
                prev_space = true;
            }
        } else {
            out.push_back(c);
            prev_space = false;
        }
    }
    return trim(out);
}

void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string decode_entities(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            size_t semi = s.find(';', i + 1);
            if (semi != std::string::npos && semi - i <= 10) {
                std::string ent = s.substr(i + 1, semi - i - 1);
                if (ent == "amp") { out.push_back('&'); i = semi; continue; }
                if (ent == "lt") { out.push_back('<'); i = semi; continue; }
                if (ent == "gt") { out.push_back('>'); i = semi; continue; }
                if (ent == "quot") { out.push_back('"'); i = semi; continue; }
                if (ent == "apos" || ent == "#39") { out.push_back('\''); i = semi; continue; }
                if (ent == "nbsp") { out.push_back(' '); i = semi; continue; }
                if (ent == "mdash") { out += "-"; i = semi; continue; }
                if (ent == "ndash") { out += "-"; i = semi; continue; }
                if (ent == "raquo") { out += ">>"; i = semi; continue; }
                if (ent == "laquo") { out += "<<"; i = semi; continue; }
                if (!ent.empty() && ent[0] == '#') {
                    uint32_t cp = 0;
                    try {
                        if (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X')) {
                            cp = static_cast<uint32_t>(std::stoul(ent.substr(2), nullptr, 16));
                        } else {
                            cp = static_cast<uint32_t>(std::stoul(ent.substr(1), nullptr, 10));
                        }
                        if (cp > 0 && cp <= 0x10FFFF) {
                            append_utf8(out, cp);
                            i = semi;
                            continue;
                        }
                    } catch (...) {
                    }
                }
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string get_attr(const std::string& tag_body, const std::string& attr_name) {
    std::string lower = to_lower(tag_body);
    std::string needle = to_lower(attr_name);
    size_t pos = 0;
    while ((pos = lower.find(needle, pos)) != std::string::npos) {
        if (pos > 0 && !std::isspace(static_cast<unsigned char>(lower[pos - 1]))) {
            pos += needle.size();
            continue;
        }
        size_t eq = pos + needle.size();
        while (eq < tag_body.size() && std::isspace(static_cast<unsigned char>(tag_body[eq]))) ++eq;
        if (eq >= tag_body.size() || tag_body[eq] != '=') {
            pos += needle.size();
            continue;
        }
        ++eq;
        while (eq < tag_body.size() && std::isspace(static_cast<unsigned char>(tag_body[eq]))) ++eq;
        if (eq >= tag_body.size()) return "";

        char quote = tag_body[eq];
        if (quote == '"' || quote == '\'') {
            size_t end = tag_body.find(quote, eq + 1);
            if (end != std::string::npos) {
                return decode_entities(tag_body.substr(eq + 1, end - eq - 1));
            }
        } else {
            size_t end = eq;
            while (end < tag_body.size() && !std::isspace(static_cast<unsigned char>(tag_body[end]))) ++end;
            return decode_entities(tag_body.substr(eq, end - eq));
        }
        return "";
    }
    return "";
}

} // namespace

std::string url_encode(const std::string& value) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3);
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

std::string resolve_url(const std::string& base_url, const std::string& rel) {
    std::string r = trim(rel);
    if (r.empty()) return base_url;
    if (r.rfind("http://", 0) == 0 || r.rfind("https://", 0) == 0) return r;
    if (r.rfind("javascript:", 0) == 0 || r[0] == '#') return "";

    size_t scheme_end = base_url.find("://");
    if (scheme_end == std::string::npos) return r;
    std::string scheme = base_url.substr(0, scheme_end);

    if (r.rfind("//", 0) == 0) {
        return scheme + ":" + r;
    }

    size_t host_start = scheme_end + 3;
    size_t path_start = base_url.find('/', host_start);
    std::string origin = (path_start == std::string::npos) ? base_url : base_url.substr(0, path_start);

    if (r[0] == '/') {
        return origin + r;
    }

    if (r[0] == '?') {
        size_t q = base_url.find('?');
        std::string no_query = (q == std::string::npos) ? base_url : base_url.substr(0, q);
        return no_query + r;
    }

    std::string dir = origin + "/";
    if (path_start != std::string::npos) {
        size_t last_slash = base_url.rfind('/');
        if (last_slash >= path_start) {
            dir = base_url.substr(0, last_slash + 1);
        }
    }
    return dir + r;
}

ParsedPage parse_html(const std::string& html, const std::string& base_url) {
    ParsedPage page;
    page.base_url = base_url;

    bool in_script = false;
    bool in_style = false;
    bool in_title = false;
    bool in_heading = false;
    bool in_link = false;

    std::string current_href;
    std::string current_form_action;
    std::string text_buf;
    std::string link_buf;
    std::string title_buf;

    auto flush_text = [&](ItemKind kind) {
        std::string clean = collapse_ws(decode_entities(text_buf));
        text_buf.clear();
        if (!clean.empty()) {
            page.items.push_back({kind, clean, "", ""});
        }
    };

    auto flush_link = [&]() {
        std::string clean = collapse_ws(decode_entities(link_buf));
        link_buf.clear();
        if (!clean.empty() && !current_href.empty()) {
            page.items.push_back({ItemKind::Link, clean, current_href, ""});
        }
        current_href.clear();
        in_link = false;
    };

    size_t i = 0;
    while (i < html.size()) {
        if (html[i] == '<') {
            size_t close = html.find('>', i + 1);
            if (close == std::string::npos) break;

            std::string raw_tag = html.substr(i + 1, close - i - 1);
            i = close + 1;

            if (raw_tag.empty() || raw_tag[0] == '!') {
                continue;
            }

            bool is_closing = (raw_tag[0] == '/');
            std::string tag_content = is_closing ? raw_tag.substr(1) : raw_tag;
            size_t space_pos = tag_content.find_first_of(" \t\r\n/");
            std::string tag_name = to_lower(
                space_pos == std::string::npos ? tag_content : tag_content.substr(0, space_pos)
            );

            if (tag_name == "script") {
                in_script = !is_closing;
                continue;
            }
            if (tag_name == "style" || tag_name == "svg") {
                in_style = !is_closing;
                continue;
            }
            if (in_script || in_style) continue;

            if (tag_name == "title") {
                if (!is_closing) {
                    in_title = true;
                    title_buf.clear();
                } else {
                    in_title = false;
                    page.title = collapse_ws(decode_entities(title_buf));
                }
                continue;
            }

            if (tag_name == "form") {
                if (!is_closing) {
                    std::string action = get_attr(tag_content, "action");
                    current_form_action = action.empty() ? base_url : resolve_url(base_url, action);
                } else {
                    current_form_action.clear();
                }
                continue;
            }

            if (tag_name == "input" && !is_closing) {
                std::string type = to_lower(get_attr(tag_content, "type"));
                std::string name = get_attr(tag_content, "name");
                if ((type.empty() || type == "text" || type == "search") && !name.empty()) {
                    flush_text(in_heading ? ItemKind::Heading : ItemKind::Text);
                    std::string ph = get_attr(tag_content, "placeholder");
                    if (ph.empty()) ph = get_attr(tag_content, "aria-label");
                    if (ph.empty()) ph = "Search / Input (" + name + ")";
                    std::string action = current_form_action.empty() ? base_url : current_form_action;
                    page.items.push_back({ItemKind::SearchBox, "[Search: " + ph + "]", action, name});
                }
                continue;
            }

            if (tag_name == "a") {
                if (!is_closing) {
                    flush_text(in_heading ? ItemKind::Heading : ItemKind::Text);
                    std::string href = get_attr(tag_content, "href");
                    std::string resolved = resolve_url(base_url, href);
                    if (!resolved.empty()) {
                        in_link = true;
                        current_href = resolved;
                        link_buf.clear();
                    }
                } else if (in_link) {
                    flush_link();
                }
                continue;
            }

            if (tag_name == "h1" || tag_name == "h2" || tag_name == "h3") {
                if (!is_closing) {
                    flush_text(ItemKind::Text);
                    in_heading = true;
                } else {
                    flush_text(ItemKind::Heading);
                    in_heading = false;
                }
                continue;
            }

            if (tag_name == "hr") {
                flush_text(ItemKind::Text);
                page.items.push_back({ItemKind::Divider, "", "", ""});
                continue;
            }

            if (tag_name == "p" || tag_name == "div" || tag_name == "li" ||
                tag_name == "br" || tag_name == "tr") {
                if (in_link) {
                    link_buf.push_back(' ');
                } else {
                    flush_text(in_heading ? ItemKind::Heading : ItemKind::Text);
                }
                continue;
            }
        } else {
            size_t next_tag = html.find('<', i);
            std::string chunk = (next_tag == std::string::npos)
                ? html.substr(i)
                : html.substr(i, next_tag - i);
            i = (next_tag == std::string::npos) ? html.size() : next_tag;

            if (in_script || in_style) continue;
            if (in_title) {
                title_buf += chunk;
            } else if (in_link) {
                link_buf += chunk;
            } else {
                text_buf += chunk;
            }
        }
    }

    if (in_link) flush_link();
    flush_text(in_heading ? ItemKind::Heading : ItemKind::Text);

    return page;
}
