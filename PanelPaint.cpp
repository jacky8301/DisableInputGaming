#include "pch.h"
#include "TrayPanel.h"

namespace {
    using namespace Gdiplus;
    using Panel::Mode;

    struct Palette {
        DWORD paper, ink, muted, line, soft, hover, accent, thumb, hero, heading, detail, action, caption;
    };

    Palette Colors(const Panel::State& state)
    {
        const bool dark = state.dark;
        Palette p = dark
            ? Palette{ 0x1D1D27, 0xF6F5FF, 0xADAEC2, 0x343443, 0x2A2A38, 0x333344, 0xB2A0FF, 0x626373,
                       0x322D4C, 0xF7F5FF, 0xC6C1DB, 0xAB94FF, 0x221841 }
            : Palette{ 0xFFFFFF, 0x202033, 0x696A80, 0xE9E9F1, 0xF3F3F8, 0xECE9FC, 0x6441E5, 0xC5C6D2,
                       0xF0EDFF, 0x261D4A, 0x655B88, 0x6441E5, 0xFFFFFF };
        if (state.mode == Mode::English)
        {
            p.hero = 0x5832D2;
            p.heading = 0xFFFFFF;
            p.detail = 0xE9E3FF;
            p.action = 0xFFFFFF;
            p.caption = 0x4E26C7;
        }
        else if (state.mode == Mode::Pending || state.mode == Mode::Blocked)
        {
            p.hero = dark ? 0x452F21 : 0xFFF2E0;
            p.heading = dark ? 0xFFDFAB : 0x582D12;
            p.detail = dark ? 0xF3CAAD : 0x835334;
            p.action = dark ? 0xFFBE78 : 0xA9440D;
            p.caption = dark ? 0x422311 : 0xFFFFFF;
        }
        return p;
    }

    Color Ink(DWORD rgb, BYTE alpha = 255)
    {
        return Color((static_cast<ARGB>(alpha) << 24) | rgb);
    }

    void Rounded(GraphicsPath& path, REAL x, REAL y, REAL w, REAL h, REAL r)
    {
        const REAL d = r * 2;
        path.AddArc(x, y, d, d, 180, 90);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        path.AddArc(x, y + h - d, d, d, 90, 90);
        path.CloseFigure();
    }

    void Box(Graphics& g, REAL x, REAL y, REAL w, REAL h, REAL r, Color color, REAL border = 0)
    {
        GraphicsPath path;
        Rounded(path, x, y, w, h, r);
        if (border)
        {
            Pen pen(color, border);
            g.DrawPath(&pen, &path);
        }
        else
        {
            SolidBrush brush(color);
            g.FillPath(&brush, &path);
        }
    }

    void Fade(Graphics& g, REAL x, REAL y, REAL w, REAL h, REAL r, Color from, Color to, REAL angle)
    {
        GraphicsPath path;
        Rounded(path, x, y, w, h, r);
        LinearGradientBrush brush(RectF(x - 1, y - 1, w + 2, h + 2), from, to, angle);
        g.FillPath(&brush, &path);
    }

