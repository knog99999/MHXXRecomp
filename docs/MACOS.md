# macOS에서 빌드하고 실행하기 (Apple Silicon)

macOS 이식은 [mhvuze/MHGURecomp](https://github.com/mhvuze/MHGURecomp)의 `macos` 브랜치(MHGU Recomp의 macOS 포트)를
MHXX Recomp에 옮겨 온 것입니다. Vulkan은 MoltenVK로 Metal 위에서 돌고, 게임 코드는 Apple Silicon용으로 컴파일됩니다.
Windows 빌드는 바뀌지 않습니다: 맥 전용 동작은 `__APPLE__`이나 MoltenVK(`g_vk.portability`)일 때만 켜집니다.

> 게임 파일, 게임 코드(`generated/`), 한글패치는 저장소에 없고 만들어진 앱에도 남에게 줄 수 없습니다. 본인 것만 쓰세요.

## 1. 도구

- Apple Silicon Mac, macOS 13 이상
- Xcode(또는 Command Line Tools: `xcode-select --install`)
- [Homebrew](https://brew.sh/)에서:
  ```bash
  brew install cmake pkgconf vulkan-headers molten-vk
  ```
- 게임 코드 변환용 Python 패키지(없어도 `nso.py`가 느린 순수 Python LZ4로 대신합니다):
  ```bash
  python3 -m venv tools/venv
  tools/venv/bin/python -m pip install -r tools/requirements.txt
  ```

## 2. 라이브러리 (처음 한 번)

```bash
make macos-deps
```

SDL3, Vulkan 로더, shaderc, FFmpeg(동영상에 필요한 부분만)를 macOS 13용으로 소스에서 빌드해
`third_party/macos-deps/`에 넣습니다(몇 분). 지우면 다시 빌드합니다.

## 3. 게임 코드와 빌드

맥에는 런처가 없으므로, 게임 파일은 **1.5.1 업데이트가 합쳐진 `exefs`, `romfs` 폴더**로 준비합니다(에뮬레이터 등으로 덤프).

```bash
make gen GAME=/path/to/game        # 게임 코드를 C로 옮김 (generated/)
make -j10 GAME=/path/to/game       # build/mhgurecomp, build/mhgugame.dylib, build/data (APFS 복제: 공간을 더 쓰지 않음)
```

## 4. 실행

둘 중 하나:

- **앱으로**: `make app GAME=/path/to/game` → `app/MHXXRecomp.app`. 실행 파일, 게임 코드, 게임 파일, 라이브러리,
  MoltenVK가 다 들어 있습니다. 설정·캐시·모드·로그·세이브는 `~/Library/Application Support/MHXXRecomp/`에 갑니다.
- **빌드 폴더에서**: `sh run-game.sh`. 설정·캐시·모드·로그는 `run/`에, 세이브는
  `~/Library/Application Support/MHXXRecomp/save`에 갑니다.

한글패치(`MHXX_NX_1.5_kor_v2`)는 Windows와 같이 `mods/` 폴더에 풉니다(앱: `~/Library/Application Support/MHXXRecomp/mods`,
빌드 폴더: `run/mods`).

메뉴 막대의 **Settings** 메뉴: 설정 파일 열기(⌘,), 설정·모드·치트·세이브 폴더 열기, 로그 보기. 게임 안 설정 메뉴는 F1입니다.

## 5. 배포용 앱 (게임 코드 없이)

```bash
make release VERSION=0.11.1
```

`release/macOS-MHXXRecomp.<버전>.zip`: 게임 코드와 게임 파일이 없는 앱입니다. 받은 사람이
`~/Library/Application Support/MHXXRecomp/data`에 자기 `exefs`, `romfs`를 넣으면, 첫 실행 때 그 Mac에서 게임 코드를
빌드합니다(`tools/build_gamecode.py`, Apple Command Line Tools 필요).

## 알려진 차이

- 처음 실행하면 셰이더를 Metal용으로도 준비하느라 몇 분 동안 끊김이 더 있습니다(백그라운드에서 진행, 다음 실행부터는 macOS가
  캐시해 둠).
- MHGU 맥 포트의 MetalFX 업스케일러와 네이티브 설정 창은 아직 옮기지 않았습니다. FSR 3.1은 그대로 씁니다.
- 런처(게임 파일 설치, 고해상도 텍스처, 업데이트)는 Windows 전용입니다.
