# HS W Lyric — reverse engineering notes

Target: `404 FX LyricCut Demo 1.0.0 macOS / VJ404FX_LyricCut.bundle`
(FFGL 2.1 effect, UID `X4LC`, universal arm64+x86_64, 12 MB).
Clone: `HS W Lyric` (UID `HSLY`), không watermark, bỏ tham số `Status`.

## Công cụ

- `lipo -thin` tách slice arm64/x86_64.
- Ghidra 12.1.4 headless (JDK 21) → decompile C toàn bộ hàm (`DecompileAll.java`).
- Symbol C++ không bị strip: `LyricCut::initEffect/render/drawWord/parseWords`,
  `fx::Font::load/layout/inkBounds`, `fx::TextMesh::addQuad4Full`, `fx::Fbo`, `fx::Gpu`.
- Shader lưu dạng GLSL string, PNG atlas nhúng trực tiếp.

## Cấu trúc dữ liệu nhúng

FontData (mỗi font, địa chỉ symbol `k*_font`):

| off | kiểu | ý nghĩa |
|-----|------|---------|
| 0x00 | char* | tên font |
| 0x08 | u8* | PNG atlas |
| 0x10 | u64 | kích thước PNG |
| 0x18 | u32,u32 | atlasW, atlasH |
| 0x20 | f32 | pxRange (10.0) |
| 0x28 | Glyph* | mảng glyph (40 byte/entry) |
| 0x30 | u32 | số glyph |
| 0x38 | Kern* | mảng kern (12 byte/entry) |
| 0x40 | u32 | số kern |
| 0x44 | f32×4 | metrics: ascent, descent, lineHeight, capHeight |

Glyph: `i32 cp, f32 adv, f32 qx0,qy0,qx1,qy1, i32 ax0,ay0,ax1,ay1`.
Kern: `f32 a, b, v`.

8 font theo thứ tự option: Archivo Black, Inter Black, Anton, League Gothic,
Kanit Black Italic, Barlow Black Italic, Montserrat Black Italic, Inter Bold.
Default option = 6 (Montserrat Black Italic).

`assets/fonts.bin` (HSLY v1): magic, version, count, rồi mỗi font
`name[64] | i32 atlasW | i32 atlasH | f32 pxRange | f32 m1..m4 | i32 glyphCount |
i32 kernCount | glyph[] | kern[] | u32 pngSize | png`.

## Shader

8 shader trích nguyên văn vào `assets/shaders/`, `src/Shaders.h` nhúng y hệt:

| file | vai trò |
|------|---------|
| 01 | `lc_bg`: pass 0 nền + flash, pass 1 bóng sàn |
| 02 | `lc_person`: 8 look poster |
| 03 | `lc_word`: chữ MSDF, `uWipe` |
| 04 | `lc_cols`: dò chân theo 96 cột |
| 05 | `lc_feet`: gộp cột → đường sàn, làm mượt `uEase` |
| 06 | fullscreen VS (`gl_VertexID`) |
| 07 | text VS (aPosUV/aA/aB) |
| 08 | biến thể chữ có viền (không dùng trong effect này) |

Common GLSL (noise/hash/luma/hsv/unpremul/matteOf/despill) lấy nguyên văn.

## Params (initEffect, 0..38 + Status 39)

| # | tên | loại | default | min/max |
|---|-----|------|---------|---------|
| 0 | Look | option 9 | 0 | Auto Cut…Tri-Tone |
| 1–3 | Accent Color | color | 0.97/0.04/0.04 | |
| 4 | Poster Threshold | float | 0.30 | 0–1 |
| 5 | Poster Detail | float | 0.35 | 0–1 |
| 6 | Rim Width | float | 0.40 | 0–1 |
| 7 | Offset X | float | −0.012 | −0.08–0.08 |
| 8 | Offset Y | float | 0 | −0.08–0.08 |
| 9 | Background | option 6 | 0 | Auto Flash…Transparent |
| 10–12 | Background Color | color | 0.08/0.08/0.09 | |
| 13 | Floor Shadow | float | 0.70 | 0–1 |
| 14 | Shadow Length | float | 0.50 | 0–1 |
| 15 | Shadow Slope | float | 0.25 | 0.04–1 |
| 16 | Floor Y | float | 0.12 | 0–0.6 |
| 17 | Auto Floor | bool | 1 | |
| 18 | Beat Flash | float | 0 | 0–1 |
| 19 | Words | text | `TELL\|ME\|WHY\|BABE\|SAME` | |
| 20 | Show Words | bool | 1 | |
| 21 | Font | option 8 | 6 | |
| 22 | Word Size | float | 0.12 | 0.03–0.7 |
| 23 | Word Width | float | 1.60 | 0.5–2.5 |
| 24 | Word Y | float | 0.13 | −0.2–1 |
| 25 | Word X | float | 0 | −0.5–0.5 |
| 26 | Word Layout | option 5 | 0 | Auto Vary, Fill Width, Center, Left, Right |
| 27 | Word Motion | option 5 | 3 | Slide, Pop, Wipe, Static, Random |
| 28 | Word Gaps | float | 0.40 | 0–1 |
| 29 | Word Layer | option 3 | 0 | Behind Performer, In Front, Alternate |
| 30–32 | Word Color | color | 1/1/1 | |
| 33 | Change Every | option 4 | 0 | 1 Beat, 2 Beats, 1 Bar, 2 Bars |
| 34 | Next | event | | |
| 35 | Subject Key | option 6 | 0 | Input Alpha…Whole Picture |
| 36 | Key Threshold | float | 0.35 | 0–1 |
| 37 | Key Softness | float | 0.08 | 0–0.5 |
| 38 | Mix | float | 1 | 0–1 |
| 39 | Status | text "DEMO" | | bản clone bỏ |

