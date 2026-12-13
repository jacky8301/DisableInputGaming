# -*- coding: utf-8 -*-
# 图标自检 + 多尺寸预览拼图（无法直接看图时的程序化校验）
import os

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "app-1024.png")


def region_stats(arr, x0, y0, x1, y1):
    sub = arr[y0:y1, x0:x1]
    a = sub[..., 3].astype(np.float64)
    mask = a > 16
    if mask.sum() == 0:
        return None
    rgb = sub[..., :3][mask].mean(axis=0)
    return rgb, mask.mean()


def color_near(rgb, target, tol=40):
    return all(abs(int(rgb[i]) - target[i]) <= tol for i in range(3))


def main():
    im = Image.open(SRC).convert("RGBA")
    arr = np.array(im)
    H, W = arr.shape[:2]
    print("image %dx%d" % (W, H))

    corners = [arr[4, 4], arr[4, -4], arr[-4, 4], arr[-4, -4]]
    print("corner alpha:", [int(c[3]) for c in corners], "(应接近 0)")
    assert all(c[3] < 16 for c in corners), "角不应不透明"

    tl = region_stats(arr, 30, 30, 130, 130)
    br = region_stats(arr, W - 210, H - 210, W - 130, H - 130)
    print("top-left avg rgb:", [int(v) for v in tl[0]])
    print("bot-right avg rgb:", [int(v) for v in br[0]])
    # 调试点：直接读取几个内部像素
    for (px_, py_) in [(120, 120), (512, 200), (860, 860), (900, 560)]:
        print("  point", (px_, py_), [int(v) for v in arr[py_, px_]])
    assert tl[0][2] > tl[0][0], "左上应偏蓝(B>R)"
    assert br[0][0] > br[0][2], "右下应偏红/品红(R>B)"

    mid = region_stats(arr, 470, 456, 554, 492)
    print("center body avg rgb:", [int(v) for v in mid[0]], "cov=%.2f" % mid[1])
    assert color_near(mid[0], (240, 240, 240), tol=22), "中部应有白色手柄主体"

    dp = region_stats(arr, 300, 540, 360, 600)
    print("dpad avg rgb:", [int(v) for v in dp[0]])
    assert dp[0][0] < 150 and dp[0][1] < 150 and dp[0][2] < 160, "左侧应有深色方向键"

    fb = region_stats(arr, 714, 544, 758, 580)
    print("buttons avg rgb:", [int(v) for v in fb[0]])
    assert fb[0][0] < 170, "右侧应有面键细节"

    kn = region_stats(arr, 452, 536, 492, 572)
    print("knob avg rgb:", [int(v) for v in kn[0]])
    assert color_near(kn[0], (34, 211, 238), tol=70) or kn[0][2] > 150, "中央偏左应有青色拨钮"

    tr = region_stats(arr, 540, 536, 572, 572)
    print("track avg rgb:", [int(v) for v in tr[0]])
    assert tr[0][0] < 90 and tr[0][2] < 120, "中央偏右应有深色开关底槽"

    for sz in (16, 32, 48):
        small = np.array(im.resize((sz, sz), Image.LANCZOS))
        vis = small[small[..., 3] > 16][..., :3]
        if vis.size:
            var = vis.reshape(-1, 3).var(axis=0).mean()
            print("%dpx color variance: %.1f" % (sz, var))
            assert var > 60, "%dpx 方差过低，细节丢失" % sz

    sizes = [16, 24, 32, 48, 64, 128, 256]
    cell = 300
    pad = 24
    sheet = Image.new("RGBA", (len(sizes) * cell, cell), (238, 239, 244, 255))
    for i, sz in enumerate(sizes):
        tile = im.resize((sz, sz), Image.LANCZOS)
        up = 200
        big = tile.resize((up, up), Image.NEAREST)
        sheet.paste(big, (i * cell + (cell - up) // 2, pad + 20), big)
    sheet_path = os.path.join(HERE, "preview-sizes.png")
    sheet.convert("RGB").save(sheet_path)
    print("saved", sheet_path)

    cb = Image.new("RGBA", (W, H), (255, 255, 255, 255))
    cdraw = np.array(cb)
    xx, yy = np.meshgrid(np.arange(W), np.arange(H))
    checker = ((xx // 32) + (yy // 32)) % 2 == 0
    cdraw[checker] = (230, 232, 240, 255)
    cb = Image.fromarray(cdraw)
    cb = Image.alpha_composite(cb, im)
    cb_path = os.path.join(HERE, "preview-checker.png")
    cb.convert("RGB").save(cb_path)
    print("saved", cb_path)

    print("")
    print("ALL CHECKS PASSED")


if __name__ == "__main__":
    main()
