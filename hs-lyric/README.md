# HS W Lyric

FFGL 2.1 effect cho Resolume Arena 7: cắt lyric theo phong cách poster music-video
trên nền nhạc — performer được "poster hoá" bằng màu accent, nền đỏ/đen chớp theo
nhịp, bóng đổ dài trên sàn, chữ lyric khổng lồ bật ra theo từng phách.

Dựng lại 1:1 từ **404 FX LyricCut 1.0.0 DEMO** (UID `X4LC`) bằng reverse engineering:
shader GLSL, 8 font MSDF nhúng, bảng glyph/kern/metrics, thứ tự tham số và toàn bộ
logic layout/motion/timing đều lấy nguyên từ binary.

## Tham số (39, bỏ `Status` của bản demo)

| # | Tên | Kiểu | Default | Ghi chú |
|---|-----|------|---------|---------|
| 0 | Look | option 9 | Auto Cut | Auto Cut, Natural, White Poster, Black Silhouette, Accent Silhouette, Accent Rim, Accent Offset, Negative, Tri-Tone |
| 1–3 | Accent Color | RGB | 0.97, 0.04, 0.04 | |
| 4 | Poster Threshold | float 0–1 | 0.30 | |
| 5 | Poster Detail | float 0–1 | 0.35 | |
| 6 | Rim Width | float 0–1 | 0.40 | |
| 7 | Offset X | float −0.08–0.08 | −0.012 | |
| 8 | Offset Y | float −0.08–0.08 | 0 | |
| 9 | Background | option 6 | Auto Flash | Auto Flash, Accent Color, Black, White, Custom Color, Transparent |
| 10–12 | Background Color | RGB | 0.08, 0.08, 0.09 | |
| 13 | Floor Shadow | float 0–1 | 0.70 | |
| 14 | Shadow Length | float 0–1 | 0.50 | |
| 15 | Shadow Slope | float 0.04–1 | 0.25 | |
| 16 | Floor Y | float 0–0.6 | 0.12 | |
| 17 | Auto Floor | bool | On | tự dò chân performer theo từng cột |
| 18 | Beat Flash | float 0–1 | 0 | |
| 19 | Words | text | `TELL\|ME\|WHY\|BABE\|SAME` | tách bằng `\|` hoặc `/` |
| 20 | Show Words | bool | On | |
| 21 | Font | option 8 | Montserrat Black Italic | Archivo Black, Inter Black, Anton, League Gothic, Kanit/Barlow/Montserrat Black Italic, Inter Bold |
| 22 | Word Size | float 0.03–0.7 | 0.12 | |
| 23 | Word Width | float 0.5–2.5 | 1.60 | giãn chữ theo chiều ngang |
| 24 | Word Y | float −0.2–1 | 0.13 | baseline |
| 25 | Word X | float −0.5–0.5 | 0 | |
| 26 | Word Layout | option 5 | Auto Vary | Auto Vary, Fill Width, Center, Left, Right |
| 27 | Word Motion | option 5 | Static | Slide, Pop, Wipe, Static, Random |
| 28 | Word Gaps | float 0–1 | 0.40 | tỉ lệ phách bỏ trống chữ |
| 29 | Word Layer | option 3 | Behind Performer | Behind Performer, In Front, Alternate |
| 30–32 | Word Color | RGB | 1, 1, 1 | |
| 33 | Change Every | option 4 | 1 Beat | 1 Beat, 2 Beats, 1 Bar, 2 Bars |
| 34 | Next | event | | nhảy từ tiếp theo |
| 35 | Subject Key | option 6 | Input Alpha | Input Alpha, Bright, Dark, Green Screen, Blue Screen, Whole Picture |
| 36 | Key Threshold | float 0–1 | 0.35 | |
| 37 | Key Softness | float 0–0.5 | 0.08 | |
| 38 | Mix | float 0–1 | 1.0 | |

## Ghi chú hành vi (đo từ bản gốc)

- `Look = Auto Cut` chạy chu kỳ 16 bước: `4,1,1,7,2,1,0,0,1,5,4,1,7,3,1,6`.
- `Background = Auto Flash`: nền accent cho look Natural / Black Silhouette / Negative,
  look White Poster dùng accent 2/3 số phách; còn lại nền đen.
  `Accent Color`: nền accent trừ look Accent Silhouette (nền đen).
- Timing: step = beat / (1, 2, 4, 8) cho Change Every; animation chữ dài 0,16 s ease-out-cubic.
- Word Layout Auto Vary: `Left, Center, Left, Fill Width, Right, Fill Width` theo step % 6.
- Word Motion Wipe: `uWipe = (x + ease*width)/W` (xoá phải), Slide có 5 vệt mờ phía sau.
- Floor shadow: chiếu silhouette lên dải `y < FloorY`, dài theo `Shadow Length*2.2+0.3`.
- Auto Floor: quét 96 cột (bước 0,85H/160), lấy min rồi làm mượt `1-exp(-dt*8)`.

## Build

```sh
./setup.sh   # clone FFGL SDK, patch cho macOS
./build.sh   # ra out/HS W Lyric.bundle (universal arm64 + x86_64)
```

## Cài

Copy `out/HS W Lyric.bundle` vào `~/Documents/Resolume Arena/Extra Effects/`.

## Assets

- `assets/fonts.bin` — 8 font MSDF (atlas PNG + glyph + kern + metrics) trích từ binary
- `assets/fonts/*.png` — atlas gốc để tham chiếu
- `assets/shaders/*.glsl` — 8 shader trích nguyên văn (nguồn của `src/Shaders.h`)
- `docs/reverse-engineering.md` — chi tiết RE

Hash bản cài (universal): `e14cb9aaf1d538fea8d61f851ef5c1863504e5f273535c6b7dd334ea6644f9c9`