Nhóm param: Performer (0–8), Background (9–18), Words (19–32), Timing (33–34),
Subject (35–38).

## Logic đã dựng lại

- **run/step**: `step = floor(beat / {1,2,4,8})`; nguồn beat là `barPhase*4 + bars*4`
  khi host cung cấp, else tích phân `dt*bpm/60`. `Next` cộng 1 step.
- **autoLook(step)**: `seq[step & 15] = {4,1,1,7,2,1,0,0,1,5,4,1,7,3,1,6}`.
- **Background Auto Flash**: accent khi look ∈ {0 Natural, 2 Black Silhouette,
  6 Negative} hoặc (look 1 White Poster và `step%3 != 0`); ngoài ra đen.
  **Accent Color**: accent trừ look 3 (Accent Silhouette).
  (Điều kiện `step%3` trong binary là magic-number unsigned; đã kiểm chứng
  `0x5555…54 < step * -0x5555…55 + 0x2AAA…AA` ⇔ `step % 3 != 0`.)
- **flash**: `exp(-6*frac(beat)) * BeatFlash`, màu trắng.
- **drawWord**:
  - word index `step % words.size()` (đã xử lý số âm).
  - `em = min(W,H) * WordSize / capHeight` (metric thứ 3).
  - layout in em, `inkBoundsInk` pad `(pxRange/2+2) * quadH / (rectH*atlasH)`.
  - layout 1 Fill Width: scale em để rộng `W*1.08`, kẹp `[em, em*1.9]`, thêm giới hạn
    chiều cao `(H*0.97 - baselineY)/inkY1`; layout 3 Left `-0.02W`; 4 Right `1.02W - w`;
    else center `(W-w)/2`; cộng `W*WordX`.
  - Auto Vary: `Left, Center, Left, Fill Width, Right, Fill Width` theo `step % 6`.
  - motion Random: `int(hash(step*1.37)*3)`.
  - tiến trình `t = clamp(accum/0.16)`, `ease = 1-(1-t)^3`;
    Slide `offX = ±(1-ease)*0.45W` + 5 vệt alpha 0.16…0.36 offset `-(1-ease)*0.035W*k`;
    Pop `scale = 1.25 - 0.25*ease`; Wipe `uWipe = (x + ease*w)/W`; Static không đổi.
  - scale quanh `(centerX, centerY = baseline + capHeight*em/2)`.
- **Word Gaps**: `hash(step*0.613+4.1) < Gaps` → bỏ chữ phách đó.
- **Word Layer**: 0 = chữ vẽ trước silhouette (nằm sau), 1 = sau (nằm trước),
  2 Alternate = theo `step & 1`.
- **Auto Floor**: FBO 96×1 `lc_cols` → FBO 1×1 `lc_feet` ping-pong, blend vào
  `uFeet`; shader nền dùng `texelFetch` lấy `floorY`.
- **Mix**: pass cuối blend hằng số alpha `1-Mix` với look = −1 (pass-through input).

Vị trí nhớ trạng thái trong bản gốc (dùng khi đối chiếu):
`0x4a8` font index, `0x4b0/0x4b8` words vector, `0x4c8` text cache, `0x4d0` last step,
`0x4d8` accum, `0x4e0` manual Next count, `0x434` feet ping-pong index.

## Đối chiếu A/B

fxtest (OpenGL 4.1 core, đọc lại pixel rồi lật) so sánh trực tiếp:

- 8 font, Size 0.2/0.5, Width 1.0/2.5, Word Y/X, 5 layout: bbox & khối lượng pixel
  trùng khít (chênh ≤ 1 px, ≤ 1 % diện tích do watermark).
- 9 look: trung vị màu silhouette bên trong trùng tuyệt đối.
- 6 background: pixel nền trùng tuyệt đối.
- 4 Word Motion + 4 Change Every: hội tụ về cùng trạng thái sau ~8 frame.
- Auto Floor (Low/High) + Floor Shadow: vùng bóng trùng trong 2 px.
- Chỉ khác biệt còn lại là watermark `TRIAL - 404VJ.COM` của bản DEMO.

Hash bản cài: `e14cb9aaf1d538fea8d61f851ef5c1863504e5f273535c6b7dd334ea6644f9c9`
