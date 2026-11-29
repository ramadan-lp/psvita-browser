#pragma once

#include "html.hpp"
#include "net.hpp"

#include <SDL.h>
#include <SDL_ttf.h>
#include <string>
#include <vector>

struct RenderedLine {
    SDL_Texture* tex = nullptr;
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    int item_index = -1; // >= 0 if interactive (Link or SearchBox)
    ItemKind kind = ItemKind::Text;
};

class BrowserUI {
public:
    BrowserUI() = default;
    ~BrowserUI();

    bool init();
    void run();

private:
    enum class InputMode {
        None,
        UrlBar,
        SearchForm,
        ProxyIp,
        ProxyType
    };

    void navigate(std::string url, bool push_history = true);
    void go_back();
    void go_forward();
    void rebuild_layout();
    void clear_layout();

    void connect_proxy(std::string addr);
    void refresh_proxy_shot();
    void load_saved_proxy();
    void save_proxy(const std::string& addr);

    void start_text_input(InputMode mode, const std::string& initial_text);
    void stop_text_input(bool submit);

    void handle_events(bool& running);
    void handle_vita_pad(bool& running);
    void render();

    void select_next_interactive(int dir);
    void activate_selected();
    void scroll_by(int dy);

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    TTF_Font* font_regular_ = nullptr;
    TTF_Font* font_heading_ = nullptr;
    TTF_Font* font_small_ = nullptr;

    NetClient net_;
    ParsedPage page_;
    std::vector<RenderedLine> lines_;
    int content_height_ = 0;
    int scroll_y_ = 0;
    int selected_item_ = -1;

    std::vector<std::string> history_;
    int history_pos_ = -1;

    std::string current_url_;
    std::string status_text_ = "Ready";

    InputMode input_mode_ = InputMode::None;
    std::string input_buffer_;
    PageItem active_search_item_;

    bool proxy_mode_ = false;
    std::string proxy_base_;
    std::string saved_proxy_addr_;
    SDL_Texture* proxy_tex_ = nullptr;
    uint32_t last_stick_scroll_ms_ = 0;

    uint32_t prev_buttons_ = 0;
    bool touching_ = false;
    float last_touch_y_ = 0.0f;
    float touch_start_x_ = 0.0f;
    float touch_start_y_ = 0.0f;
    bool touch_moved_ = false;
};
