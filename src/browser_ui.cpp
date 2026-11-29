#include "browser_ui.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#include "stb_image.h"

#include <algorithm>
#include <fstream>
#include <psp2/ctrl.h>
#include <sstream>

namespace {
constexpr int kScreenW = 960;
constexpr int kScreenH = 544;
constexpr int kTopBarH = 52;
constexpr int kBottomBarH = 28;
constexpr int kViewTop = kTopBarH;
constexpr int kViewBottom = kScreenH - kBottomBarH;
constexpr int kMarginX = 18;
constexpr int kMaxTextW = kScreenW - kMarginX * 2;

const char* kHomeUrl = "about:home";
const char* kGoogleSearchBase = "https://www.google.com/search?gbv=1";
const char* kDdgLiteBase = "https://lite.duckduckgo.com/lite/";

SDL_Texture* render_text_tex(SDL_Renderer* r, TTF_Font* font, const std::string& text, SDL_Color col, int& out_w, int& out_h) {
    if (text.empty() || !font) return nullptr;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), col);
    if (!surf) return nullptr;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(r, surf);
    out_w = surf->w;
    out_h = surf->h;
    SDL_FreeSurface(surf);
    return tex;
}

std::vector<std::string> wrap_text(TTF_Font* font, const std::string& text, int max_w) {
    std::vector<std::string> out;
    if (text.empty()) return out;

    std::istringstream iss(text);
    std::string word;
    std::string line;

    while (iss >> word) {
        std::string candidate = line.empty() ? word : (line + " " + word);
        int w = 0, h = 0;
        TTF_SizeUTF8(font, candidate.c_str(), &w, &h);
        if (w > max_w && !line.empty()) {
            out.push_back(line);
            line = word;
        } else {
            line = candidate;
        }
    }
    if (!line.empty()) {
        out.push_back(line);
    }
    return out;
}
} // namespace

BrowserUI::~BrowserUI() {
    clear_layout();
    if (proxy_tex_) SDL_DestroyTexture(proxy_tex_);
    if (font_regular_) TTF_CloseFont(font_regular_);
    if (font_heading_) TTF_CloseFont(font_heading_);
    if (font_small_) TTF_CloseFont(font_small_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    TTF_Quit();
    SDL_Quit();
}

bool BrowserUI::init() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        return false;
    }
    if (TTF_Init() != 0) {
        return false;
    }

    window_ = SDL_CreateWindow("VitaBrowser", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, kScreenW, kScreenH, 0);
    if (!window_) return false;

    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer_) return false;

    font_regular_ = TTF_OpenFont("app0:/data/font.ttf", 18);
    font_heading_ = TTF_OpenFont("app0:/data/font.ttf", 22);
    font_small_   = TTF_OpenFont("app0:/data/font.ttf", 14);
    if (!font_regular_ || !font_heading_ || !font_small_) {
        return false;
    }

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    load_saved_proxy();

    if (!net_.init()) {
        status_text_ = "Network init failed";
    } else {
        navigate(kHomeUrl, true);
    }
    return true;
}

void BrowserUI::clear_layout() {
    for (auto& line : lines_) {
        if (line.tex) SDL_DestroyTexture(line.tex);
    }
    lines_.clear();
    content_height_ = 0;
    selected_item_ = -1;
}

void BrowserUI::rebuild_layout() {
    clear_layout();

    int y = 12;
    for (int idx = 0; idx < static_cast<int>(page_.items.size()); ++idx) {
        const auto& item = page_.items[idx];
        if (item.kind == ItemKind::Divider) {
            y += 10;
            continue;
        }

        TTF_Font* f = (item.kind == ItemKind::Heading) ? font_heading_ : font_regular_;
        SDL_Color col{230, 234, 240, 255};
        if (item.kind == ItemKind::Heading) col = {255, 255, 255, 255};
        else if (item.kind == ItemKind::Link) col = {100, 180, 255, 255};
        else if (item.kind == ItemKind::SearchBox) col = {140, 235, 160, 255};

        auto wrapped = wrap_text(f, item.text, kMaxTextW);
        for (const auto& wline : wrapped) {
            int tw = 0, th = 0;
            SDL_Texture* tex = render_text_tex(renderer_, f, wline, col, tw, th);
            if (tex) {
                RenderedLine rl;
                rl.tex = tex;
                rl.x = kMarginX;
                rl.y = y;
                rl.w = tw;
                rl.h = th;
                rl.kind = item.kind;
                if (item.kind == ItemKind::Link || item.kind == ItemKind::SearchBox) {
                    rl.item_index = idx;
                    if (selected_item_ == -1) selected_item_ = idx;
                }
                lines_.push_back(rl);
                y += th + 4;
            }
        }
        y += (item.kind == ItemKind::Heading) ? 10 : 6;
    }

    content_height_ = y + 20;
    scroll_y_ = 0;
}

