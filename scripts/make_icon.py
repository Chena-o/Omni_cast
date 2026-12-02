# 生成 OmniCast 应用图标：深色圆角底 + 蓝色投屏图形（屏幕 + 镜像信号弧 + 圆点）
# 产物：resources/icons/app.ico（exe 图标）、app.png（运行时窗口/托盘图标）
from PIL import Image, ImageDraw
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "resources", "icons")
os.makedirs(OUT, exist_ok=True)

BG = (23, 26, 33, 255)        # #171a21 深色底
BORDER = (44, 51, 66, 255)    # #2c3342 描边
BLUE = (79, 140, 255, 255)    # #4f8cff 主色

S = 1024  # 超采样画布
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)

# 圆角底
m = 64
d.rounded_rectangle([m, m, S - m, S - m], radius=180, fill=BG, outline=BORDER, width=16)

# 屏幕（圆角矩形外框）
d.rounded_rectangle([230, 270, 800, 660], radius=48, outline=BLUE, width=52)

# 投屏信号弧（从左下角圆点发出的同心弧）
cx, cy = 250, 800
for r, w in ((330, 46), (230, 46), (140, 46)):
    d.arc([cx - r, cy - r, cx + r, cy + r], start=200, end=290, fill=BLUE, width=w)

# 圆点
d.ellipse([cx - 46, cy - 46, cx + 46, cy + 46], fill=BLUE)

full = img.resize((256, 256), Image.LANCZOS)
full.save(os.path.join(OUT, "app.png"))

ico_sizes = [256, 128, 64, 48, 32, 16]
full.save(os.path.join(OUT, "app.ico"), sizes=[(s, s) for s in ico_sizes])
print("saved:", OUT)
