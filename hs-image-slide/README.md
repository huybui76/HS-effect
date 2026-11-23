# HS Image Slide

Source FFGL cho Resolume: biến một thư mục ảnh thành slideshow có transition, layout,
motion và các hiệu ứng trình bày. Bản image-only, không kèm PDF.

Bundle: `out/HS Image Slide.bundle` (universal arm64 + x86_64, macOS 11+, ~1.3 MB).

## Tính năng

- Ảnh: JPG/JPEG, PNG, BMP, GIF, TGA, PSD; EXIF orientation.
- Tự lọc ảnh trong thư mục, natural sort, Oldest/Newest/Shuffle.
- Watch Folder (kiểm tra mỗi 2 giây) + Jump To New.
- 9 transition: Cut, Fade, Slide, Push, Zoom, Wipe, Flip, Page Curl, Blur.
- 4 layout: Single, Two Up, Scroll Vertical, Scroll Horizontal.
- 5 kiểu fit: Fit, Fill, Stretch, Fit Width, Fit Height.
- Zoom 1–8x, Pan X/Y, Rotate 0/90/180/270, Margin, Spacing, Scroll Speed.
- Motion: Slow Zoom In/Out, Ken Burns.
- Background: Transparent / Color (HSV + alpha) / Blur Fill.
- Shadow, rounded Corners, Slide Number.
- Quality Sharp/Fast (giới hạn độ phân giải decode).
- 37 tham số, giữ tên/thứ tự/default của 404 FX Slides (preset/MIDI cũ dùng lại được).
- **Auto Play mặc định tắt**: chỉ tự sang trang khi bật.
- Khi chưa chọn file (hoặc đang load/lỗi) output **alpha = 0**: kéo vào layer không che nội dung khác.
- Background mặc định **Transparent**: chỉ ảnh hiện ra; có thể chọn Color/Blur Fill nếu muốn.
- Panel hiển thị `Slide 3 / 40` và ô giá trị `3 / 40`.

## Build

```bash
./setup.sh     # lần đầu: clone FFGL SDK + áp patch
./build.sh     # -> out/HS Image Slide.bundle
```

Yêu cầu: Xcode Command Line Tools (`clang`, `codesign`), `git`, macOS 11+.
Không cần pdfium, không cần CMake.

## Cài đặt

Copy `out/HS Image Slide.bundle` vào:

```
~/Documents/Resolume Arena/Extra Effects/
```

rồi mở lại Resolume. Chọn source **HS Image Slide**, bấm **File** và chọn một ảnh;
mọi ảnh cùng thư mục thành slide. Chưa chọn file thì output trong suốt hoàn toàn.

Thumbnail: `art/thumbnail-320x240.png` (4:3, đúng tỉ lệ Resolume) nhúng qua `src/ThumbnailPng.h`.

## Kiến trúc / hiệu năng

- Một worker thread dùng chung: quét thư mục, đọc header/EXIF, decode, resize, thumbnail
  và ảnh blur. Render thread không chờ I/O.
- Mỗi ảnh decode **một lần**; thumbnail 256px hiện ngay, full texture upload sau
  (tối đa 3 texture / 28 MB mỗi frame).
- Cache texture LRU theo ngân sách VRAM (128 MB – 1.2 GB), prefetch slide kế bên.
- Decode theo bucket 2^n (cap 8192 Sharp / 3072 Fast).
- Shader viết tay, không cấp phát trong vòng lặp render; text chỉ rasterize lại khi đổi.
- Benchmark offscreen 300 frame (ảnh 4K, Shadow + Corners + Slide Number):
  ~0.8 ms/frame @1920×1080, ~1.1 ms/frame @3840×2160 trên Apple Silicon.

## Giới hạn

- Chỉ ảnh; PDF dùng plugin **HS PDF Reader** riêng.
- Page Curl dùng cho trang không xoay; trang Rotate 90/270 dùng Wipe thay thế.
- Ảnh lớn hơn cap chất lượng sẽ được resize.
- Chỉ build/kiểm thử trên macOS; source dùng GLSL 4.10 + CoreText.

## Thư viện

- FFGL SDK — Resolume (BSD-style, `ffgl-sdk/`).
- `stb_image`, `stb_image_resize2` — public domain / MIT.
- Không watermark, không license server, không mã của plugin khác.
