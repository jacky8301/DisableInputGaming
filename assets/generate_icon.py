# -*- coding: utf-8 -*-
"""
DisableInputGaming 应用图标生成器

用 Pillow + numpy 程序化绘制高质量矢量风格图标：
  - 超椭圆(squircle)渐变背景（靛蓝 -> 品红，游戏感）
  - 白色游戏手柄轮廓，含方向键与按键等凹陷细节
  - 中央突出的开关(toggle)，亮色拨钮，直观表达“输入法已关闭”
在 4 倍超采样画布上绘制后降采样，保证多尺寸清晰。

输出：
  assets/app-1024.png  高清预览
  assets/app.ico       多尺寸 Windows 图标
"""
import os

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

# 设计空间尺寸（逻辑像素）
DESIGN = 1024
SS = 4  # 超采样倍数
SIZE = DESIGN * SS  # 实际绘制画布

HERE = os.path.dirname(os.path.abspath(__file__))


def hex_rgb(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


# ---- 背景：超椭圆蒙版 ----
def squircle_mask(size, n=4.2):
    """返回 size×size 的超椭圆(alpha)蒙版，n 越大越接近方角。"""
    s = size
    yy, xx = np.mgrid[0:s, 0:s].astype(np.float64)
    cx = cy = (s - 1) / 2.0
    r = s / 2.0
    x = (xx - cx) / r
    y = (yy - cy) / r
    dist = (np.abs(x) ** n + np.abs(y) ** n) ** (1.0 / n)
    alpha = np.clip(1.0 - (dist - 1.0) * s, 0, 1) * 255  # 边缘 1px 过渡抗锯齿
    return Image.fromarray(alpha.astype(np.uint8), "L")


# ---- 背景：对角渐变 ----
def diagonal_gradient(size, colors):
    """colors: [(t, (r,g,b)), ...] 沿左上->右下方向的多停靠点渐变。"""
    s = size
    yy, xx = np.mgrid[0:s, 0:s].astype(np.float64)
    t = (xx + yy) / (2.0 * (s - 1))  # 0..1 沿对角线
    stops = sorted(colors, key=lambda c: c[0])
    ts = [c[0] for c in stops]
    chans = []
    for ch in range(3):
        chan = np.interp(t.flatten(), ts, [c[1][ch] for c in stops]).reshape(s, s)
        chans.append(chan)
    arr = np.stack(chans, axis=-1).astype(np.uint8)
    return Image.fromarray(arr, "RGB")


def paste(dst, src):
    return Image.alpha_composite(dst, src)


def build_icon():
    """在 SIZE×SIZE 超采样画布上构建完整图标。返回 RGBA Image。"""
    S = SIZE

    # 颜色定义
    INDIGO = hex_rgb("#4F46E5")
    VIOLET = hex_rgb("#7C3AED")
    MAGENTA = hex_rgb("#EC4899")
    WHITE = (255, 255, 255, 255)
    SLATE = (71, 85, 105)
    SLATE_L = (100, 116, 139)
    KNOB = hex_rgb("#22D3EE")
    OFF_TRACK = (30, 27, 75)

    # 1) 渐变背景 + 超椭圆裁剪
    grad = diagonal_gradient(S, [(0.0, INDIGO), (0.55, VIOLET), (1.0, MAGENTA)]).convert("RGBA")
    mask = squircle_mask(S, n=4.2)
    bg = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    bg.paste(grad, (0, 0), mask)
    img = bg

    # 1b) 顶部柔和高光，增加立体感
    glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse([int(S * 0.10), int(-S * 0.45), int(S * 0.90), int(S * 0.55)],
               fill=(255, 255, 255, 120))
    glow = glow.filter(ImageFilter.GaussianBlur(S * 0.05))
    # 只保留高光椭圆本身的alpha(经模糊衰减)，再裁剪到超椭圆范围内，
    # 避免把整张图的透明黑底以半透明叠加而压暗背景。
    glow.putalpha(ImageChops.multiply(glow.split()[3], mask))
    img = paste(img, glow)

    # ===== 手柄几何（逻辑坐标，单位为 DESIGN 像素，乘 SS） =====
    u = DESIGN
    cx, cy = u / 2, u * 0.54

    def px(v):
        return v * SS

    # 手柄主体：水平胶囊 + 底部两侧握把椭圆 -> 经典手柄轮廓
    body_w, body_h = 640, 240
    bx0 = px(cx - body_w / 2)
    by0 = px(cy - body_h / 2)
    bx1 = px(cx + body_w / 2)
    by1 = px(cy + body_h / 2)
    body_r = px(body_h / 2)

    # 握把：底部两侧的椭圆凸起，形成手柄“翅膀”轮廓
    grip_rx, grip_ry = 160, 175
    grip_dy = cy + 55
    left_grip = (px(cx - 250 - grip_rx), px(grip_dy - grip_ry),
                 px(cx - 250 + grip_rx), px(grip_dy + grip_ry))
    right_grip = (px(cx + 250 - grip_rx), px(grip_dy - grip_ry),
                  px(cx + 250 + grip_rx), px(grip_dy + grip_ry))

    # 柔和落影
    shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shadow)
    sd.rounded_rectangle([bx0, by0, bx1, by1], radius=body_r, fill=(0, 0, 0, 90))
    sd.ellipse(left_grip, fill=(0, 0, 0, 90))
    sd.ellipse(right_grip, fill=(0, 0, 0, 90))
    shadow = shadow.filter(ImageFilter.GaussianBlur(px(16)))
    shadow = shadow.transform((S, S), Image.AFFINE, (1, 0, 0, 0, 1, px(18)))
    img = paste(img, shadow)

    # 手柄主体（白色）
    controller = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    cd = ImageDraw.Draw(controller)
    cd.rounded_rectangle([bx0, by0, bx1, by1], radius=body_r, fill=WHITE)
    cd.ellipse(left_grip, fill=WHITE)
    cd.ellipse(right_grip, fill=WHITE)

    # 主体顶部细微高光
    hl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hl)
    hd.rounded_rectangle([bx0 + px(18), by0 + px(12), bx1 - px(18), by0 + px(60)],
                         radius=px(22), fill=(255, 255, 255, 255))
    hl = hl.filter(ImageFilter.GaussianBlur(px(10)))
    hl.putalpha(hl.split()[3].point(lambda v: int(v * 0.22)))
    controller = paste(controller, hl)
    img = paste(img, controller)

    # ---- 方向键(左) ----
    dpx, dpy = cx - 182, cy + 8
    dp_arm = 44
    dp_thick = 44
    dp_color = SLATE + (255,)
    dp = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    dd = ImageDraw.Draw(dp)
    dd.rounded_rectangle(
        [px(dpx - dp_arm), px(dpy - dp_thick / 2),
         px(dpx + dp_arm), px(dpy + dp_thick / 2)],
        radius=px(12), fill=dp_color)
    dd.rounded_rectangle(
        [px(dpx - dp_thick / 2), px(dpy - dp_arm),
         px(dpx + dp_thick / 2), px(dpy + dp_arm)],
        radius=px(12), fill=dp_color)
    img = paste(img, dp)

    # ---- 面键(右)：4 键菱形 ----
    fbx, fby = cx + 182, cy + 8
    fr = 23
    fo = 42
    fb = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    bd = ImageDraw.Draw(fb)
    for (ox, oy) in [(0, -fo), (0, fo), (-fo, 0), (fo, 0)]:
        bd.ellipse([px(fbx + ox - fr), px(fby + oy - fr),
                    px(fbx + ox + fr), px(fby + oy + fr)], fill=SLATE_L + (255,))
    img = paste(img, fb)

    # ---- 中央开关(toggle)：表达“输入法已关闭” ----
    tg_cx, tg_cy = cx, cy - 4
    tg_w, tg_h = 150, 56
    tg_r = px(tg_h / 2)

    # 底槽（深色，OFF 态）
    track = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    td = ImageDraw.Draw(track)
    td.rounded_rectangle(
        [px(tg_cx - tg_w / 2), px(tg_cy - tg_h / 2),
         px(tg_cx + tg_w / 2), px(tg_cy + tg_h / 2)],
        radius=tg_r, fill=OFF_TRACK + (255,))
    img = paste(img, track)

    # 拨钮（亮青色，偏左 = 关闭态）
    knob_r = tg_h / 2 - 7
    knob_cx = tg_cx - tg_w / 2 + tg_h / 2
    knob = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    knd = ImageDraw.Draw(knob)
    knd.ellipse([px(knob_cx - knob_r - 6), px(tg_cy - knob_r - 6),
                 px(knob_cx + knob_r + 6), px(tg_cy + knob_r + 6)],
                fill=KNOB + (70,))
    knob = knob.filter(ImageFilter.GaussianBlur(px(6)))
    img = paste(img, knob)
    knob2 = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    knd2 = ImageDraw.Draw(knob2)
    knd2.ellipse([px(knob_cx - knob_r), px(tg_cy - knob_r),
                  px(knob_cx + knob_r), px(tg_cy + knob_r)], fill=KNOB + (255,))
    knd2.ellipse([px(knob_cx - knob_r * 0.5), px(tg_cy - knob_r * 0.7),
                  px(knob_cx + knob_r * 0.2), px(tg_cy - knob_r * 0.1)],
                 fill=(255, 255, 255, 120))
    img = paste(img, knob2)

    return img


def main():
    icon = build_icon()
    preview = icon.resize((DESIGN, DESIGN), Image.LANCZOS)
    preview_path = os.path.join(HERE, "app-1024.png")
    preview.save(preview_path)
    print("saved", preview_path)

    ico_sizes = [16, 24, 32, 48, 64, 128, 256]
    ico_path = os.path.join(HERE, "app.ico")
    big = icon.resize((256, 256), Image.LANCZOS)
    big.save(ico_path, format="ICO",
             sizes=[(s, s) for s in ico_sizes])
    print("saved", ico_path)

    p256 = os.path.join(HERE, "app-256.png")
    icon.resize((256, 256), Image.LANCZOS).save(p256)
    print("saved", p256)


if __name__ == "__main__":
    main()