    void Text(Graphics& g, const wchar_t* value, REAL x, REAL y, REAL w, REAL h, REAL size,
              DWORD rgb, bool bold = false, StringAlignment align = StringAlignmentNear,
              const wchar_t* family = L"Microsoft YaHei UI")
    {
        Font font(family, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat format(StringFormat::GenericTypographic());
        format.SetAlignment(align);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetFormatFlags(StringFormatFlagsNoWrap);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush brush(Ink(rgb));
        g.DrawString(value, -1, &font, RectF(x, y, w, h), &format, &brush);
    }

    void Stroke(Graphics& g, DWORD color, std::initializer_list<PointF> points, REAL width = 1.65f)
    {
        Pen pen(Ink(color), width);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        pen.SetLineJoin(LineJoinRound);
        g.DrawLines(&pen, points.begin(), static_cast<INT>(points.size()));
    }

    enum class Symbol { Clock, Keyboard, Bell, Start, Power, Close, Switch, Retry, Mouse };

    void Glyph(Graphics& g, Symbol icon, REAL x, REAL y, DWORD color, REAL scale = 1)
    {
        const auto saved = g.Save();
        g.TranslateTransform(x, y);
        g.ScaleTransform(scale, scale);
        Pen pen(Ink(color), 1.65f);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        switch (icon)
        {
        case Symbol::Clock:
            g.DrawEllipse(&pen, 1, 1, 16, 16);
            Stroke(g, color, { {9,4}, {9,9}, {12,11} });
            break;
        case Symbol::Keyboard:
            Box(g, 0.5f, 2.5f, 17, 13, 2.5f, Ink(color), 1.6f);
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < 2; ++j)
                    Box(g, 3 + i * 3.5f, 5.1f + j * 3, 1.5f, 1.5f, 0.5f, Ink(color));
            Stroke(g, color, { {6,12.5f}, {12,12.5f} }, 1.4f);
            break;
        case Symbol::Bell:
            g.DrawArc(&pen, 3, 2, 12, 12, 180, 180);
            Stroke(g, color, { {3,8},{3,10},{1.5f,13},{16.5f,13},{15,10},{15,8} });
            g.DrawArc(&pen, 7, 13, 4, 4, 20, 140);
            Stroke(g, color, { {9,1},{9,2} });
            break;
        case Symbol::Start:
            Box(g, 1, 1.5f, 16, 11.5f, 2, Ink(color), 1.6f);
            Stroke(g, color, { {9,13},{9,16.5f} });
            Stroke(g, color, { {5.5f,16.5f},{12.5f,16.5f} });
            Stroke(g, color, { {7.5f,5},{10.5f,7.5f},{7.5f,10} }, 1.5f);
            break;
        case Symbol::Power:
            g.DrawArc(&pen, 1.5f, 2.0f, 15.0f, 15.0f, -55, 290);
            Stroke(g, color, { {9,1},{9,8} }, 1.9f);
            break;
        case Symbol::Close:
            Stroke(g, color, { {3.5f,3.5f},{14.5f,14.5f} });
            Stroke(g, color, { {14.5f,3.5f},{3.5f,14.5f} });
            break;
        case Symbol::Switch:
            Stroke(g, color, { {1,5.5f},{16.5f,5.5f},{13,2} }, 1.9f);
            Stroke(g, color, { {17,12.5f},{1.5f,12.5f},{5,16} }, 1.9f);
            break;
        case Symbol::Retry:
            g.DrawArc(&pen, 1.5f, 1.5f, 15.0f, 15.0f, -150, 299);
            Stroke(g, color, { {2,1},{2,6},{7,6} });
            break;
        case Symbol::Mouse:
            Box(g, 3, 0.5f, 12, 17, 6, Ink(color), 1.6f);
            Stroke(g, color, { {9,4},{9,7} });
            break;
        }
        g.Restore(saved);
    }

    // 手绘键帽保留矢量轮廓，托盘面板在不同缩放比例下共用同一套几何。
    void Keycap(Graphics& g, const Panel::State& state)
    {
        const bool active = state.mode == Mode::English;
        const bool warn = state.mode == Mode::Pending || state.mode == Mode::Blocked;
        const DWORD edge = warn ? 0xC35A12 : 0x5E37DD;
        const DWORD light = warn ? 0xFFCD81 : 0xAD9BFF;
        const DWORD shade = warn ? 0x9F3802 : 0x4022AD;
        const auto saved = g.Save();
        GraphicsPath clip;
        Rounded(clip, 16, 54, 336, 146, 16);
        g.SetClip(&clip, CombineModeIntersect);
        LinearGradientBrush wash(PointF(180, 54), PointF(355, 54), Ink(light, 0), Ink(light, active ? 138 : 96));
        g.FillRectangle(&wash, 180, 54, 173, 146);
        Pen orbit(Ink(0xFFFFFF, active || state.dark ? 55 : 172), 1.1f);
        g.DrawEllipse(&orbit, 199, 57, 153, 153);
        g.DrawEllipse(&orbit, 182, 40, 187, 187);

        auto star = [&](REAL x, REAL y, REAL r, Color color) {
            GraphicsPath path;
            path.AddBezier(x, y - r, x + r * .16f, y - r * .25f, x + r * .25f, y - r * .16f, x + r, y);
            path.AddBezier(x + r, y, x + r * .25f, y + r * .16f, x + r * .16f, y + r * .25f, x, y + r);
            path.AddBezier(x, y + r, x - r * .16f, y + r * .25f, x - r * .25f, y + r * .16f, x - r, y);
            path.AddBezier(x - r, y, x - r * .25f, y - r * .16f, x - r * .16f, y - r * .25f, x, y - r);
            SolidBrush brush(color);
            g.FillPath(&brush, &path);
        };
        star(213, 96, 8, Ink(active ? 0xB1F9EB : light));
        star(321, 76, 6, Ink(0xFFFFFF));
        star(329, 156, 10, Ink(active ? 0xB1F9EB : 0xFFFFFF));
        star(217, 164, 5, Ink(0xFFFFFF));

        g.TranslateTransform(271, 123);
        g.RotateTransform(-13);
        for (int i = 0; i < 8; ++i)
            Box(g, -40.0f - i, -14.0f + i, 83.0f + 2 * i, 64.0f, 18, Ink(shade, 7));
        Fade(g, -43, -30, 86, 74, 15, Ink(edge), Ink(shade), 90);
        Fade(g, -43, -33, 86, 73, 15, Ink(light), Ink(edge), 28);
        Box(g, -42.5f, -32.5f, 85, 72, 15, Ink(0xFFFFFF, 85), 1);
        Fade(g, -42, -38, 84, 69, 14, Ink(0xFFFFFF), Ink(warn ? 0xFFDF9C : 0xC5BAFF), 75);
        Fade(g, -39, -37, 78, 63, 12, Ink(0xFFFFFF), Ink(warn ? 0xFFF3CD : 0xECE8FF), 82);
        Box(g, -38.5f, -36.5f, 77, 62, 12, Ink(0xFFFFFF, 200), 1);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        Text(g, warn ? L"!" : active ? L"EN" : L"A", -38, -36, 76, 60, active ? 31.0f : 38.0f,
             edge, true, StringAlignmentCenter, L"Segoe UI");
        Box(g, -11, 33, 22, 3, 1.5f, Ink(active ? 0x7EFFE4 : 0xFFFFFF, active ? 255 : 136));
        g.Restore(saved);
    }

