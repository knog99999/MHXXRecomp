# macOS에서 빌드하고 실행하기 (Apple Silicon)

macOS 이식은 [mhvuze/MHGURecomp](https://github.com/mhvuze/MHGURecomp)의 `macos` 브랜치(MHGU Recomp의 macOS 포트)를
MHXX Recomp에 옮겨 온 것입니다. Vulkan은 MoltenVK로 Metal 위에서 돌고, 게임 코드는 Apple Silicon용으로 컴파일됩니다.
Windows 빌드는 바뀌지 않습니다: 맥 전용 동작은 `__APPLE__`이나 MoltenVK(`g_vk.portability`)일 때만 켜집니다.

> 게임 파일, 게임 코드(`generated/`), 한글패치는 저장소에 없고 만들어진 앱에도 남에게 줄 수 없습니다. 본인 것만 쓰세요.

## 1. 도구

- Apple Silicon Mac, macOS 13 이상 (Intel Mac은 지원하지 않습니다. 터미널이 Rosetta로 열리게 설정돼 있으면
  `make`가 바로 멈추니, Finder에서 터미널 앱의 정보 가져오기 > "Rosetta를 사용하여 열기"를 끄세요.)
- 저장소 폴더 경로에 공백이 없어야 합니다(예: `~/dev/MHXXRecomp`는 되고 `~/My Games/MHXXRecomp`는 안 됨).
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

SDL3, Vulkan 로더, shaderc, FFmpeg(동영상에 필요한 부분만), Opus(음성 채팅)를 macOS 13용으로 소스에서 빌드해
`third_party/macos-deps/`에 넣습니다(몇 분). 지우면 다시 빌드합니다.

예전에 `make macos-deps`를 한 적이 있다면 한 번 더 실행하세요. 이미 있는 라이브러리는 건너뛰고 Opus만 빌드합니다.
Opus가 없으면 게임은 그대로 빌드되지만 음성 채팅이 꺼집니다.

## 3. 게임 코드와 빌드

맥에는 런처가 없으므로, 게임 파일은 **1.5.1 업데이트가 합쳐진 `exefs`, `romfs` 폴더**로 준비합니다(에뮬레이터 등으로 덤프).
경로는 저장소 기준 상대경로나 절대경로를 쓸 수 있습니다. 공백이 있으면 `GAME="/Volumes/Games/MHXX 1.5.1"`처럼 따옴표로 감싸세요.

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
밝기가 바뀌면 **fn + F1**을 누르세요. 혼자 사냥할 때는 **기타 → 몬스터 체력 배율**에서 [솔로 밸런스](manual.md#솔로-밸런스)를
켜고 저장하면 별도 파일 없이 마을 체력의 95%를 목표로 보정합니다. 기본은 꺼짐이며 2~4인 퀘스트에는 적용되지 않습니다.

`SaveLocation`은 `save_0`의 상위 폴더입니다. 저장 후 재시작하면 새 위치에 `save_0`이 없거나 비어 있을 때 기본 폴더의
세이브를 복사합니다. 기존 세이브는 덮어쓰지 않습니다. 복사에 실패하면 기본 폴더를 계속 사용하며 로그에 기록합니다.

### 선택 사항 — 게임 안의 무기·방어구 이름 한글화

덥크 한글패치의 장비명이 일본어로 남아 있고 영문판(MHGU)용 한글패치의 장비 번역을 가지고 있다면
아래 도구로 별도 모드를 만들 수 있습니다. 장비 이름만 바뀌고 설명은 덥크 패치의 내용을 유지합니다.
각 패치의 파일은 직접 준비하세요. 도구는 패치를 다운로드하지 않습니다.

다음은 앱의 한글패치 폴더 이름이 `KPatch`이고 한글 도감에 장비 번역을 넣은 경우입니다.
게임을 종료하고 저장소 최상위 폴더에서 실행하세요.

```bash
mods="$HOME/Library/Application Support/MHXXRecomp/mods"
python3 tools/equipment_names.py \
  "$mods/KPatch/romfs/nativeNX/table" \
  "$mods/hunters-compendium/romfs/nativeNX/plugins/hunters-compendium-ko/table" \
  "$mods/ZZ-KoreanEquipmentNames"
```

- 첫 번째 경로는 덥크의 `*_jpn.gmd`, 두 번째는 한글로 번역된 MHGU의 `*_eng.gmd`가 있는 폴더입니다.
  도감 없이도 두 번째 경로에 MHGU 한글패치의 `romfs/nativeNX/eng/table`을 직접 지정할 수 있습니다.
  MHGU의 `eng` 폴더 전체를 덥크 모드에 복사하지 마세요.
- 세 번째 경로는 아직 없는 모드 폴더여야 합니다. 장비 파일 15개 중 하나라도 없거나 항목 수가 다르면
  모드를 만들지 않습니다. 생성된 파일은 개인용이며 저장소에 추가하지 마세요.
- 게임을 다시 열어 메뉴 → 장비 상세에서 확인하세요. F1 → 모드에서 새 모드가 한글패치보다 아래에 있어야 합니다.
  원래 이름으로 돌아가려면 새 모드만 끄고 저장한 뒤 게임을 다시 시작하세요.

## 5. 배포용 앱 (게임 코드 없이)

```bash
make release VERSION=0.11.1
```

`release/macOS-MHXXRecomp.<버전>.zip`: 게임 코드와 게임 파일이 없는 앱입니다. 받은 사람이
`~/Library/Application Support/MHXXRecomp/data`에 자기 `exefs`, `romfs`를 넣으면, 첫 실행 때 그 Mac에서 게임 코드를
빌드합니다(`tools/build_gamecode.py`, Apple Command Line Tools 필요).

### 받은 앱이 열리지 않을 때 (Gatekeeper)

Mac 배포판은 로컬에서 서명했으며 Apple 공증을 받지 않았습니다. 먼저 [이 포크의 릴리스](https://github.com/knog99999/MHXXRecomp/releases)에서 받은 파일인지 확인하세요.

1. 같은 릴리스의 ZIP과 `SHA256SUMS.txt`를 같은 폴더에 받습니다. 아래는 두 파일을 다운로드 폴더에 저장했을 때의 예입니다. 브라우저가 ZIP을 자동으로 풀었다면 원래 ZIP을 준비하세요.
2. 터미널에서 다음을 실행합니다.

   ```sh
   cd "$HOME/Downloads" && shasum -a 256 -c SHA256SUMS.txt
   ```

3. ZIP 이름 옆에 `OK`가 나오는지 확인하세요. 파일이 릴리스의 체크섬과 일치한다는 뜻입니다. 값이 다르면 열지 말고 해당 릴리스에서 두 파일을 다시 받으세요.
4. ZIP을 풀고 앱을 응용 프로그램으로 옮깁니다. 확인되지 않은 개발자라는 경고가 뜨면 창을 닫으세요. **출처를 신뢰하고 앱을 열기로 결정한 경우에만** 시스템 설정 → 개인정보 보호 및 보안 → 보안에서 해당 앱의 **그래도 열기**를 선택하세요. [Apple의 Mac 앱 안전하게 열기 안내](https://support.apple.com/ko-kr/102445)

악성 소프트웨어를 감지했거나 손상됐다는 경고가 뜨면 실행을 중단하세요. 릴리스 버전과 경고 문구를 확인한 뒤 문제가 지속되면 [소스에서 직접 빌드하기](#1-도구)를 참고하세요.

[게임 파일 배치와 첫 실행으로 돌아가기](../README.md#mac-배포판-처음-실행하기)

## 게임 파일 없이 테스트하기

아래 두 명령은 라이브러리를 빌드하기 전에도 실행할 수 있습니다. 경로 테스트는 합성 모듈을 쓰고 세이브 테스트는 임시 폴더에서 동작합니다.

```bash
python3 -m unittest discover -s tests
make test-macos-save
```

`make macos-deps`를 마친 뒤에는 `make test-settings test-settings-panel test-solo-balance test-engine-modules test-cheats`도 실행할 수 있습니다.

## 알려진 차이

- 처음 실행하면 셰이더를 Metal용으로도 준비하느라 몇 분 동안 끊김이 더 있습니다(백그라운드에서 진행, 다음 실행부터는 macOS가
  캐시해 둠).
- MHGU 맥 포트의 MetalFX 업스케일러와 네이티브 설정 창은 아직 옮기지 않았습니다. FSR 3.1은 그대로 씁니다.
- 런처(게임 파일 설치, 고해상도 텍스처 만들기 버튼, 업데이트)는 Windows 전용입니다. 고해상도 텍스처는 명령어로
  만들 수 있습니다:
  ```bash
  make texextract
  build/mhxx-texextract /path/to/game/romfs ../textures_all2
  tools/venv/bin/python -m pip install pillow
  tools/venv/bin/python tools/texpack/upscale.py ../textures_all2 run/textures/load
  ```
  업스케일 프로그램(realesrgan-ncnn-vulkan, Apple Silicon 지원)은 처음 실행 때 자동으로 받습니다. 앱으로 실행한다면
  마지막 경로를 `~/Library/Application\ Support/MHXXRecomp/textures/load`로 바꾸세요.
- Windows 및 iPad와 함께 플레이하려면 **네트워크** 탭 상단의 멀티플레이 호환 버전을 맞춘 뒤 게임에서 **로컬 통신**을 선택하세요. [같은 네트워크와 인터넷에서 접속하는 방법](IPAD.md#windows-및-mac과-함께-플레이하기)을 참고하세요. Mac에서는 **찾을 호스트**가 네트워크 탭에 바로 표시됩니다.
- 음성 채팅을 처음 켜면 macOS가 마이크 접근을 물어봅니다. 거절했다면 시스템 설정 > 개인정보 보호 및 보안 > 마이크에서
  MHXX Recomp(터미널에서 실행했다면 터미널)를 켜세요. 로컬 네트워크 접근도 같은 곳에서 켤 수 있습니다.
