# Reverse engineering notes — 404 FX Slides

Mục tiêu: xác định chính xác bề mặt tham số và hành vi cần có để HS PDF Reader tương thích
preset/MIDI và có đủ tính năng, không sao chép mã.

## Công cụ / phạm vi

- REA 6.8.0 (CLI) + Ghidra 12.1.4 PUBLIC headless.
- Target: `404 FX Slides.bundle/Contents/MacOS/404 FX Slides`, thin arm64.
  SHA-256 `04fbd02c5d5cc956adc0c948b5a96e31c3c056f930f89980d536b8808de2842f`.
- Dịch ngược toàn bộ: 918 hàm ra pseudocode; đối chiếu symbol C++ (binary còn local symbols).
- Ngoài ra dùng FFGL parameter API (paramdump) để đọc đúng thứ tự/kiểu/default/range/group
  và file extension mà plugin khai báo với host.

## Bề mặt tham số (đã khớp 1:1 trong HS PDF Reader)

37 tham số, 5 nhóm, đúng thứ tự:

| # | Tên | Kiểu | Default | Range / Options |
|---:|---|---|---|---|
| 0 | File | file | — | jpg jpeg png bmp gif tga psd (+ pdf trong bản HS) |
| 1–2 | Prev/Next Slide | event | 0 | — |
| 3 | Slide | standard | 0 | 0–1 (host hiển thị `k / N`) |
| 4–5 | First/Last Slide | event | 0 | — |
| 6 | Order | option | 0 | Name, Oldest First, Newest First, Shuffle |
| 7–8 | Watch Folder / Jump To New | bool | 1 / 0 | — |
| 9 | Transition | option | 1 | Cut, Fade, Slide, Push, Zoom, Wipe, Flip, Page Curl, Blur |
| 10 | Duration | standard | 0.8 | 0–3 s |
| 11 | Direction | option | 0 | Auto, Left, Right, Up, Down |
| 12–13 | Auto Play / Timing | bool/option | 0 / 0 (HS: Auto Play tắt mặc định) | Seconds, Beats (BPM) |
| 14 | Seconds | standard | 5 | 0.5–60 |
| 15 | Beats | option | 3 | 1, 2, 4, 8, 16, 32 (element values 0–5) |
| 16 | Loop | bool | 1 | — |
| 17 | Layout | option | 0 | Single, Two Up, Scroll Vertical, Scroll Horizontal |
| 18 | Fit | option | 0 | Fit, Fill, Stretch, Fit Width, Fit Height |
| 19–21 | Zoom / Pan X / Pan Y | standard | 1 / 0 / 0 | 1–8 / −1–1 / −1–1 |
| 22 | Rotate | option | 0 | 0, 90, 180, 270 (element values 0–3) |
| 23–25 | Margin / Spacing / Scroll Speed | standard | 0 / 0.02 / 0 | 0–0.4 / 0–0.25 / −1–1 |
| 26–27 | Motion / Motion Amount | option/standard | 0 / 0.5 | Off, Slow Zoom In, Slow Zoom Out, Ken Burns; 0–1 |
| 28 | Background | option | 2 | Transparent, Color, Blur Fill |
| 29–32 | BG Color (hue/sat/bri/alpha) | hue color | 0/0/0/1 | — |
| 33–34 | Shadow / Corners | standard | 0 / 0 | 0–1 |
| 35 | Slide Number | bool | 0 | — |
| 36 | Quality | option | 0 | Sharp, Fast |

Giữ đúng tên nhóm (`Slides`, `Transition`, `Auto Play`, `Layout`, `Look`), tên tham số và
element value để preset cũ và MIDI mapping không phải sửa. Ngoại lệ có chủ ý: `Auto Play`
mặc định tắt (0) để kéo vào không tự chạy trang.

## Kiến trúc quan sát được ở bản gốc

- `Player` + `Channel`: hàng đợi yêu cầu decode, worker thread; `wishesFor`, `idlePlan`,
  `doUploads`, `evict` cho thấy decode/upload bất đồng bộ và cache theo VRAM.
- `FolderDoc::scan/refresh/render`, `isImageFile`, `exifOrientation`, `stbi` + `stbir`:
  quét thư mục, đọc EXIF, decode ảnh, resize.
- `PdfDoc::render`, `FileReader`, `Decoded`: PDF bằng pdfium.
- `tiledInit/tileGeo` + `PageTex`: trang lớn được chia tile, upload dần.
- `layoutSlide/layoutScroll/dispSize/corners`, `motionXform`, `pageLabel`, `slidePages`:
  layout, fit, xoay, zoom/pan, motion, nhóm 2 trang.
- Shader nhúng trong binary: page (rounded, wipe, curl), blur nền (thumbnail + blur),
  rect (shadow/card), text (atlas số trang).
- `openImageFolder`, `refresh`, `Jump To New` + tham số Watch Folder cho thấy poll thư mục
  và thêm file mới.

## Cách HS PDF Reader triển khai lại

- Viết mới toàn bộ C++/GLSL; không copy source, shader hay chuỗi UI của bản gốc.
- Worker toàn cục: quét thư mục, đọc header/EXIF, decode ảnh/PDF, resize, tạo thumbnail
  256px + ảnh blur nhỏ trong cùng một lần decode.
- Render thread: upload có ngân sách (3 texture / 28 MB mỗi frame), cache LRU theo ngân sách
  VRAM tính từ kích thước output, prefetch slide kế bên, decode theo bucket 2^n.
- 9 transition và 4 layout viết theo hành vi quan sát + mô tả của nhà sản xuất, không dùng
  lại mã shader của bản gốc.
- Text số trang rasterize bằng CoreText, chỉ làm lại khi nhãn/kích thước đổi.
- Không license server, không watermark, không phụ thuộc plugin khác.

## Điểm khác / giới hạn có chủ ý

- Có thêm PDF (yêu cầu của dự án); bản gốc 1.0.1 khai báo file extension ảnh nhưng binary
  vẫn chứa pdfium.
- PDF có mật khẩu chưa hỗ trợ.
- Page Curl fallback sang Wipe khi trang đang xoay 90/270.
- Cap decode 8192 (Sharp) / 3072 (Fast) thay vì tile vô hạn; đổi lại VRAM/CPU ổn định hơn.
