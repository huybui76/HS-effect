# AB TEST — 404 FX BigWords (A) vs HS W BigWord (B)

## Bước 0 — Bàn test & hiệu chuẩn

### Backup
- Đã lưu: `/Users/huy/Documents/Resolume Arena/compositions/FILE CHUẨN - ABTEST BACKUP.avc`
  (lệnh `composition save_as`, xác nhận người dùng).
- Composition gốc trên đĩa: `/Users/huy/Documents/Resolume Arena/compositions/FILE CHUẨN.avc` — không ghi đè.

### Bàn test
- Deck 2 đổi tên `AB TEST`, active. Deck 1 "main" giữ nguyên.
- Tạo 2 layer top-level: #25 "AB A", #26 "AB B".
- Nguồn: `assets/subject_alpha.png` (hình bóng alpha), sau đó `assets/subject_green.png`
  (hình bóng xanh để tách watermark trắng của bản demo).
- Ẩn show: bypass Group 1–4 và Layer 24. Không sửa clip/effect của show.
- Transport **Pause** để đóng băng watermark/động.

### Hiệu chuẩn nhiễu nền
- A trên layer 25, chụp 2 lần khi **đang chạy**:
  `iter_001/calib/A.png`, `A2.png` → mean 7.653/255, max 248, 6.84% pixel >8
  (`metrics_A_A2.json`, `diff_A_A2_x10.png`).
  Nguyên nhân: watermark TRIAL động theo thời gian (vị trí chữ TRIAL và vạch nền đổi).
- A chụp 2 lần khi **Pause**: `A3_paused.png`, `A4_paused.png` → **mean 0.000, max 0**
  (`metrics_A_paused_repeat.json`).
  → **Mức nhiễu nền của quy trình = 0** khi transport pause. Mọi sai khác >0 sau đây là thật.
- Thử bench Difference (A trên cả 2 layer, layer 26 blend Difference): không dùng được vì
  solo của Resolume là độc quyền (solo layer 26 làm layer 25 ẩn), nên ảnh composition
  bằng đúng layer 26. Đã chuyển sang **chụp từng bên trên cùng một layer 25**, cùng nguồn,
  cùng thời điểm pause.

## Bước 1 — Cấu trúc tham số

Đã đọc bằng MCP trên instance A (layer 25) và probe `choice_index` để lấy đủ thứ tự:

| Tham số | A (index → tên) | B trước sửa | Kết luận |
|---|---|---|---|
| Change | 0 Every Beat, 1 Every 2 Beats, 2 Every Bar, 3 Every Half Beat, 4 Timer, 5 Manual | giống | OK |
| Layout | 0 Auto Mix, 1 Fill Frame, 2 Center, 3 Lower Third, 4 Top Left, 5 Top Right, 6 Bottom Left, 7 Bottom Right, 8 Random Corners | giống | OK |
| Look | 0 Solid, 1 Outline, 2 Shadow 3D, 3 Glow, 4 Stretch, 5 Stack Repeat, 6 Glitch, 7 Gradient | giống | OK |
| Animation | 0 Cut, 1 Pop, 2 Slam, 3 Slide Up, 4 Slide Left, 5 Typewriter, 6 Flicker, 7 Zoom | giống | OK |
| Background | 0 Black, 1 Cream, 2 Alternate Black/Cream, 3 Original, 4 Transparent, 5 Custom, 6 White | giống | OK |
| Subject Key | 0 Input Alpha, 1 Bright, 2 Dark, 3 Green, 4 Blue, 5 Whole Picture | giống | OK |
| Font | 0 Anton … 11 Monoton Neon | giống | OK |
| **Text Layer** | **0 Behind Subject, 1 In Front, 2 Inside Subject Only** | 0 In Front, 1 Behind, 2 Inside | **SAI thứ tự → đã sửa** |
| **Word Time** | 0.6 (0.1–**5**) | 0.6 (0.1–**4**) | **SAI max → đã sửa** |
| Status | string "DEMO…" | không có | giữ bỏ (license/watermark, theo chuẩn HS) |

Ghi chú: Resolume đang giữ binary B cũ trong bộ nhớ; các sửa trên cần restart Resolume
để nạp. Ảnh A/B dưới đây dùng B cũ (Text Layer set theo tên nên vẫn so được phần render).

## Bước 2 — Đo layout A (đã làm)

Điều kiện: từ "TEST", Font Anton, Size 1, Background Black, Subject Key Bright + threshold 0.99
(ẩn hình bóng), Text Layer In Front, transport Pause, monitor 200×113.
Ảnh: `iter_001/calib/A_{center,lower,fill,tl,tr,bl,br}_s1.png`; số đo: `metrics_A_layouts_TEST_s1.json`.