    template<class Draw>
    void Buffered(HDC dc, int dpi, int w, int h, Draw draw)
    {
        HDC memory = CreateCompatibleDC(dc);
        HBITMAP bitmap = CreateCompatibleBitmap(dc, w, h);
        const auto previous = SelectObject(memory, bitmap);
        {
            Graphics g(memory);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAlias);
            g.SetTextContrast(2);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.ScaleTransform(dpi / 96.f, dpi / 96.f);
            draw(g);
        }
        BitBlt(dc, 0, 0, w, h, memory, 0, 0, SRCCOPY);
        SelectObject(memory, previous);
        DeleteObject(bitmap);
        DeleteDC(memory);
    }
}

void Panel::Paint(HDC dc, int dpi, const State& state, const std::wstring& countdown, HICON icon)
{
    const Palette p = Colors(state);
    Buffered(dc, dpi, MulDiv(width, dpi, 96), MulDiv(height, dpi, 96), [&](Graphics& g) {
        g.Clear(Ink(p.paper));
        if (icon)
        {
            HDC target = g.GetHDC();
            const int side = MulDiv(26, dpi, 96);
            DrawIconEx(target, MulDiv(20, dpi, 96), MulDiv(14, dpi, 96), icon, side, side, 0, nullptr, DI_NORMAL);
            g.ReleaseHDC(target);
        }
        Text(g, L"游戏输入助手", 56, 9, 235, 36, 16, p.ink, true);

        Box(g, 16, 54, 336, 146, 16, Ink(p.hero));
        Keycap(g, state);
        const auto title = state.mode == Mode::Free ? L"自由输入" : state.mode == Mode::Pending ? L"恢复未完成" :
                           state.mode == Mode::Blocked ? L"切换受阻" : L"英文模式";
        const auto detail = state.mode == Mode::Free ? L"键盘布局跟随系统" : state.mode == Mode::Pending ?
                            L"请检查原布局后重试" : state.mode == Mode::Blocked ? L"当前应用未切换至英文" : L"保持美式键盘布局";
        Text(g, title, 36, 70, 163, 36, 24, p.heading, true);
        Text(g, detail, 36, 105, 164, 24, 14, p.detail);

        Glyph(g, Symbol::Clock, 22, 214, p.muted);
        Text(g, L"自动恢复", 52, 205, 105, 36, 15, p.ink, true);
        Text(g, countdown.c_str(), 165, 205, 182, 36, 12, state.deadline ? p.accent : p.muted,
             state.deadline != 0, StringAlignmentFar);
        Stroke(g, p.line, { {20,298.5f},{348,298.5f} }, 1);
        Stroke(g, p.line, { {20,444.5f},{348,444.5f} }, 1);
        if (state.notice.empty())
        {
            Glyph(g, Symbol::Mouse, 21, 460, p.muted, .88f);
            Text(g, L"左键单击托盘图标快速切换", 44, 450, 228, 36, 12, p.muted);
        }
        else
            Text(g, state.notice.c_str(), 20, 450, 250, 36, 12, state.dark ? 0xFFC38A : 0xA6450D, true);
    });
}