void BrowserUI::load_saved_proxy() {
    std::ifstream f("ux0:/data/VitaBrowser_proxy.txt");
    if (f.is_open()) {
        std::getline(f, saved_proxy_addr_);
        while (!saved_proxy_addr_.empty() &&
               (saved_proxy_addr_.back() == '\r' || saved_proxy_addr_.back() == '\n' || saved_proxy_addr_.back() == ' ')) {
            saved_proxy_addr_.pop_back();
        }
    }
}

void BrowserUI::save_proxy(const std::string& addr) {
    saved_proxy_addr_ = addr;
    std::ofstream f("ux0:/data/VitaBrowser_proxy.txt", std::ios::trunc);
    if (f.is_open()) {
        f << addr;
    }
}

void BrowserUI::connect_proxy(std::string addr) {
    if (addr.empty()) return;
    if (addr.rfind("http://", 0) == 0) addr = addr.substr(7);
    if (addr.find(':') == std::string::npos) addr += ":8080";
    save_proxy(addr);
    proxy_base_ = "http://" + addr;

    status_text_ = "Connecting to " + proxy_base_ + " ...";
    render();

    HttpResponse ping = net_.fetch(proxy_base_ + "/ping");
    if (!ping.ok()) {
        proxy_mode_ = false;
        status_text_ = "Proxy error: " + (ping.error.empty() ? std::to_string(ping.status_code) : ping.error);
        return;
    }

    proxy_mode_ = true;
    current_url_ = "Proxy: " + addr;
    refresh_proxy_shot();
}

void BrowserUI::refresh_proxy_shot() {
    if (!proxy_mode_) return;
    HttpResponse res = net_.fetch(proxy_base_ + "/shot");
    if (!res.ok() || res.body.empty()) {
        status_text_ = "Proxy shot failed";
        return;
    }

    int w = 0, h = 0, ch = 0;
    unsigned char* pixels = stbi_load_from_memory(
        reinterpret_cast<const unsigned char*>(res.body.data()),
        static_cast<int>(res.body.size()),
        &w, &h, &ch, 4
    );
    if (!pixels) {
        status_text_ = "JPEG decode failed";
        return;
    }

    if (proxy_tex_) {
        SDL_DestroyTexture(proxy_tex_);
        proxy_tex_ = nullptr;
    }
    proxy_tex_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (proxy_tex_) {
        SDL_UpdateTexture(proxy_tex_, nullptr, pixels, w * 4);
    }
    stbi_image_free(pixels);
    status_text_ = "Proxy OK (" + std::to_string(w) + "x" + std::to_string(h) + ") | X:Refresh Sq:Home";
}

