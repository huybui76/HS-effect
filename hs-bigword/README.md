# HS W BigWord

FFGL 2.1 effect cho Resolume: chữ khổng lồ đổi theo nhịp, phủ lên hình đầu vào.

- 31 tham số (0–30): 29 tham số đầu trùng tên / thứ tự / kiểu / default với bản tham
  chiếu (bỏ tham số `Status` của bản demo), thêm **Stack Gap** (29) và **Outline Width** (30).
- **12 font MSDF** nhúng nguyên từ bản gốc: Anton, Bebas Neue, Oswald Bold,
  League Gothic, Archivo Black, Bowlby One, Six Caps, Staatliches, Black Ops One,
  Bungee, Rubik Mono, Monoton Neon (kèm bảng glyph + kerning + metrics).
- 9 layout: Auto Mix, Fill Frame, Center, Lower Third, 4 góc, Random Corners.
- 9 look: Solid, Outline, Shadow 3D, Glow, Stretch, Stack Repeat, Glitch, Gradient,
  Stretch 2.
- 8 animation: Cut, Pop, Slam, Slide Up, Slide Left, Typewriter, Flicker, Zoom.
- Background: Black, Cream, Alternate, Original, Transparent, Custom, White.
- Subject key: Input Alpha, Bright, Dark, Green, Blue, Whole Picture + threshold/softness,
  Subject Echo; Text Layer: In Front / Behind Subject / Inside Subject Only.
- Words: text tự do, đổi theo Every Beat / 2 Beats / Bar / Half Beat / Timer / Manual,
  In Order hoặc Random, Uppercase, Next Word / Restart Words.
- Universal arm64 + x86_64, không license/watermark.

## Build

```bash
./setup.sh      # lần đầu: FFGL SDK + patch macOS
./build.sh      # -> out/HS W BigWord.bundle
```

`build.sh` copy `assets/fonts.bin` vào `Contents/Resources/`. Plugin tự tìm file này
qua đường dẫn của chính bundle (dladdr), nên không cần cấu hình đường dẫn.

## Cài

```bash
rm -rf ~/Documents/"Resolume Arena"/"Extra Effects"/"HS W BigWord.bundle"
cp -R "out/HS W BigWord.bundle" ~/Documents/"Resolume Arena"/"Extra Effects"/
```

Thoát/mở lại Resolume, tab Effects, gõ "HS W BigWord".

## Cấu trúc

```
hs-bigword/
  assets/fonts.bin          12 font: atlas PNG + glyph + kern + metrics (đóng gói)
  assets/fonts/*.png        atlas gốc để tham chiếu
  assets/shaders/*.glsl     shader gốc trích từ 404 (common, msdf, text, bg, subject)
  src/Fonts.h               đọc fonts.bin, layout chữ, kerning, ink bounds
  src/Shaders.h             text/bg/subject/blit GLSL
  src/BigWord.cpp           31 param, word cycling, layout/look/animation, render
  docs/reverse-engineering.md  ghi chú REA + bảng param + cấu trúc dữ liệu font
```

## Ghi chú

- Atlas/glyph/kern/metrics được trích nguyên từ binary 404 nên hình chữ khớp bản gốc.
- Auto Mix dùng chu kỳ xác định (Fill → Center → Lower Third → Bottom Left → …),
  không tái tạo được chuỗi random nội bộ của bản gốc; các layout cụ thể thì khớp.
- Bản demo 404 có watermark TRIAL; HS không có.
