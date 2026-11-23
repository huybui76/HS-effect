# HS Make Color

Source FFGL cho Resolume: máy tạo màu (colour generator) với 7 style, 63 palette,
12 mode, 5 layout, motion/BPM, shape và color output.

Bundle: `out/HS Make Color.bundle` (universal arm64 + x86_64, macOS 11+).

## Tính năng

- Style: Solid, Combo Split, Gradient, Radial, Angular, 60-30-10, 7 Color.
- 63 palette dựng sẵn (Combo/60-30-10/Gradient/Space/Red/Clip/Rainbow/LED/Fire/Ice/
  Vaporwave/Cyberpunk/Gold/Tet/Vietnam/Wedding/Christmas/Deep Ocean/Club Neon/Mono White)
  + Custom màu A–H (HSV).
- Color Count: Auto hoặc 1–8 màu.
- 7 Color: 10 bộ 7 màu (Rainbow 7, LED RGBYCMW, Neon, Pastel, Warm, Cool, Fire, Ice,
  Tet, Club) với 12 mode (Run/Wave/Jump/Fade/Strobe/Chase/Rings/Spin/Breath/
  Segments/Twinkle/Fill) và 5 layout (Full/Strip H/Strip V/Border/Circle).
- Motion: Speed, Direction (Angle/4 hướng), BPM Sync (4 bars → 1/4 beat), Spin, Reverse,
  Restart.
- Shape: Scale, Angle, Softness, Count, Bands, Blend, Gap, Tail, LED Pixels,
  Strip Pos/Size, Center X/Y.
- Color Out: Brightness, Saturation, Hue Shift.
- 61 tham số, giữ đúng tên/thứ tự/default của 404 Full Color Source (bỏ 5 tham số License).
- Link A–D giữ nguyên (tag để effect Follow dùng sau này).

## Build

```bash
./setup.sh     # lần đầu: clone FFGL SDK + áp patch
./build.sh     # -> out/HS Make Color.bundle
```

Không cần pdfium/CMake; chỉ Xcode CLT + git.

## Cài đặt

Copy `out/HS Make Color.bundle` vào `~/Documents/Resolume Arena/Extra Effects/`
rồi mở lại Resolume. Chọn source **HS Make Color**.

Thumbnail: `art/thumbnail-320x240.png` (4:3) nhúng qua `src/ThumbnailPng.h`.

## Kỹ thuật

- Một fragment shader GLSL 4.10 vẽ toàn bộ style/7-color; CPU tính palette, phase,
  ma trận hue, hướng và extent mỗi frame.
- Palette RGB trích từ dữ liệu bản gốc (63 bảng + 10 bộ 7 màu), màu custom chuyển HSV→RGB.
- Phase: Speed curve + rate theo style; BPM Sync dùng BPM; Spin quay toàn bộ style;
  Restart reset phase; motion blur lấy mẫu phase cũ khi chạy nhanh.
- Không license server, không watermark, không phụ thuộc plugin khác.

## Giới hạn

- Link A–D hiện chỉ là tham số tag; effect “Follow” sẽ làm ở bản HS Make Color Effect.
- Motion blur là xấp xỉ theo tốc độ phase (1–6 mẫu), không phải pipeline tile của bản gốc.
- Chỉ build/kiểm thử macOS.

## Thư viện

- FFGL SDK — Resolume (BSD-style).
- `stb_image` — public domain/MIT (chỉ dùng decode thumbnail).
- Không mã nguồn/shader nào copy nguyên văn từ plugin khác.