void BrowserUI::navigate(std::string url, bool push_history) {
    if (url.empty()) return;
    if (url.rfind("proxy:", 0) == 0) {
        connect_proxy(url.substr(6));
        return;
    }
    if (proxy_mode_ && url != "about:home") {
        net_.fetch(proxy_base_ + "/open?url=" + url_encode(url));
        current_url_ = url;
        refresh_proxy_shot();
        return;
    }

    proxy_mode_ = false;
    current_url_ = url;

    if (url == "about:home") {
        if (push_history) {
            if (history_pos_ + 1 < static_cast<int>(history_.size())) {
                history_.resize(history_pos_ + 1);
            }
            history_.push_back(current_url_);
            history_pos_ = static_cast<int>(history_.size()) - 1;
        }
        page_ = ParsedPage{};
        page_.title = "Home";
        page_.base_url = "about:home";
        page_.items.push_back({ItemKind::Heading, "VitaBrowser - Start Page", "", ""});
        if (saved_proxy_addr_.empty()) {
            page_.items.push_back({ItemKind::Link, "[Connect Android Proxy]", "about:proxy_prompt", ""});
        } else {
            page_.items.push_back({ItemKind::Link, "[Connect Android Proxy: " + saved_proxy_addr_ + "]", "about:proxy_connect", ""});
            page_.items.push_back({ItemKind::Link, "[Change Proxy IP]", "about:proxy_prompt", ""});
        }
        page_.items.push_back({ItemKind::Divider, "", "", ""});
        page_.items.push_back({ItemKind::SearchBox, "[Search Google (Basic HTML)]", kGoogleSearchBase, "q"});
        page_.items.push_back({ItemKind::SearchBox, "[Search DuckDuckGo Lite]", kDdgLiteBase, "q"});
        page_.items.push_back({ItemKind::Divider, "", "", ""});
        page_.items.push_back({ItemKind::Link, "Wikipedia (RU)", "https://ru.m.wikipedia.org/", ""});
        page_.items.push_back({ItemKind::Link, "Wikipedia (EN)", "https://en.m.wikipedia.org/", ""});
        page_.items.push_back({ItemKind::Link, "Google Search (PS Vita)", "https://www.google.com/search?gbv=1&q=ps+vita", ""});
        page_.items.push_back({ItemKind::Link, "Example.com (TLS Test)", "https://example.com/", ""});
        status_text_ = "Home";
        rebuild_layout();
        return;
    }

    status_text_ = "Loading " + url + " ...";
    render(); // show loading status immediately

    HttpResponse res = net_.fetch(url);
    if (!res.error.empty()) {
        page_ = ParsedPage{};
        page_.title = "Connection Error";
        page_.base_url = url;
        page_.items.push_back({ItemKind::Heading, "Failed to load page", "", ""});
        page_.items.push_back({ItemKind::Text, "URL: " + url, "", ""});
        page_.items.push_back({ItemKind::Text, "Error: " + res.error, "", ""});
        page_.items.push_back({ItemKind::Link, "[Back to Home]", kHomeUrl, ""});
        status_text_ = "Error: " + res.error;
        rebuild_layout();
        return;
    }

    current_url_ = res.effective_url.empty() ? url : res.effective_url;
    if (push_history) {
        if (history_pos_ + 1 < static_cast<int>(history_.size())) {
            history_.resize(history_pos_ + 1);
        }
        history_.push_back(current_url_);
        history_pos_ = static_cast<int>(history_.size()) - 1;
    }

    page_ = parse_html(res.body, current_url_);
    if (page_.items.empty()) {
        page_.items.push_back({ItemKind::Text, "(Page rendered no readable text)", "", ""});
    }

    status_text_ = "HTTP " + std::to_string(res.status_code) +
                   (res.tls_unverified ? " [TLS]" : "") +
                   (page_.title.empty() ? "" : (" - " + page_.title));
    rebuild_layout();
}

void BrowserUI::go_back() {
    if (proxy_mode_) {
        net_.fetch(proxy_base_ + "/back");
        refresh_proxy_shot();
        return;
    }
    if (history_pos_ > 0) {
        --history_pos_;
        navigate(history_[history_pos_], false);
    }
}

void BrowserUI::go_forward() {
    if (proxy_mode_) {
        net_.fetch(proxy_base_ + "/forward");
        refresh_proxy_shot();
        return;
    }
    if (history_pos_ + 1 < static_cast<int>(history_.size())) {
        ++history_pos_;
        navigate(history_[history_pos_], false);
    }
}

void BrowserUI::scroll_by(int dy) {
    int max_scroll = std::max(0, content_height_ - (kViewBottom - kViewTop));
    scroll_y_ = std::clamp(scroll_y_ + dy, 0, max_scroll);
}

void BrowserUI::select_next_interactive(int dir) {
    if (page_.items.empty()) return;
    int n = static_cast<int>(page_.items.size());
    int cur = (selected_item_ < 0) ? (dir > 0 ? -1 : n) : selected_item_;

    for (int step = 1; step <= n; ++step) {
        int idx = (cur + dir * step + n) % n;
        if (page_.items[idx].kind == ItemKind::Link ||
            page_.items[idx].kind == ItemKind::SearchBox) {
            selected_item_ = idx;
            for (const auto& rl : lines_) {
                if (rl.item_index == idx) {
                    int view_h = kViewBottom - kViewTop;
                    if (rl.y < scroll_y_ + 20) {
                        scroll_y_ = std::max(0, rl.y - 40);
                    } else if (rl.y + rl.h > scroll_y_ + view_h - 20) {
                        scroll_y_ = std::max(0, rl.y + rl.h - view_h + 40);
                    }
                    break;
                }
            }
            return;
        }
    }
}

