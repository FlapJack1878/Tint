#include <Geode/Geode.hpp>
#include <Geode/modify/CCScheduler.hpp>

using namespace geode::prelude;

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace {
    HWND s_overlay = nullptr;
    COLORREF s_color = RGB(255, 0, 0);
    bool s_failed = false;

    LRESULT CALLBACK overlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        if (msg == WM_ERASEBKGND) {
            RECT rect;
            GetClientRect(hwnd, &rect);
            HBRUSH brush = CreateSolidBrush(s_color);
            FillRect(reinterpret_cast<HDC>(wp), &rect, brush);
            DeleteObject(brush);
            return 1;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void createOverlay(HWND game) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = overlayProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"PrivateTintOverlay";
        RegisterClassW(&wc);

        s_overlay = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0,
            game, nullptr, wc.hInstance, nullptr
        );
        if (!s_overlay) {
            s_failed = true;
            log::error("Could not create overlay: {}", GetLastError());
            return;
        }
        SetLayeredWindowAttributes(s_overlay, 0, 0, LWA_ALPHA);

        // If Windows can't hide it from capture, don't show it at all
        if (!SetWindowDisplayAffinity(s_overlay, WDA_EXCLUDEFROMCAPTURE)) {
            s_failed = true;
            log::error("Capture exclusion failed: {}", GetLastError());
            DestroyWindow(s_overlay);
            s_overlay = nullptr;
        }
    }

    void updateOverlay() {
        if (s_failed) return;

        HDC dc = wglGetCurrentDC();
        HWND game = dc ? WindowFromDC(dc) : nullptr;
        if (!game) return;

        if (!s_overlay) createOverlay(game);
        if (!s_overlay) return;

        auto mod = Mod::get();

        // F8 toggles the tint, so a solid tint can't lock you out
        static bool s_wasDown = false;
        bool down = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
        if (down && !s_wasDown && GetForegroundWindow() == game) {
            mod->setSettingValue<bool>("enabled", !mod->getSettingValue<bool>("enabled"));
        }
        s_wasDown = down;

        if (!mod->getSettingValue<bool>("enabled") ||
            GetForegroundWindow() != game || IsIconic(game)) {
            ShowWindow(s_overlay, SW_HIDE);
            return;
        }

        auto c = mod->getSettingValue<ccColor3B>("tint-color");
        COLORREF color = RGB(c.r, c.g, c.b);
        if (color != s_color) {
            s_color = color;
            InvalidateRect(s_overlay, nullptr, TRUE);
        }

        auto percent = mod->getSettingValue<int64_t>("opacity");
        SetLayeredWindowAttributes(s_overlay, 0, static_cast<BYTE>(percent * 255 / 100), LWA_ALPHA);

        RECT rect;
        GetClientRect(game, &rect);
        POINT pos{0, 0};
        ClientToScreen(game, &pos);
        SetWindowPos(s_overlay, nullptr, pos.x, pos.y, rect.right, rect.bottom,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}

class $modify(CCScheduler) {
    void update(float dt) {
        CCScheduler::update(dt);
        updateOverlay();
    }
};