| Layout | bbox đỏ (x0,x1,y0,y1) | w | h | %W | %H |
|---|---|---|---|---|---|
| Center | 52,140,31,81 | 89 | 51 | 44.5 | 45.1 |
| Lower Third | 8,189,59,78 | 182 | 20* | 91.0 | 17.7* |
| Fill Frame | 4,193,6,106 | 190 | 101 | 95.0 | 89.4 |
| Top Left | 6,106,3,56 | 101 | 54 | 50.5 | 47.8 |
| Top Right | 92,192,3,56 | 101 | 54 | 50.5 | 47.8 |
| Bottom Left | 6,106,56,109 | 101 | 54 | 50.5 | 47.8 |
| Bottom Right | 92,192,56,109 | 101 | 54 | 50.5 | 47.8 |

\* Lower Third bị **cắt dưới khung**: chữ fit ~91%W, đỉnh ở ~48%H (tính từ đáy), phần dưới
tràn ra ngoài. Không phải chữ nhỏ.

Center theo Size: bbox cao 25 / 51 / 75 px ở Size 0.5 / 1.0 / 1.5 → tuyến tính.
`metrics_A_center_size.json`.

### Suy ra quy tắc đã áp vào B
- Center: `em = H * 0.41 * Size`, căn giữa (không fit theo bề rộng).
- Lower Third: fit `0.91W`, đỉnh ink tại `0.48H` (cho phép cắt dưới).
- Fill: fit `min(0.95W, 0.90H)`.
- Góc: fit `min(0.505W, 0.478H)`, lề 3% / 3.54%.
- Bỏ clamp “giữ trong khung” (A cố ý cắt ở Lower Third).
- Hash B mới: `1d8b9de187a79884c416d3063a33aa67410b8d1630ee3df4673cec59ce2f3943`.

## Trạng thái
- Nhiễu nền: **0** (pause) / 7.653 (chạy, do watermark động).
- Đã sửa: thứ tự Text Layer, max Word Time, quy tắc layout đo được.
- Cần: restart Resolume để nạp B mới → chụp lại A/B từng layout, đo residual (mask watermark).

## Iter 002 — đo A cho layout/look và sửa B

A trên layer 25, từ "PLAYING", Anton, Size 1, nền Black, Subject Bright 0.99 (ẩn hình bóng),
Text Layer In Front, transport Pause. Ảnh: `iter_002/A_*.png`.

### Đo A
- **Lower Third**: chữ nằm dưới 1/2, **trải hết bề ngang khung** (x≈0..200), chiều cao chữ
  giữ nguyên (~50px/113) → 404 **kéo X không đều** (stretch ngang), không phải fit đều.
- **Fill Frame**: chữ phủ **95%W × 89%H** (đo TEST) → scale X và Y **độc lập**.
- **Outline**: viền đỏ mảnh, rỗng ruột, một lớp viền sạch.
- **Shadow 3D**: extrusion **đỏ sẫm** lệch **phải + xuống**, front đỏ sáng.
- **Stretch**: chữ **rộng ra, thấp xuống** (stretch ngang, không phải kéo dọc).
- **Stack Repeat**: nhiều bản **cùng cỡ**, xếp **trên/dưới**, bản giữa sáng, các bản khác tối.
- **Glitch**: cắt thành **dải ngang**, mỗi dải lệch X nhẹ; không lệch từng chữ.

### Sửa B (hash `e72cb64c1f3d7aa37ebbd6f68ebfe5305431d154ec72f790272fed2456c5ebd1`)
- Layout: scale X/Y **độc lập** cho từng layout (Fill 0.95W×0.90H, Center em=0.41H,
  Lower Third cao 0.45H + stretch X = W, góc 0.505W×0.478H). Size nhân vào target.
- Outline: `uOutlinePx = inkH * 0.022` (mảnh như A).
- Shadow 3D: 8 lớp lệch **+x, -y**, color scale **0.45**, front sáng.
- Stretch: `sx=1.14, sy=0.60` (rộng/thấp).
- Stack Repeat: 5 bản **cùng cỡ**, cách `0.95*inkH`, bản giữa sáng, còn lại 0.45.
- Glitch: cắt **10 dải ngang**, lệch X `±0.055*em` theo hash band+time.
- Bỏ clamp giữ trong khung (A cố ý cắt ở Lower Third).

Cần restart Resolume để nạp B mới; sau đó chụp lại `iter_002/B_*` và đo bằng `measure.py`.

