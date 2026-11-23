# HS PDF Reader

Source FFGL cho Resolume: biến một thư mục ảnh (hoặc một file PDF) thành slideshow có
transition, autoplay theo giây/BPM, nhiều layout và các hiệu ứng trình bày.

Bundle: `out/HS PDF Reader.bundle` (universal arm64 + x86_64, macOS 11+).

## Tính năng

- Ảnh: JPG/JPEG, PNG, BMP, GIF, TGA, PSD; PDF nhiều trang (pdfium).
- EXIF orientation, tự lọc ảnh trong thư mục, natural sort, Oldest/Newest/Shuffle.
- Watch Folder (kiểm tra thư mục mỗi 2 giây) + Jump To New.
- 9 transition: Cut, Fade, Slide, Push, Zoom, Wipe, Flip, Page Curl, Blur.
- 4 layout: Single, Two Up, Scroll Vertical, Scroll Horizontal.
- 5 kiểu fit: Fit, Fill, Stretch, Fit Width, Fit Height.
- Zoom 1–8x, Pan X/Y, Rotate 0/90/180/270, Margin, Spacing, Scroll Speed.
- Motion: Slow Zoom In/Out, Ken Burns.
- Background: Transparent / Color (HSV + alpha) / Blur Fill.
- Shadow, rounded Corners, Slide Number.
- Quality Sharp/Fast (giới hạn độ phân giải decode).
- 37 tham số, giữ đúng tên/thứ tự/default của 404 FX Slides để preset và MIDI cũ dùng lại (trừ Auto Play mặc định tắt).
- **Auto Play mặc định tắt**: trang chỉ đổi khi bấm Next Page/Fố Slide hoặc khi bật Auto Play.
- Khi chưa chọn file (hoặc file đang load/lỗi) plugin xuất **alpha = 0**: kéo vào layer không làm tối/che nội dung bên dưới.
- Background mặc định **Transparent**: chỉ trang PDF/ảnh hiện ra; có thể chọn Color/Blur Fill nếu muốn.
- Panel tham số hiển thị đúng kiểu `Page 13 / 104` (PDF) hoặc `Slide 3 / 40` (thư mục ảnh); ô giá trị hiện `13 / 104`.

## Build

```bash
./setup.sh     # lần đầu: clone FFGL SDK + áp patch
./build.sh     # -> out/HS PDF Reader.bundle
```

Yêu cầu: Xcode Command Line Tools (`clang`, `codesign`), `git`, macOS 11+.
`third_party/pdfium` phải có sẵn (libpdfium universal + headers). Bản build hiện tại dùng
pdfium prebuilt chính thức từ `bblanchon/pdfium-binaries` (BSD-3, xem license trong thư mục).

## Cài đặt

Copy `out/HS PDF Reader.bundle` vào:

```
~/Documents/Resolume Arena/Extra Effects/
```

rồi mở lại Resolume. Trong clip, chọn source **HS PDF Reader**, bấm **File** và chọn một ảnh
hoặc PDF; mọi ảnh cùng thư mục sẽ thành slide. Chưa chọn file thì output trong suốt hoàn toàn.

Thumbnail: `art/thumbnail-320x240.png` (đúng tỉ lệ 4:3 Resolume dùng) được nhúng vào bundle qua `src/ThumbnailPng.h`.

## Kiến trúc / hiệu năng

- Một worker thread dùng chung cho toàn bộ plugin instance: quét thư mục, đọc header,
  decode ảnh/PDF, resize, tạo thumbnail và ảnh blur. Render thread không chờ I/O.
- Mỗi trang chỉ decode **một lần**: kết quả full kèm thumbnail 256px + bản blur nhỏ;
  thumbnail hiện ngay, full texture upload sau (tối đa 3 texture / 28 MB mỗi frame).
- Cache texture LRU, ngân sách VRAM theo kích thước output (128 MB – 1.2 GB); trang
  không dùng bị giải phóng. Prefetch trước slide kế bên.
- Decode theo nhu cầu hiển thị (bucket 2^n, cap 8192 Sharp / 3072 Fast), không upload
  ảnh gốc khổng lồ khi không cần.
- Toàn bộ shader viết tay, không cấp phát trong vòng lặp render; text (số trang) chỉ
  rasterize lại khi nhãn hoặc kích thước thay đổi.
- Benchmark offscreen 300 frame (ảnh 4K, Blur Fill + Shadow + Corners + Slide Number):
  ~0.8 ms/frame ở 1920×1080, ~0.9–1.2 ms/frame ở 3840×2160 trên Apple Silicon.

## Giới hạn

- PDF có mật khẩu chưa hỗ trợ (báo lỗi rõ ràng).
- Page Curl dùng cho trang không xoay; trang Rotate 90/270 sẽ dùng Wipe thay thế.
- Ảnh lớn hơn cap chất lượng sẽ được resize (không giữ full-res vô hạn).
- Chỉ build/kiểm thử trên macOS; source dùng GLSL 4.10 và CoreText nên bản Windows cần
  thay phần text + build system.

## Thư viện

- FFGL SDK — Resolume (BSD-style, xem `ffgl-sdk/`).
- `stb_image`, `stb_image_resize2` — public domain / MIT.
- pdfium — BSD-3, `third_party/pdfium/LICENSE`.
- Không có watermark, license server hay mã của plugin khác; shader và phần xử lý ảnh
  trong dự án này được viết mới.