void BrowserUI::activate_selected() {
    if (selected_item_ < 0 || selected_item_ >= static_cast<int>(page_.items.size())) return;
    const auto& item = page_.items[selected_item_];
    if (item.kind == ItemKind::Link) {
        if (item.href == "about:proxy_connect") {
            connect_proxy(saved_proxy_addr_);
        } else if (item.href == "about:proxy_prompt") {
            start_text_input(InputMode::ProxyIp, "");
        } else {
            navigate(item.href, true);
        }
    } else if (item.kind == ItemKind::SearchBox) {
        active_search_item_ = item;
        start_text_input(InputMode::SearchForm, "");
    }
}

void BrowserUI::start_text_input(InputMode mode, const std::string& /*initial_text*/) {
    input_mode_ = mode;
    input_buffer_.clear();
    SDL_StartTextInput();
}

void BrowserUI::stop_text_input(bool submit) {
    SDL_StopTextInput();
    InputMode mode = input_mode_;
    std::string text = input_buffer_;
    input_mode_ = InputMode::None;
    input_buffer_.clear();

    if (!submit || text.empty()) return;

    if (mode == InputMode::UrlBar) {
        if (text.rfind("proxy:", 0) == 0) {
            connect_proxy(text.substr(6));
        } else if (text.find('.') == std::string::npos && text.find("://") == std::string::npos) {
            if (proxy_mode_) {
                navigate("https://www.google.com/search?q=" + url_encode(text), true);
            } else {
                navigate(std::string(kGoogleSearchBase) + "&q=" + url_encode(text), true);
            }
        } else {
            navigate(text, true);
        }
    } else if (mode == InputMode::ProxyIp) {
        connect_proxy(text);
    } else if (mode == InputMode::ProxyType) {
        net_.fetch(proxy_base_ + "/type?submit=1&text=" + url_encode(text));
        refresh_proxy_shot();
    } else if (mode == InputMode::SearchForm) {
        std::string sep = (active_search_item_.href.find('?') == std::string::npos) ? "?" : "&";
        std::string target = active_search_item_.href + sep +
                             url_encode(active_search_item_.param_name) + "=" + url_encode(text);
        navigate(target, true);
    }
}