### Sửa tiếp sau khi đo look (hash `6623ffe990687a85684dbc7d7f6a6255b8b9838f001ad813434cb14b6536c597`)
- **Text Layer compositing**: 0=Behind phải vẽ text trước rồi subject đè lên; 1=In Front vẽ
  subject trước rồi text; 2=Inside mask. Trước đây 0/1 bị ngược → sửa.
- **Center**: nâng em lên `0.50*H*Size` (đo lại: TEST đỏ 89×51 khớp A; B cũ 135×41 với PLAYING).
- **Lower Third**: không fit đều; dùng `em=0.18*H*Size` (dải mỏng) + **stretch X = W**,
  đáy ink ở `0.31H` → dải rộng, nằm dưới 1/2 như A.
- **Fill**: stretch độc lập `1.05W × 1.12H` (bù phần padding của quad so với ink đỏ).
- **Góc**: `0.56W × 0.53H` (bù padding; A đo đỏ 101×54).
- **Outline**: `uOutlinePx = inkH*0.022` — viền mảnh, rỗng ruột (kiểm 640: sạch).
- **Shadow 3D**: 8 lớp, lệch +X/-Y, màu 0.45, front sáng.
- **Stretch**: `sx=1.14, sy=0.60` — rộng và thấp như A.
- **Stack Repeat**: 5 bản cùng cỡ, cách `0.95*inkH`, giữa sáng, ngoài tối 0.45.
- **Glitch**: 10 dải ngang, lệch X `±0.055*em` theo hash(band+time) — không còn chồng chữ.

B offline kiểm tại 640: outline rỗng, shadow extrusion, stretch rộng/thấp, stack 5 bản,
glitch dải ngang (xem `iter_002/B_looks_640.png`). Bản cài cần restart Resolume để nạp.

## Iter 003 — Letter Spacing & Stack Repeat color

A trên layer 25, PLAYING, Center, Solid, nền Black, Subject Bright 0.99, Pause.

### Đo A
- **Letter Spacing 0 → 0.4**: bề rộng tổng gần như giữ (~95%W) nhưng **glyph nhỏ lại, khe hở rộng ra**
  → A **fit trần bề rộng**; khoảng thêm thô ~0.08em/khe (khớp mapping B `value*H*0.1`).
  B cũ không có trần nên chữ bị **cắt hai mép**, nhìn như ít tách.
- **Stack Repeat**: màu bản giữa (223,20,28); bản trên/dưới median (90,8,11) → scale **0.40**.

### Sửa B (hash `1877ed551b700e6f1dca9e53e83961b3c6c392fdeba658e90aa3bf55e9049953`)
- Center: thêm **fit cap 95%W** sau khi áp letter spacing → chữ co lại, khe hở rõ, không cắt mép.
- Stack Repeat: color scale **0.40** (khớp A), vẫn 5 bản cùng cỡ, cách 0.95*inkH.
- Verify offline 640: stack có bản trên/dưới đỏ sẫm; spacing 0.4 tách rõ và nằm trong khung
  (`/tmp/bwtest/v5.png`).

### Iter 003b — Letter Spacing thực sự quá nhỏ
- Đo A: BABE, Center, **Size 0.5**, nền đen, Pause.
  - spacing 0: bbox rộng ~70px (200px);
  - spacing 0.4: bbox rộng ~140px → thêm **~23px/khe ở 200** ≈ **233px/khe ở 1080**.
  - Mapping đúng xấp xỉ `value * H * size` (0.4*1080*0.5 = 216px).
- B cũ dùng `value * H * 0.1` → chỉ 43px ở Size 1, **nhỏ hơn ~10 lần** → nhìn như không tách.
- Đã sửa: `spacing = value * H * size`; fit cap Center **scale cả spacing** để chữ tách nhưng vẫn nằm trong 95%W.
- Verify offline: BABE Size 1, spacing 0.4, Stack, nền trắng → chữ tách rõ, phủ ~95%W, bản stack hồng nhạt
  (`/tmp/bwtest/sp04b.png`).
- Hash cuối: `fff8764a67b226ce1af6a543c32158951385d31fd5bc999c09f2a62584b6293f`.
- Đã restart Resolume lần cuối; binary mới đã nạp.

## Iter 004 — Auto Mix order của 404

A trên layer 25, từ "TEST" lặp 12 lần, Change=Manual, Layout=Auto Mix, Solid, nền Black,
Pause. Bấm Next Word từng bước, chụp `iter_004/A_am0..8.png`:

| Bước | Layout |
|---|---|
| 0 | Fill Frame |
| 1 | Bottom Left |
| 2 | Top Right |
| 3 | Top Left |
| 4 | Center |
| 5 | Bottom Right |
| 6 | Lower Third |
| 7 | Fill Frame (lặp lại bước 0) |

