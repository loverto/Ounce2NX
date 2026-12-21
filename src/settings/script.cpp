// Desktop checks: a line-based script of button presses, waits and
// screenshots, read from $O2N_UI_SCRIPT. Screenshots go to
// $O2N_UI_SHOTS/<name>.ppm. Not built into the console's app.
//
//   wait 500          milliseconds
//   press a|b|x|y|l|r|plus|minus|up|down|left|right [count]
//                     waits while input is blocked (a screen moving in,
//                     a removal running), where a player's press is not
//                     read: it goes to what is on screen afterwards
//   shot <name>
//   focus             log the focused view and its title
//   tab <index>       open a tab (includes any sidebar separator)
//   click <text>      activate a visible button or detail cell with this label
//   expect <text>     check the current activity for visible text
//   absent <text>     check the current activity does not contain this text
//   quit
#include "script.hpp"

#include <borealis.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef O2N_UI_DESKTOP
#include <glad/glad.h>
#endif

namespace o2n::ui::script
{
#ifdef O2N_UI_DESKTOP
namespace
{
std::deque<std::string> g_lines;
double g_resume = 0;
bool g_passed = true;

double nowMs()
{
    using namespace std::chrono;
    return (double)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool buttonFor(const std::string& n, brls::ControllerButton& b)
{
    static const struct {
        const char* name;
        brls::ControllerButton button;
    } k[] = {
        {"a", brls::BUTTON_A},          {"b", brls::BUTTON_B},
        {"x", brls::BUTTON_X},          {"y", brls::BUTTON_Y},
        {"l", brls::BUTTON_LB},         {"r", brls::BUTTON_RB},
        {"plus", brls::BUTTON_START},   {"minus", brls::BUTTON_BACK},
        {"up", brls::BUTTON_NAV_UP},    {"down", brls::BUTTON_NAV_DOWN},
        {"left", brls::BUTTON_NAV_LEFT}, {"right", brls::BUTTON_NAV_RIGHT},
    };
    for (auto& e : k) {
        if (n == e.name) {
            b = e.button;
            return true;
        }
    }
    return false;
}

void shot(const std::string& name)
{
    const char* dir = std::getenv("O2N_UI_SHOTS");
    std::string path = std::string(dir && *dir ? dir : ".") + "/" + name + ".ppm";
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = vp[2], h = vp[3];
    std::vector<unsigned char> px((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        return;
    }
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; y--) {
        std::fwrite(&px[(size_t)y * w * 3], 1, (size_t)w * 3, f);
    }
    std::fclose(f);
    brls::Logger::info("script: shot {}", path);
}

brls::View* findView(brls::View* root, const std::function<bool(brls::View*)>& test)
{
    if (!root || root->getVisibility() != brls::Visibility::VISIBLE) return nullptr;
    if (test(root)) return root;
    if (auto box = dynamic_cast<brls::Box*>(root)) {
        for (auto* child : box->getChildren()) {
            if (auto* match = findView(child, test)) return match;
        }
    }
    return nullptr;
}

void failed(const std::string& command, const std::string& arg, brls::View* root)
{
    g_passed = false;
    brls::Logger::error("script: {} failed for {}", command, arg);
    findView(root, [](brls::View* view) {
        if (auto* label = dynamic_cast<brls::Label*>(view))
            brls::Logger::info("script: visible [{}]", label->getFullText());
        return false;
    });
    brls::Application::quit();
}

void step()
{
    // A dialog transition blocks controller input. Time alone is not enough
    // on a slow software renderer, where fewer animation frames may run.
    if (g_lines.empty() || nowMs() < g_resume || brls::Application::isInputBlocks()) {
        return;
    }
    std::string line = g_lines.front();
    g_lines.pop_front();
    std::istringstream in(line);
    std::string cmd, arg;
    in >> cmd;
    std::getline(in, arg);
    if (!arg.empty() && arg[0] == ' ') {
        arg.erase(0, 1);
    }
    if (cmd == "wait") {
        g_resume = nowMs() + std::atof(arg.c_str());
    } else if (cmd == "press" && brls::Application::isInputBlocks()) {
        g_lines.push_front(line);
        g_resume = nowMs() + 50;
    } else if (cmd == "press") {
        std::istringstream a(arg);
        std::string name;
        int count = 1;
        a >> name >> count;
        brls::ControllerButton b;
        if (buttonFor(name, b)) {
            // One press a step: presses in the same frame count once.
            brls::Application::onControllerButtonPressed(b, false);
            if (count > 1) {
                g_lines.push_front("press " + name + " " + std::to_string(count - 1));
            }
        } else {
            brls::Logger::error("script: no button {}", name);
        }
        g_resume = nowMs() + (count > 1 ? 180 : 350);
    } else if (cmd == "shot") {
        shot(arg);
    } else if (cmd == "tab" || cmd == "click" || cmd == "expect" || cmd == "absent") {
        auto stack = brls::Application::getActivitiesStack();
        auto* root = stack.empty() ? nullptr : stack.back()->getContentView();
        if (cmd == "tab") {
            auto* tabs = dynamic_cast<brls::TabFrame*>(findView(root, [](brls::View* v) {
                return dynamic_cast<brls::TabFrame*>(v) != nullptr;
            }));
            if (!tabs) return failed(cmd, arg, root);
            tabs->focusTab(std::atoi(arg.c_str()));
            g_resume = nowMs() + 450;
        } else if (cmd == "click") {
            auto* view = findView(root, [&](brls::View* v) {
                if (auto* b = dynamic_cast<brls::Button*>(v)) return b->getText() == arg;
                if (auto* c = dynamic_cast<brls::DetailCell*>(v)) return c->title->getFullText() == arg;
                return false;
            });
            if (!view) return failed(cmd, arg, root);
            brls::Application::giveFocus(view);
            brls::Application::onControllerButtonPressed(brls::BUTTON_A, false);
            g_resume = nowMs() + 480;
        } else {
            bool present = findView(root, [&](brls::View* v) {
                auto* l = dynamic_cast<brls::Label*>(v);
                return l && l->getFullText().find(arg) != std::string::npos;
            });
            if (present != (cmd == "expect")) return failed(cmd, arg, root);
            brls::Logger::info("script: {} passed [{}]", cmd, arg);
        }
    } else if (cmd == "focus") {
        brls::View* v = brls::Application::getCurrentFocus();
        std::string what = v ? v->describe() : "(none)";
        if (auto c = dynamic_cast<brls::DetailCell*>(v)) {
            what += " \"" + c->title->getFullText() + "\" = \"" + c->detail->getFullText() + "\"";
        }
        brls::Logger::info("script: focus {}", what);
    } else if (cmd == "quit") {
        brls::Application::quit();
    }
}
}

void start()
{
    const char* path = std::getenv("O2N_UI_SCRIPT");
    if (!path || !*path) {
        return;
    }
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line[0] != '#') {
            g_lines.push_back(line);
        }
    }
    if (!g_lines.empty()) {
        g_resume = nowMs() + 800; // the first frames and the tab animation
        brls::Application::getRunLoopEvent()->subscribe([] { step(); });
    }
}
bool passed()
{
    return g_passed;
}
#else
bool passed()
{
    return true;
}
void start()
{
}
#endif
}