void BrowserUI::handle_events(bool& running) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            running = false;
            return;
        }
        if (ev.type == SDL_TEXTINPUT && input_mode_ != InputMode::None) {
            input_buffer_ += ev.text.text;
        } else if (ev.type == SDL_KEYDOWN && input_mode_ != InputMode::None) {
            if (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER) {
                stop_text_input(true);
            } else if (ev.key.keysym.sym == SDLK_ESCAPE) {
                stop_text_input(false);
            } else if (ev.key.keysym.sym == SDLK_BACKSPACE && !input_buffer_.empty()) {
                input_buffer_.pop_back();
            }
        } else if (ev.type == SDL_FINGERDOWN && input_mode_ == InputMode::None) {
            float fx = ev.tfinger.x * kScreenW;
            float fy = ev.tfinger.y * kScreenH;
            touching_ = true;
            touch_moved_ = false;
            touch_start_x_ = fx;
            touch_start_y_ = fy;
            last_touch_y_ = fy;
        } else if (ev.type == SDL_FINGERMOTION && touching_) {
            float fy = ev.tfinger.y * kScreenH;
            float dy = last_touch_y_ - fy;
            if (std::abs(fy - touch_start_y_) > 8.0f) {
                touch_moved_ = true;
            }
            if (!proxy_mode_) {
                scroll_by(static_cast<int>(dy));
            }
            last_touch_y_ = fy;
        } else if (ev.type == SDL_FINGERUP && touching_) {
            touching_ = false;
            if (proxy_mode_ && touch_moved_) {
                int dy = static_cast<int>(touch_start_y_ - (ev.tfinger.y * kScreenH));
                net_.fetch(proxy_base_ + "/scroll?dy=" + std::to_string(dy));
                refresh_proxy_shot();
            } else if (!touch_moved_) {
                int tx = static_cast<int>(touch_start_x_);
                int ty = static_cast<int>(touch_start_y_);
                if (ty < kTopBarH) {
                    if (tx < 48) go_back();
                    else if (tx < 96) go_forward();
                    else if (tx < 144) {
                        if (proxy_mode_) {
                            net_.fetch(proxy_base_ + "/reload");
                            refresh_proxy_shot();
                        } else {
                            navigate(current_url_, false);
                        }
                    } else {
                        start_text_input(InputMode::UrlBar, proxy_mode_ ? "" : current_url_);
                    }
                } else if (ty >= kViewTop && ty < kViewBottom) {
                    if (proxy_mode_) {
                        net_.fetch(proxy_base_ + "/tap?x=" + std::to_string(tx) + "&y=" + std::to_string(ty - kViewTop));
                        refresh_proxy_shot();
                    } else {
                        int doc_y = ty - kViewTop + scroll_y_;
                        for (const auto& rl : lines_) {
                            if (rl.item_index >= 0 &&
                                doc_y >= rl.y - 4 && doc_y <= rl.y + rl.h + 4) {
                                selected_item_ = rl.item_index;
                                activate_selected();
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
}

void BrowserUI::handle_vita_pad(bool& running) {
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(0, &pad, 1);

    uint32_t pressed = pad.buttons & ~prev_buttons_;
    prev_buttons_ = pad.buttons;

    if (pressed & SCE_CTRL_START) {
        running = false;
        return;
    }

    if (input_mode_ != InputMode::None) {
        if (pressed & SCE_CTRL_CIRCLE) stop_text_input(false);
        return;
    }

    // Left stick scrolling
    int ly = static_cast<int>(pad.ly) - 128;
    if (std::abs(ly) > 28) {
        if (proxy_mode_) {
            uint32_t now = SDL_GetTicks();
            if (now - last_stick_scroll_ms_ > 220) {
                last_stick_scroll_ms_ = now;
                net_.fetch(proxy_base_ + "/scroll?dy=" + std::to_string(ly * 2));
                refresh_proxy_shot();
            }
        } else {
            scroll_by(ly / 8);
        }
    }

    if (proxy_mode_) {
        if (pressed & SCE_CTRL_UP) {
            net_.fetch(proxy_base_ + "/scroll?dy=-240");
            refresh_proxy_shot();
        }
        if (pressed & SCE_CTRL_DOWN) {
            net_.fetch(proxy_base_ + "/scroll?dy=240");
            refresh_proxy_shot();
        }
        if (pressed & SCE_CTRL_CROSS) refresh_proxy_shot();
        if (pressed & SCE_CTRL_CIRCLE) go_back();
        if (pressed & SCE_CTRL_LTRIGGER) go_back();
        if (pressed & SCE_CTRL_RTRIGGER) go_forward();
        if (pressed & SCE_CTRL_TRIANGLE) start_text_input(InputMode::UrlBar, "");
        if (pressed & SCE_CTRL_SQUARE) navigate(kHomeUrl, true);
        if (pressed & SCE_CTRL_SELECT) start_text_input(InputMode::ProxyType, "");
        return;
    }

    if (pressed & SCE_CTRL_DOWN) select_next_interactive(1);
    if (pressed & SCE_CTRL_UP) select_next_interactive(-1);
    if (pressed & SCE_CTRL_CROSS) activate_selected();
    if (pressed & SCE_CTRL_CIRCLE) go_back();
    if (pressed & SCE_CTRL_LTRIGGER) go_back();
    if (pressed & SCE_CTRL_RTRIGGER) go_forward();
    if (pressed & SCE_CTRL_TRIANGLE) start_text_input(InputMode::UrlBar, current_url_);
    if (pressed & SCE_CTRL_SQUARE) navigate(kHomeUrl, true);
    if (pressed & SCE_CTRL_SELECT) {
        active_search_item_ = {ItemKind::SearchBox, "Google", kGoogleSearchBase, "q"};
        start_text_input(InputMode::SearchForm, "");
    }
}

void BrowserUI::render() {
    SDL_SetRenderDrawColor(renderer_, 20, 23, 29, 255);
    SDL_RenderClear(renderer_);

    // Viewport clip
    SDL_Rect view_rect{0, kViewTop, kScreenW, kViewBottom - kViewTop};
    SDL_RenderSetClipRect(renderer_, &view_rect);

    if (proxy_mode_) {
        if (proxy_tex_) {
            SDL_RenderCopy(renderer_, proxy_tex_, nullptr, &view_rect);
        }
    } else {
        for (const auto& rl : lines_) {
            int draw_y = kViewTop + rl.y - scroll_y_;
            if (draw_y + rl.h < kViewTop || draw_y > kViewBottom) continue;

            if (rl.item_index >= 0 && rl.item_index == selected_item_) {
                SDL_Rect hi{rl.x - 6, draw_y - 2, rl.w + 12, rl.h + 4};
                SDL_SetRenderDrawColor(renderer_, 45, 70, 105, 255);
                SDL_RenderFillRect(renderer_, &hi);
            }

            SDL_Rect dst{rl.x, draw_y, rl.w, rl.h};
            SDL_RenderCopy(renderer_, rl.tex, nullptr, &dst);
        }
    }

    SDL_RenderSetClipRect(renderer_, nullptr);

    // Top bar
    SDL_Rect top_bar{0, 0, kScreenW, kTopBarH};
    SDL_SetRenderDrawColor(renderer_, 32, 37, 46, 255);
    SDL_RenderFillRect(renderer_, &top_bar);

    auto draw_btn = [&](int x, const char* label) {
        SDL_Rect r{x, 8, 40, 36};
        SDL_SetRenderDrawColor(renderer_, 50, 58, 72, 255);
        SDL_RenderFillRect(renderer_, &r);
        int tw = 0, th = 0;
        if (SDL_Texture* t = render_text_tex(renderer_, font_regular_, label, {240, 240, 240, 255}, tw, th)) {
            SDL_Rect dst{x + (40 - tw) / 2, 8 + (36 - th) / 2, tw, th};
            SDL_RenderCopy(renderer_, t, nullptr, &dst);
            SDL_DestroyTexture(t);
        }
    };

    draw_btn(8, "<");
    draw_btn(54, ">");
    draw_btn(100, "R");

    SDL_Rect url_box{150, 8, kScreenW - 160, 36};
    SDL_SetRenderDrawColor(renderer_, input_mode_ != InputMode::None ? 25 : 16, 20, 26, 255);
    SDL_RenderFillRect(renderer_, &url_box);
    SDL_SetRenderDrawColor(renderer_, 80, 120, 180, 255);
    SDL_RenderDrawRect(renderer_, &url_box);

    std::string bar_text = (input_mode_ != InputMode::None)
        ? ("> " + input_buffer_ + "_")
        : current_url_;
    int tw = 0, th = 0;
    if (SDL_Texture* t = render_text_tex(renderer_, font_small_, bar_text, {220, 230, 245, 255}, tw, th)) {
        SDL_Rect dst{160, 8 + (36 - th) / 2, std::min(tw, kScreenW - 180), th};
        SDL_RenderCopy(renderer_, t, nullptr, &dst);
        SDL_DestroyTexture(t);
    }

    // Bottom status bar
    SDL_Rect bot_bar{0, kViewBottom, kScreenW, kBottomBarH};
    SDL_SetRenderDrawColor(renderer_, 28, 32, 40, 255);
    SDL_RenderFillRect(renderer_, &bot_bar);

    std::string footer = status_text_ + "  |  X:Open O:Back Tri:URL Sq:DDG Sel:Google Start:Exit";
    if (SDL_Texture* t = render_text_tex(renderer_, font_small_, footer, {175, 185, 200, 255}, tw, th)) {
        SDL_Rect dst{10, kViewBottom + (kBottomBarH - th) / 2, std::min(tw, kScreenW - 20), th};
        SDL_RenderCopy(renderer_, t, nullptr, &dst);
        SDL_DestroyTexture(t);
    }

    SDL_RenderPresent(renderer_);
}

void BrowserUI::run() {
    bool running = true;
    while (running) {
        handle_events(running);
        handle_vita_pad(running);
        render();
    }
}