→ Chu kỳ **7**: `[Fill, Bottom Left, Top Right, Top Left, Center, Bottom Right, Lower Third]`.
Đã sửa B: Auto Mix chọn đúng thứ tự này (`kAuto[7] = {1,6,5,4,2,7,3}`) và dùng chính
các quy tắc layout đã đo (Fill cap, Center cap, Lower width=W, góc 0.56W×0.53H).
Hash: `d47668cdcef5aed1f25b726a6ade8997080c092096829e8739e0904b4977b224`.

## Iter 005 — Lỗi font tiếng Việt

- A hiển thị đúng "KHÓC"/"VÌ" (atlas Anton có glyph 0xEC ì, 0xF3 ó, 0x1EA1 ạ…).
- B cũ đọc `Words` theo **byte** nên "ì" (UTF-8 0xC3 0xAC) tách thành 2 codepoint sai; Uppercase chỉ xử lý ASCII.
- Đã sửa `parseWords`: **decode UTF-8** (1–4 byte) + uppercase Unicode cho Latin-1 và Vietnamese
  Extended (0x1EA0–0x1EF9, cặp lower/upper lệch 1; ă/đ/ơ/ư map riêng).
- Verify offline: `KHÓC` và `VÌ` hiển thị đúng dấu (`/tmp/bwtest/vn_sheet.png`).
- Hash: `99c8132fd68db39d5acf749a7c06852ed9e2c4209ad410519b84f2a7af972873`.
- Đã restart Resolume lần cuối.

## Iter 006 — Layout sát mép như 404

Đo B (TEST, 1920→200, nền đen, subject ẩn) so với A. Trước sửa B bị thụt vào
(Fill 14..184, góc 13..109 / 9..56). Nguyên nhân: đặt **quad ink** ở lề, trong khi
red ink nằm lọt vào trong quad ~3–5%.

Sửa:
- Fill: target bù red-ink `1.09W × 1.11H`, cap `1.13W × 1.23H` (Size>1 vẫn trong khung).
- Lower Third: `em=0.20H`, stretch X `1.04W`, đáy `0.285H`.
- Góc: target `0.585W × 0.595H`, neo ra ngoài (`-0.005W`/`1.005W`, `+1.0265H`/`-0.027H`)
  để red ink nằm ở lề ~3%.

Kết quả (bbox đỏ 200px, B vs A):
- Fill: (4,193,7,105) vs (4,193,6,106) — lệch ≤2px.
- Lower: (8,189,59,77) vs (8,189,59,78) — ≤1px.
- TL: (6,107,4,56) vs (6,106,3,56); TR/BL/BR tương tự — ≤2px.
- Center: (53,145,32,80) vs (52,140,31,81) — gần.

Hash: `2a2c62cd51d41d0f0d841fa5e657b53992fcb6ab10bd53c1acfeca46cf3af6fd`.
Đã restart Resolume.

## Iter 007 — Restart Words nhất quán + góc cách đều khi resize

- **Restart Words**: trước đây tăng `wordSerial` → Auto Mix chọn layout kế tiếp, nên từ "a"
  mỗi lần Restart ra một kiểu. Đã sửa: Restart đặt `wordIndex=0`, `wordSerial=0` → "a"
  luôn bắt đầu ở layout đầu (Fill), nhất quán.
- **Góc khi đổi Size**: neo cũ là offset px cố định, phần padding glyph co giãn theo Size nên
  lề thay đổi. Đã sửa: neo theo **tỉ lệ kích thước từ** (`inx=inkW*0.065`, `iny=inkH*0.10`)
  → mực đỏ luôn cách đều 2 mép.
- Đo B Top Left (TEST, 1920→200), lề trái/trên của mực đỏ:
  - Size 0.32: x0=6, y0=4
  - Size 0.6: x0=6, y0=4
  - Size 1.0: x0=5, y0=4
  - Size 1.6: x0=5, y0=4
  → lề không đổi khi resize; A Size 1 là x0=6,y0=3 (lệch ≤1px).
- Hash: `1d6939ccb3f89e29f5b190f92d1e40b9c7bb308f9fc3fceb54adbc99312ee3ef`.
- Đã restart Resolume.

## Iter 009 — Stack Repeat dính chữ

- Đo A Stack (PLAYING, Center, Size 1, 200px): các dải đỏ
  - trên: 0..27, giữa: 34..78, dưới: 85..112
  - chiều cao giữa 45px; khe giữa các bản **~6–7px** → khoảng cách ≈ **1.13 × inkH**.