void Panel::PaintItem(HDC dc, int dpi, const State& state, const Item& item,
                      bool hot, bool pressed, bool focused, bool disabled)
{
    const Palette p = Colors(state);
    const auto bounds = Bounds(item, dpi);
    Buffered(dc, dpi, bounds.right - bounds.left, bounds.bottom - bounds.top, [&](Graphics& g) {
        const UINT id = item.id;
        const REAL w = static_cast<REAL>(item.w), h = static_cast<REAL>(item.h);
        const DWORD ink = disabled ? p.muted : p.ink;
        const bool hovered = (hot || pressed) && !disabled;
        g.Clear(Ink(id == IDM_TOGGLE_IME ? p.hero : p.paper));
        if (id == IDM_TOGGLE_IME)
        {
            Box(g, 0, 0, w, h, 10, Ink(p.action));
            if (hovered) Box(g, 0, 0, w, h, 10, Ink(0x241647, pressed ? 55 : 23));
            const bool free = state.mode == Mode::Free;
            Glyph(g, free ? Symbol::Switch : Symbol::Retry, free ? 17.f : 25.f, 10, p.caption);
            Text(g, Action(state.mode), free ? 43.f : 51.f, 0, 99, h, 14, p.caption, true);
        }
        else if (id >= IDM_DURATION)
        {
            const size_t index = id - IDM_DURATION;
            const bool selected = state.duration == minutes[index] && !disabled;
            const DWORD fill = selected ? (state.dark ? 0x3E345F : 0xF0ECFF) : hovered ? p.hover : p.soft;
            Box(g, 0, 0, w, h, 9, Ink(fill));
            if (selected || pressed) Box(g, .75f, .75f, w - 1.5f, h - 1.5f, 8.25f, Ink(p.accent), 1.5f);
            Text(g, durations[index], 0, 0, w, h, 14, selected ? p.accent : ink, selected, StringAlignmentCenter);
        }
        else
        {
            if (hovered) Box(g, 0, 0, w, h, 9, Ink(pressed ? p.line : p.soft));
            if (id == IDM_CLOSE_PANEL) Glyph(g, Symbol::Close, 10, 9, hot ? p.ink : p.muted);
            else if (id == IDM_EXIT)
            {
                const DWORD color = hot ? (state.dark ? 0xFFA09F : 0xC13532) : p.muted;
                Glyph(g, Symbol::Power, 14, 10, color, .88f);
                Text(g, L"退出", 38, 0, 40, h, 13, color);
            }
            else
            {
                const auto symbol = id == IDM_HOTKEY ? Symbol::Keyboard : id == IDM_NOTIFY ? Symbol::Bell : Symbol::Start;
                Glyph(g, symbol, 12, 13, p.muted);
                Text(g, id == IDM_HOTKEY ? L"切换快捷键" : id == IDM_NOTIFY ? L"切换通知" : L"开机自启",
                     42, 0, 132, h, 15, ink);
                if (id == IDM_HOTKEY)
                {
                    auto key = [&](REAL x, REAL size, const wchar_t* value) {
                        Box(g, x, 11.5f, size, 21, 4, Ink(p.line), 1.2f);
                        Text(g, value, x, 11, size, 21, 12, p.muted, true, StringAlignmentCenter, L"Segoe UI");
                    };
                    key(183, 32, L"Ctrl");
                    key(227, 28, L"Alt");
                    key(267, 21, L"E");
                    Text(g, L"+", 215, 11, 12, 21, 12, p.muted, false, StringAlignmentCenter, L"Segoe UI");
                    Text(g, L"+", 255, 11, 12, 21, 12, p.muted, false, StringAlignmentCenter, L"Segoe UI");
                }
                const bool on = id == IDM_HOTKEY ? state.hotkey : id == IDM_NOTIFY ? state.notify : state.startup.value_or(false);
                if (disabled) Text(g, L"不可用", 230, 0, 106, h, 12, p.muted, false, StringAlignmentFar);
                else
                {
                    Box(g, 302, 12, 36, 20, 10, Ink(on ? (state.dark ? 0x8C6BFA : p.accent) : p.thumb));
                    Box(g, on ? 321.f : 305.f, 15, 14, 14, 7, Ink(0xFFFFFF));
                }
            }
        }
        if (focused)
            Box(g, 2, 2, w - 4, h - 4, 7, Ink(id == IDM_TOGGLE_IME ? p.caption : p.accent), 1.4f);
    });
}
