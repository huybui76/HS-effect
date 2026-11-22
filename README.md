# HS Effect

Các effect FFGL cho Resolume do Bùi Quang Huy làm.

Mỗi effect nằm trong một thư mục riêng, có `setup.sh` + `build.sh` và test harness độc lập.

| Effect | Mô tả |
|---|---|
| [`hs-wipe-pro`](hs-wipe-pro/) | Wipe theo hướng / theo hình, 13 kiểu spread, trail, glow, 57 tham số |
| [`hs-saber`](hs-saber/) | Lưỡi sáng toả từ tâm: core, glow, halo, flicker, evolution, 27 tham số |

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

Yêu cầu: Resolume 7.21+, macOS 10.13+ (Intel) / 11+ (Apple Silicon), Xcode Command Line Tools (`clang`, `codesign`), `git`.
Không cần Xcode full, không cần CMake.