- B cũ đặt `0.95 × inkH` → các bản **chồng lên nhau** (~5%).
- Đã sửa: khoảng cách **1.13 × inkH**, cùng cỡ, bản giữa sáng, ngoài alpha 0.40.
- Đo lại B: dải 0..24, 32..80, 88..112 → khe **8px**, không còn dính.
- Hash: `4da0a203e40d5a0d72b17c9b7d58dc9b550ccd8ba414297f20b937f0a092cb73`.
- Đã restart Resolume.

## Iter 010 — Stack Gap, Outline Width, Stretch, Stretch 2

Đo A (GAMES, Center, Size 1, 1920):
- Center: 1404×484; Stretch: **1458×484** → chỉ rộng **1.038×**, **cao không đổi**.
- Outline: nét dày **~4px** (runs 3–4px tại y giữa).

Đã thêm/sửa trong B:
- **Stretch**: `sx=1.04, sy=1.0` (chỉ kéo ngang) — B đo 1425/1370 = 1.040, cao 472 = Center.
- **Stack Gap** (param cuối danh sách, group Look): 0–1, default **0.13** → khoảng cách
  `inkH*(1+value)` = 1.0–2.0×; default 1.13× như 404.
- **Outline Width** (param cuối, group Look): 0–1, default **0.35** →
  `inkH*(0.004+value*0.012)`; ở inkH 484 ra **~4px**, khớp A.
- **Look "Stretch 2"** (option thứ 9): từng chữ dịch ngang ngẫu nhiên theo thời gian
  `±0.06*em`, đổi ~8 lần/giây; giữ nguyên kích thước.
- Verify B: stretch 1.040/height same; outline 3–4px; stack bands khe 8px; Look có 9 options.
- Hash: `58391f6890a57ae2463879195bc27af9dd9c963ef9164d119e5fabd6be719b41`.
- Đã restart Resolume; effect add xác nhận Stack Gap 0.13, Outline Width 0.35, Look 9 options.

## Iter 011 — Solid vs Stretch của 404

Đo A (BABE, Center, Size 1, 1920):
- Solid: 994×474 (462..1455)
- Stretch: 1455×476 (231..1685) → **cùng chiều cao**, kéo ngang tới **bề rộng đích cố định**
  ~**0.758×W**, căn giữa. Vì vậy GAMES (rộng sẵn 1404) chỉ nới 1.038×, còn BABE (994) nới 1.46×.
- Không phải nhân cố định 1.04.

Đã sửa B:
- Stretch: `targetW = 0.758*W*Size`, `sx = targetW/inkW`, `sy=1`, căn giữa.
- Fix lỗi **double offset** trong `pushQuad` (cx đã cộng dx rồi lại +dx) làm chữ stretch bị lệch trái;
  giờ cx/cy ở hệ toạ độ chưa shift → stretch căn giữa.
- Center: `em=0.512H` để Solid khớp A.
- Kết quả B: Solid BABE **994×474** = A; Stretch **1451×474** tại 233..1683 vs A 1455×476 tại 231..1685.
- Hash: `e0f5d637c7c4c599e7736b600cec86dfcba1f5f4d8c2ef03869fbefb66dad848`.
- Đã restart Resolume.

## Iter 012 — Stretch phải nằm trong khung ở mọi layout

Vấn đề: Stretch được áp bằng `sx` trong `addLayer`, sau khi đã neo layout → chữ nới ra
từ tâm cũ nên ở 4 góc/Góc dưới chạy ra ngoài khung (mất chữ).

Sửa:
- Chuyển Stretch **trước** bước neo: nới glyph tới `targetW = min(0.758*W*Size, 0.94W)`
  rồi **neo lại theo layout** (center/fill giữa, lower đáy 0.31H, góc lề 3%/3.5%).
- Thêm clamp ngang: `ix0+dx ≥ 0`, `ix1+dx ≤ W`.
- `addLayer` cho look 4 không scale nữa (tránh nhân đôi).

Đo B (CHAMPION, Size 1, 1920, Stretch):
| Layout | bbox | trong khung |
|---|---|---|
| Fill | 232..1687 | ✔ |
| Center | 232..1687 | ✔ |
| Lower | 254..1665, 556..744 | ✔ |
| Top Left | 36..1490, 38..547 | ✔ |
| Top Right | 429..1883 | ✔ |
| Bottom Left | 36..1490, 532..1041 | ✔ |
| Bottom Right | 429..1883 | ✔ |

Không còn trường hợp nào tràn ra ngoài (0..1920).

Hash: `ff48d8fa66444f071a882907fcf2afd3b9532d33c063e083f36b2af8519bd826`.
Đã restart Resolume.
