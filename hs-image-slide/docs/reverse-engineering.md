# Reverse engineering notes — 404 FX Slides → HS Image Slide

Mục tiêu: tái tạo đúng bề mặt tham số và hành vi của 404 FX Slides bằng mã mới, phục vụ
preset/MIDI tương thích.

## Công cụ / phạm vi

- REA 6.8.0 (CLI) + Ghidra 12.1.4 PUBLIC headless.
- Target: `404 FX Slides.bundle/Contents/MacOS/404 FX Slides`, thin arm64.
  SHA-256 `04fbd02c5d5cc956adc0c948b5a96e31c3c056f930f89980d536b8808de2842f`.
- Phiên REA mới: 1.120 procedure, dịch ngược 916 hàm; đối chiếu symbol C++ và FFGL parameter API.
- Đọc trực tiếp: `dispSize`, `corners`, `pageLabel`, `layoutSlide`, `layoutScroll`,
  `motionXform`, `advance`, `drawBackground`, `drawSlide`.

## Bề mặt tham số

37 tham số, 5 nhóm, giữ nguyên tên/thứ tự/element value. Ngoại lệ có chủ ý:
`Auto Play` mặc định **tắt** (0) để kéo vào không tự chạy trang.

Các nhóm: `Slides`, `Transition`, `Auto Play`, `Layout`, `Look`.

Các điểm chính:
- File (jpg/jpeg/png/bmp/gif/tga/psd), Prev/Next/First/Last Slide, Slide 0–1.
- Order: Name / Oldest First / Newest First / Shuffle; Watch Folder; Jump To New.
- Transition 9 kiểu, Duration 0–3 s, Direction 5 kiểu.
- Auto Play, Timing Seconds/Beats, Seconds 0.5–60, Beats 1–32, Loop.
- Layout 4 kiểu, Fit 5 kiểu, Zoom 1–8, Pan, Rotate, Margin, Spacing, Scroll Speed.
- Motion 4 kiểu + amount; Background 3 kiểu; BG Color HSV+alpha; Shadow; Corners;
  Slide Number; Quality Sharp/Fast.

## Kiến trúc bản gốc (quan sát)

- `Player` + `Channel`: decode bất đồng bộ, `wishesFor`/`idlePlan`/`doUploads`/`evict`,
  cache texture theo VRAM.
- `FolderDoc::scan/refresh/render`, `exifOrientation`, stb_image + stbir; tiled upload.
- `layoutSlide/layoutScroll/dispSize/corners`, `motionXform`, `pageLabel`, `slidePages`.
- Shader nhúng: page (rounded/wipe/curl), blur nền, rect (shadow), text atlas.

## Cách HS Image Slide triển khai lại

- Viết mới toàn bộ C++/GLSL; không copy source/shader/chữ UI.
- Worker toàn cục: scan thư mục, header/EXIF, decode, resize, thumbnail 256px + blur nhỏ
  trong một lần decode.
- Render thread: upload có ngân sách, cache LRU theo kích thước output, prefetch slide kế.
- 9 transition, 4 layout, 5 fit viết theo hành vi + mô tả của nhà sản xuất.
- Text số trang bằng CoreText; panel hiển thị `Slide N / Total`.
- Trạng thái rỗng/đang load xuất alpha 0; Background mặc định Transparent.
- Không license server, không watermark.

## Đối chiếu render với bản gốc

Render cùng ảnh/params ở 1280×720 rồi so pixel: single Fit lệch trung bình ~2/255
(chủ yếu do watermark TRIAL của bản demo 404), Two Up/Scroll/Fill/Rotate/Zoom-Pan khớp
bố cục. Các điểm đã sửa theo pseudocode:

- Two Up scale cả nhóm theo cùng một hệ số, giữ tỉ lệ từng trang, spacing theo chiều cao trang.
- Pan dịch theo phần tràn (scaled − available), không phải nửa khung.
- Rotate 90/180/270 xoay bằng UV trong khung đã hoán tỉ lệ, không xoay hình học gây tràn.
- Motion: zoom ±18% × amount, Ken Burns zoom 4% + 18% và pan ±5% khung; tắt ở layout scroll.
- Scroll dùng cross-size × zoom cho kích thước trang và spacing.

## Khác biệt có chủ ý

- Không hỗ trợ PDF (dùng HS PDF Reader); bundle chỉ ~1.3 MB.
- Auto Play mặc định tắt.
- Page Curl fallback sang Wipe khi trang xoay 90/270.
- Cap decode 8192 (Sharp) / 3072 (Fast) thay vì tile vô hạn.
