# HS Effect

Các effect FFGL cho Resolume do Bùi Quang Huy làm.

Các bản FFGL cho macOS nằm trong [HS COMPLETE](HS%20COMPLETE/). Để biên dịch Wipe RGB hoặc HS Wipe Pro 1, chạy `bash hs-wipe-pro/setup.sh` từ thư mục gốc rồi chạy `bash wipe-rgb/build.sh` hoặc `bash hs-wipe-pro-1/build.sh`.

| Effect | Mô tả |
|---|---|
| [Wipe RGB 1.6](wipe-rgb/) | Đọc hướng Chaser, mặt nạ tối đa 4K, Auto Reverse và hai ô chọn màu Out Color, Return Color. |
| [HS Wipe Pro 1](hs-wipe-pro-1/) | Chọn Native hoặc Max 4K để giảm tải khi chạy composition lớn. |
| [HS Saber 1](hs-saber-1/) | Dự án Resolume Wire kèm shader ISF. |
| [`hs-wipe-pro`](hs-wipe-pro/) | Wipe theo hướng / theo hình, 13 kiểu spread, trail, glow, 57 tham số |
| [`hs-make-color`](hs-make-color/) | Colour generator: 7 style, 63 palette, 7 Color (12 mode × 5 layout), motion/BPM, shape, color out, 61 tham số |
| [`hs-color-fx`](hs-color-fx/) | Colour effect cho input: Source Color (Own/Follow A–D), Apply, Color, Tone, Palette Map, 126 tham số |
| [`hs-bigword`](hs-bigword/) | Giant beat words: 12 font MSDF, 9 layout, 9 look, 8 animation, subject key/echo, 31 tham số |
| [`hs-lyric`](hs-lyric/) | Lyric cut poster music-video: 9 performer look + accent/den chop nhip, bong san, chu lyric khong lo theo phach, 8 font MSDF, 39 tham so |
| [`hs-image-slide`](hs-image-slide/) | Slideshow ảnh: 9 transition, 4 layout, autoplay giây/BPM (mặc định tắt), watch folder, page curl, trong suốt khi chưa có file, 37 tham số |
| [`hs-pdf-reader`](hs-pdf-reader/) | Đọc PDF/ảnh như slideshow: 9 transition, 4 layout, autoplay giây/BPM, watch folder, page curl, trong suốt khi chưa có file, 37 tham số |

## Bản cài sẵn

Thư mục [`HS COMPLETE`](HS%20COMPLETE/) chứa các `.bundle` đã build xong — copy sang máy khác
là cài được, không cần build lại. Trong đó có `Cai dat (Mac).command` để cài 1 click vào
`~/Documents/Resolume Arena/Extra Effects/`.

## Build một effect

```bash
cd hs-wipe-pro
./setup.sh        # lần đầu: lấy FFGL SDK + patch
./build.sh        # -> out/HS Wipe Pro.bundle
```

Yêu cầu: Resolume 7.21+ (HS PDF Reader cần 7.28+ cho FFGL 2.3), macOS 11+ (universal), Xcode Command Line Tools (`clang`, `codesign`), `git`.
Không cần Xcode full, không cần CMake.
