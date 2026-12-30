# HS Wipe Pro

FFGL 2.1 effect cho Resolume: wipe theo hướng (UP/DOWN/RIGHT/LEFT) và theo 21 hình,
13 kiểu spread, trail, glow, dot screen, MIDI-friendly.

- 60 tham số, gồm Button Trigger, Composite và Clip Sync.
- Một pass fragment duy nhất, không FBO trung gian, không compute.
- Universal binary arm64 + x86_64, ad-hoc codesign.
- Chay tu Resolume 7.21 tro len (FFGL 2.1), macOS 10.13+ (Intel) / 11+ (Apple Silicon).

## Dùng trên clip trong Arena

- **Button Trigger** ngay trên UP. Chọn **Default** để bấm tay. Chọn UP, DOWN, RIGHT, LEFT, SHAPE WIPE, ALL hoặc RANDOM để chạy khi kích hoạt clip. STOP xóa các wipe đang chạy.
- **Composite → Transparent** xuất riêng phần wipe. Giữ Opacity của effect ở 100% và Blend Mode ở Alpha để Color Fade trên layer không nhuộm visual bên dưới khi wipe nghỉ. Over Input giữ cách trộn cũ.
- **Clip Sync** nhận Timeline chạy ngược một lần từ 1 về 0 trong 0,625 giây, khởi động lại khi trigger clip. Giữ thiết lập này để bấm lặp khi clip đang chạy. Có thể nhân đôi clip đã cấu hình ở Layer 14, cột 4 của RAPPER. Khi thêm plugin mới từ Effects, cần gắn Timeline này để nhận các lần bấm lặp vì Arena có thể giữ nguyên kết nối FFGL.

## Build

```bash
./setup.sh      # clone FFGL SDK đúng commit + apply patch build cho macOS
./build.sh      # -> out/HS Wipe Pro.bundle
```

`setup.sh` chỉ cần chạy lần đầu. Patch trong `patches/ffgl-macos-build.patch` sửa 2 chỗ
của SDK để build được ngoài Xcode:

1. `plugMain` cần `extern "C"` trên macOS (SDK gốc để C++ linkage nên host không `dlsym` được).
2. Tên tham số có dấu cách (`Spread Type`) không phải identifier GLSL hợp lệ → thêm
   `UniformName()` bỏ ký tự lạ khi sinh `uniform` và khi `shader.Set`.

## Cài

```bash
rm -rf ~/Documents/"Resolume Arena"/"Extra Effects"/"HS Wipe Pro.bundle"
cp -R "out/HS Wipe Pro.bundle" ~/Documents/"Resolume Arena"/"Extra Effects"/
```

Thoát và mở lại Resolume, rồi kéo effect từ tab Effects.

## Cấu trúc

```
hs-wipe-pro/
  src/WipePro.cpp      state machine (C++) + toàn bộ fragment shader
  build.sh             clang -> .bundle universal -> Info.plist -> codesign
  setup.sh             lấy FFGL SDK + patch
  patches/             patch build cho SDK
  tools/               harness test không cần Resolume (xem dưới)
  ffgl-sdk/            (gitignored) SDK sau khi setup
  out/                 (gitignored) sản phẩm build
```

## Test không cần Resolume

```bash
SDK=ffgl-sdk/source/lib/ffgl
clang++ -std=c++17 -DGL_SILENCE_DEPRECATION -I$SDK -framework OpenGL tools/hosttest.cpp -o /tmp/hosttest
/tmp/hosttest "out/HS Wipe Pro.bundle/Contents/MacOS/HS Wipe Pro"   # getInfo + 60 param + instantiateGL

/tmp/hosttest ... >/dev/null
clang++ -std=c++17 -DGL_SILENCE_DEPRECATION -I$SDK -framework OpenGL tools/cmp.cpp -o /tmp/cmp
/tmp/cmp "out/HS Wipe Pro.bundle/Contents/MacOS/HS Wipe Pro" /tmp/f 6 200 UP "UP Speed=0.2"
# -> /tmp/f.00.ppm ... để xem từng frame
/tmp/cmp "out/HS Wipe Pro.bundle/Contents/MacOS/HS Wipe Pro" --verify
```

| tool | việc |
|---|---|
| `glslcheck.cpp` | compile thử fragment shader bằng CGL offscreen |
| `hosttest.cpp` | giả lập host FFGL: info / danh sách param / instantiateGL |
| `cmp.cpp` | render A/B theo tên param, bắn event, xuất PPM từng frame |
| `animtest.cpp` | bắn event rồi render N frame cách nhau ms |
| `rendertest.cpp` | render + benchmark ms/frame ở mọi độ phân giải |
| `paramdump.cpp` | dump tên / kiểu / giá trị mặc định |
| `allcolortest.cpp` | test lan truyền màu (tính năng All Color đã bỏ) |

## Tham số

| Nhóm | Tham số |
|---|---|
| Nút (event) | UP, DOWN, RIGHT, LEFT, SHAPE WIPE, ALL, RANDOM, STOP |
| Spread | Spread Type, Spread Amount, Spread Scale, Spread Motion, Ripple Echoes (0-8), Echo Gap |
| Tốc độ | UP/DOWN/RIGHT/LEFT/SHAPE Speed |
| Shape | Shape Type (21 hình), Shape Fit, Shape Spin |
| Vị trí | Center X, Center Y |
| Màu | Color Mode (All/Individual/Mask/Rainbow), Mirror Mode, Main Color + 5 màu hướng |
| Nhìn | Trail, Softness, Glow, Dot Screen, Dot Scale, Area, Wipe Opacity |

## Hiệu năng (Apple Silicon, một pass full-screen)

| Độ phân giải | Có wipe | Không wipe |
|---|---|---|
| 1920x1080 | 0.65 ms | 0.55 ms |
| 3840x2160 | 1.65 ms | 1.44 ms |
| 7680x4320 | 5.47 ms | 4.54 ms |
| 11520x6480 | 11.88 ms | 9.73 ms |

## Ghi chú kỹ thuật

- Phase wipe: `ph = (now - start) / dur`, `dur = 1 / max(0.05, 2.43*speed - 0.08)`.
- Đầu wipe chạy `headPos = ph * (1 + Trail + Softness + Amount + extra)` nên cả dải lẫn
  đuôi trượt hẳn ra ngoài khung, không tắt ở mép.
- Biên dạng: `smoothstep(-soft, 0, behind) * pow(1 - smoothstep(0, trail, behind), 0.8)`.
- Shape làm việc trong không gian pixel, `rmx = 0.5 * min(width, height)`.
- Thời gian lấy từ đồng hồ nội bộ của plugin (giây). Resolume gửi `SetTime` bằng
  mili-giây nên không dùng trực tiếp.
- Start time của 20 slot (5 hướng × 4) truyền qua uniform float rời (`DirStart0..19`),
  không dùng uniform mảng vì driver OpenGL của Apple trả `-1` khi tra tên mảng.
