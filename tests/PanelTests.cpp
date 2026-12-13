#include "pch.h"
#include "TrayPanel.h"
#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (false)

namespace {
    // 使用和实际窗口相同的绘制函数，按需输出供人工检查的预览，不显示窗口。
    bool Render(const Panel::State& state, int dpi, const wchar_t* path)
    {
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        const int w = MulDiv(Panel::width, dpi, 96), h = MulDiv(Panel::height, dpi, 96);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, w, h);
        ReleaseDC(nullptr, screen);
        const auto previous = SelectObject(dc, bitmap);
        const auto icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APPICON),
            IMAGE_ICON, MulDiv(26, dpi, 96), MulDiv(26, dpi, 96), LR_SHARED));
        Panel::Paint(dc, dpi, state, Panel::Countdown(state, 120), icon);
        bool ok = icon && GetPixel(dc, 0, 0) != GetPixel(dc, MulDiv(24, dpi, 96), MulDiv(100, dpi, 96));
        if (!ok) std::fprintf(stderr, "icon=%p dc=%p bmp=%p background=%08lx hero=%08lx\n",
            icon, dc, bitmap, GetPixel(dc, 0, 0), GetPixel(dc, MulDiv(24, dpi, 96), MulDiv(100, dpi, 96)));
        for (const auto& item : Panel::items)
        {
            const auto r = Panel::Bounds(item, dpi);
            SetViewportOrgEx(dc, r.left, r.top, nullptr);
            const bool disabled = (state.mode == Panel::Mode::Pending && item.id >= IDM_DURATION) ||
                                  (item.id == IDM_AUTO_START && !state.startup);
            Panel::PaintItem(dc, dpi, state, item, false, false, false, disabled);
        }
        SelectObject(dc, previous);
        DeleteDC(dc);
        if (path)
        {
            const CLSID png{ 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e } };
            Gdiplus::Bitmap image(bitmap, nullptr);
            ok = image.Save(path, &png) == Gdiplus::Ok && ok;
        }
        DeleteObject(bitmap);
        return ok;
    }
}

int wmain(int argc, wchar_t** argv)
{
    const bool preview = argc == 2 && !wcscmp(argv[1], L"--preview");
    Panel::State state;
    state.startup = false;
    CHECK(Panel::Countdown(state, 0).empty());
    CHECK(Panel::Label(IDM_TOGGLE_IME, state) == L"开启英文模式");
    for (const auto& item : Panel::items)
    {
        CHECK(!Panel::Label(item.id, state).empty());
        for (const auto& other : Panel::items)
        {
            if (&other == &item) continue;
            RECT intersection{};
            auto a = Panel::Bounds(item, 120), b = Panel::Bounds(other, 120);
            CHECK(item.id != other.id && !IntersectRect(&intersection, &a, &b));
        }
    }
    for (RECT work : { RECT{ -1920, -100, 0, 930 }, RECT{ 0,0,800,480 }, RECT{ 60,0,1920,1040 } })
    {
        for (POINT point : { POINT{ work.left, work.top }, POINT{ work.right, work.bottom }, POINT{ 0, 550 } })
        {
            int dpi = 192;
            RECT r = Panel::Placement(point, work, dpi);
            CHECK(r.left >= work.left && r.right <= work.right && r.top >= work.top && r.bottom <= work.bottom);
            CHECK(r.right - r.left == MulDiv(Panel::width, dpi, 96));
            CHECK(r.bottom - r.top == MulDiv(Panel::height, dpi, 96));
        }
    }

    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    CHECK(Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok);
    CHECK(Render(state, 96, preview ? L"free.png" : nullptr));
    state.mode = Panel::Mode::English;
    state.duration = 60;
    state.deadline = 3600;
    state.hotkey = true;
    state.notify = false;
    state.startup = true;
    CHECK(Panel::Countdown(state, 120) == L"剩余 00:58:00");
    CHECK(Panel::Countdown(state, 3601) == L"剩余 00:00:00");
    CHECK(Render(state, 144, preview ? L"english.png" : nullptr));
    state.dark = true;
    CHECK(Render(state, 96, preview ? L"dark.png" : nullptr));
    state.mode = Panel::Mode::Pending;
    state.notice = L"原布局尚未恢复，请单击重试";
    state.startup.reset();
    CHECK(Panel::Label(IDM_TOGGLE_IME, state) == L"重试恢复");
    CHECK(Panel::Countdown(state, 0) == L"等待重试");
    CHECK(Render(state, 120, preview ? L"pending.png" : nullptr));
    state.mode = Panel::Mode::Blocked;
    state.dark = false;
    state.notice = L"请检查应用权限或手动切换";
    CHECK(Render(state, 192, preview ? L"blocked.png" : nullptr));
    Gdiplus::GdiplusShutdown(token);
    return 0;
}
