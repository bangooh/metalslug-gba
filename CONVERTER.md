# Metal Slug GBA converter — v0.9.1 / Auto fire 4 Hz

This package includes the complete source with the 4 Hz auto-fire and HUD fixes
merged into main at 99562b09c139d91ac45c488b04ea0c8e32309509, plus a graphical
front end and launch scripts. It builds a new GBA ROM from your original
`mslug.zip` and `neogeo.zip`. No previous GBA ROM is needed.

## Before starting

Extract the entire ZIP to a writable folder. Allow several GB of free disk space.
Install Python 3.10 or newer (3.12 tested), a host C/C++ compiler providing `gcc`
and `g++`, and GNU Arm Embedded GCC (`arm-none-eabi-gcc`; 14.2.Rel1 tested).
The graphical interface also requires Python Tkinter. Compilers and Python are
not bundled. The launch script installs the Python packages in a local virtual
environment; its first run requires internet access. Conversion itself is local.

## Windows

Use an installed, configured Linux distribution under WSL. Install the tools
above **inside WSL**, including Python venv support. Put your two ZIP files beside
`Convert-Windows.cmd` and double-click it. This launcher uses console mode, so
Tkinter and a Linux display server are unnecessary. The ARM compiler must be on
the WSL PATH. Native Windows compilation is not supported by this package.

## macOS / Linux

Double-click `Convert-Mac.command` on macOS, or run `bash Convert.sh` on Linux.
Select the game ZIP, BIOS ZIP and ARM GCC executable, then click **Build GBA ROM**.
If a graphical Python environment is unavailable, put the ZIPs beside Convert.sh
and run `bash Convert.sh --console`. If macOS did not preserve execute permission,
run `bash Convert-Mac.command` from Terminal.

Use the ARM toolchain for your host architecture. Native macOS and Windows launch
scripts have not been executed in this Linux workspace; the source build pipeline
has been validated on Linux. This is a source-based converter, not a standalone EXE.

## Output and troubleshooting

- Output: `dist/MetalSlug-v0.9.1-AutoFire-4Hz.gba`
- SHA-256: the adjacent `.gba.sha256` file
- Detailed progress/error log: `converter.log`
- Original ZIP validation requirements: see README.md, including exact member names.
- Do not select a `.gba` file as the game input.
- If a compiler is missing, install it or select its full executable path.
- Use the same generated ROM on both linked consoles.

Advanced use after installing dependencies:

```sh
python3 converter/convert.py --rom /path/to/mslug.zip --bios /path/to/neogeo.zip --cc /path/to/arm-none-eabi-gcc
```

Add `--check` to validate files and dependencies without building.

## 한국어 빠른 안내

압축을 전부 푼 뒤 원본 mslug.zip과 neogeo.zip을 준비하세요.
Windows는 WSL 내부에 Python·C/C++·ARM 컴파일러를 설치한 뒤 두 ZIP을
실행 파일과 같은 폴더에 넣고 Convert-Windows.cmd를 실행합니다.
Mac은 Convert-Mac.command에서 파일을 선택합니다. 필요한 개발 도구는 별도
설치해야 하며, Mac 실기 실행은 검증하지 않았습니다.
결과 ROM은 dist 폴더에 생성됩니다. 오토파이어는 L로 켜고 B를 누르면 4Hz로 동작합니다.

Original inputs, generated game assets and compiled game ROMs are not included.
Project and third-party notices in this package remain applicable.
