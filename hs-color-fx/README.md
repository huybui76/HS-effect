# HS Make Color Effect

FFGL 2.1 effect cho Resolume: đổi màu hình ảnh đầu vào (clip/layer/composition) theo
phong cách của HS Make Color, hoặc **Follow A–D** để bám đúng màu mà một instance
HS Make Color Source đang hiển thị.

- 126 tham số (0–125), cùng tên / thứ tự / kiểu / giá trị mặc định với bản tham chiếu
  (bỏ 5 tham số License).
- Source Color: Off / Own Style / Follow A / Follow B / Follow C / Follow D.
- Apply: Colorize / Multiply / Hue / Fill + Source Mix.
- Style: 7 style, 63 palette, 7 Color (12 mode × 5 layout), Motion/Shape giống bản Source.
- Color: Color Mix, Color, Invert RGB, Saturation, Colorize, Hue Rotate/Run, R/G/B.
- Tone: Exposure, Contrast, Gamma, Darken, Temperature, Tint, Blackout.
- Palette Map: Duotone, Gradient Map, Posterize, 7 Color Run, Palette Run
  (Map Color A–H, Map Mix/Speed/BPM/Angle/Softness/Reverse).
- Universal binary arm64 + x86_64, ad-hoc codesign, không watermark/license.

## Follow A–D

HS Make Color Source publish trạng thái hiện tại (style, palette, phase, hướng, Color Out,
độ phân giải) vào một bảng Link A–D dùng chung. HS Make Color Effect đọc bảng đó và vẽ
lại đúng hình màu ở cùng vị trí (uv 0..1), nên hiệu ứng trên layer khác vẫn khớp màu
với Source. Cơ chế: POSIX shared memory `/hs_make_color_link` (Source ghi mỗi frame,
Effect đọc). Nếu chưa có Source trên Link đã chọn, Effect dùng Style của chính nó.

Source (HS Make Color) phải là bản có Link publisher (bản hiện tại trong `HS COMPLETE`).

## Build

```bash
./setup.sh      # lần đầu: FFGL SDK + patch macOS
./build.sh      # -> out/HS Make Color Effect.bundle
```

Yêu cầu: Resolume 7.21+, macOS 11+ (universal), Xcode Command Line Tools.

## Cài

```bash
rm -rf ~/Documents/"Resolume Arena"/"Extra Effects"/"HS Make Color Effect.bundle"
cp -R "out/HS Make Color Effect.bundle" ~/Documents/"Resolume Arena"/"Extra Effects"/
```

Thoát và mở lại Resolume. Effect nằm trong tab Effects; gõ "HS Make Color".

## Cấu trúc

```
hs-color-fx/
  src/ColorFx.cpp       126 tham số + Source Color/Apply/Color/Tone/Palette Map
  src/Shaders.h         fragment shader (style + effect stage)
  src/Palettes.h        63 palette + 10 bộ 7 màu (dùng chung với Source)
  src/OptionNames.h     tên option
  src/LinkState.h       bảng Link A-D dùng chung (POSIX shm)
  src/ThumbnailPng.h    thumbnail 320x240
  build.sh / setup.sh
```
