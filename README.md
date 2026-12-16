# MHXX Recomp for Mac and iPad

<strong>몬스터헌터 더블크로스 Nintendo Switch Ver.</strong> 일본판을 Apple Silicon Mac과 iPad에서 실행하는 비공식 프로젝트입니다. 혼자 집회소에 갈 때는 몬스터 체력과 부위 파괴 난이도를 함께 낮출 수 있습니다. Mac에서 퀘스트를 마치고 저장하면 iPad에서 같은 헌터로 다음 퀘스트를 시작할 수 있습니다.

**처음 왔다면 사용할 기기부터 고르세요.** 아래 그림은 눌러서 확대할 수 있습니다. 휴대폰으로 보고 있다면 QR 대신 그림 아래의 글자 링크를 누르세요.

| 기기 | 준비물 | 시작하기 |
| --- | --- | --- |
| Mac | Apple Silicon Mac, macOS 13 이상 | [배포판 받기](https://github.com/knog99999/MHXXRecomp/releases/tag/v0.11.1-macos.3) · [설치 순서](#mac-배포판-처음-실행하기) |
| iPad | Apple Silicon Mac, Xcode, 개인 서명, 게임패드 | [Mac에서 빌드하고 iPad에 설치하기](docs/IPAD.md) |
| Windows | Windows 10 이상 64비트, AVX2, Vulkan 1.2 | [원본 Windows판 0.11.1](https://github.com/SDK1175/MHXXRecomp/releases/tag/0.11.1) · [런처 설명서](docs/manual.md) |

> **게임 파일은 직접 준비해야 합니다.** 본인 소유의 Switch 일본판에 **1.5.1 업데이트**를 적용한 `exefs`와 `romfs` 폴더가 필요합니다. 저장소와 Mac용 ZIP에는 게임 코드와 데이터, 키, 한글 패치, 외부 모드, 고해상도 팩이 포함되지 않습니다. iPad판은 실험 단계이며 설치용 IPA를 배포하지 않습니다.

이미 설치했다면 [세이브 연결·복원](docs/PLAY.md) · [솔로 밸런스](docs/PLAY.md#솔로-밸런스) · [모드 설치·제거](docs/MODS.md) · [Mac 업데이트](#mac-배포판-업데이트하기)에서 시작하세요.

## 이 포크에서 달라진 점

[SDK1175의 MHXX Recomp](https://github.com/SDK1175/MHXXRecomp)를 기반으로 만들었습니다. 본인의 게임 코드를 변환하고 컴파일해서 기기에서 직접 실행합니다. 화면은 MoltenVK를 통해 Metal로 그립니다. Apple 기기에서는 Windows 런처 없이 앱 안에서 설정합니다.

[![1장. Mac과 iPad에서 세이브 연동, 솔로 플레이, 최대 60 fps, 오프라인 일시 정지를 사용하는 화면](docs/images/01-Features.jpg)](docs/images/01-Features.jpg)

[Mac 설치](#mac-배포판-처음-실행하기) · [iPad 설치](docs/IPAD.md) · [키 퀘스트 표시 모드 설치 예시](docs/MODS.md#키-퀘스트-표시-모드-설치하기)

### iPad에서 터치로 설정 바꾸기

게임 화면의 **왼쪽 위**를 한 번 눌러 **게임 설정**을 선택하세요. **그래픽 및 오디오 → 그래픽 프리셋**에서 절전은 최대 30 fps, 균형과 고화질은 최대 60 fps를 선택할 수 있습니다. 설정을 저장하면 프레임 제한은 바로 바뀌고 해상도는 앱을 완전히 종료한 뒤 다시 열면 바뀝니다. [프리셋별 해상도 비교](docs/IPAD.md#그래픽-프리셋) · [기기 열 상태 확인](docs/IPAD.md#발열과-화면-품질)

오른쪽 위를 누르면 **iCloud 세이브**가 열립니다. 터치로 설정을 바꿀 수 있지만 사냥에는 게임패드가 필요합니다. iPad Air 11형 M2에서 타이틀 화면, 설정 메뉴와 DualSense 인식을 확인했습니다.

### 60 fps로 사냥하고 잠시 쉬기

60 fps에서도 관통 공격의 타격 간격, 근접 공격 판정과 몬스터에게 밀리는 거리를 30 fps 원작에 맞춰 보정합니다.
이 보정은 자동으로 적용되며 솔로 밸런스 설정과 독립적으로 동작합니다.

오프라인에서 **화면 → 게임 일시 정지**를 선택하세요. Mac에서는 **F6** 또는 **fn + F6**로 멈추고 다시 시작할 수 있습니다.
iPad에서는 다른 앱으로 전환하면 오프라인 게임이 자동으로 멈춥니다. 돌아와서 [화면 가운데를 탭하면 이어서 플레이](docs/IPAD.md#다른-앱을-보고-돌아오기)할 수 있습니다.
사냥 중 L3로 납도하거나 R3로 세 버튼을 동시에 입력하려면 [조작 설정](docs/manual.md#사냥-조작과-일시-정지)을 확인하세요.

## 세이브와 솔로 설정

[![2장. 두 기기에서 같은 iCloud 폴더를 연결하고 이전 기록을 복원하는 방법과 1인 집회소 체력 설정](docs/images/02-Saves-Solo.jpg)](docs/images/02-Saves-Solo.jpg)

[처음 연결하기](docs/PLAY.md#처음-연결하기) · [이전 저장으로 돌아가기](docs/PLAY.md#이전-저장으로-돌아가기) · [체력 계산 예시](docs/PLAY.md#솔로-밸런스)

### Mac과 iPad에서 이어서 플레이하기

처음에는 기기마다 따로 저장합니다. 두 기기의 세이브를 각각 백업하고, **계속 플레이할 기록이 있는 기기부터** 같은 Apple 계정의 iCloud Drive에 연결하세요.

- **Mac**에서는 메뉴 막대의 **Settings → iCloud 세이브**를 엽니다. 기본 세이브 폴더를 사용해야 합니다.
- **iPad**에서는 오른쪽 위를 누른 뒤 **폴더 연결 → iCloud Drive → MHXX Saves → 열기**를 선택합니다.

다른 기기로 옮길 때는 게임에서 저장하고 **iCloud 저장 완료**가 뜨면 게임을 종료하세요. 다른 기기에서 앱을 새로 열면 됩니다. [동기화가 늦거나 양쪽에 다른 기록이 있을 때](docs/PLAY.md#화면에-뜬-문구로-확인하기)

### 혼자 사냥할 때 체력과 부위 파괴 조정하기

출발 전에 **솔로 밸런스**와 **경직·부위 파괴치도 배율 적용**을 켜고 설정을 저장하세요. 기본적으로 솔로 밸런스는 꺼져 있고, 사용하려면 게임 설정만 바꾸면 됩니다. 모드나 배율표는 따로 받지 않아도 됩니다.

- **Mac**에서 F1 → 기타 → 몬스터 체력 배율 → 솔로 밸런스
- **iPad**에서 왼쪽 위 → 게임 설정 → 기타 → 솔로 밸런스

기본 목표는 마을 기준 체력의 95%입니다. 2~4인 집회소에서는 기존 인원별 설정을 사용합니다. [마을과 집회소의 계산 방식](docs/PLAY.md#솔로-밸런스)

### Windows, Mac, iPad에서 함께 플레이하기

Mac 배포판 `v0.11.1-macos.3`와 같은 태그의 iPad판은 원본 Windows판 `0.11.1`과 멀티플레이 호환 버전을 맞췄습니다.
각자 다른 세이브로 게임 안의 **로컬 통신**을 선택하세요. [같은 네트워크와 인터넷에서 방 찾기](docs/IPAD.md#windows-및-mac과-함께-플레이하기)

iPad의 [음성 채팅](docs/IPAD.md#음성-채팅)은 기본으로 꺼져 있습니다. **그래픽 및 오디오 → 음성 채팅**에서 마이크를 테스트하고 **누르고 말하기**를 설정할 수 있습니다.

Mac에서 세 플랫폼의 통신 코드를 두 개씩 짝지어 접속과 합성 음성 전송을 확인했습니다. 실제 기기 간 퀘스트 진행과 마이크 대화는 아직 검증하지 못했습니다.

## 설치와 조작

[![3장. Mac 배포판 설치 순서와 F1 및 F6 단축키, iPad 빌드와 서명 순서, 화면 터치 위치](docs/images/03-Install-Controls.jpg)](docs/images/03-Install-Controls.jpg)

[Mac용 ZIP 다운로드](https://github.com/knog99999/MHXXRecomp/releases/download/v0.11.1-macos.3/macOS-MHXXRecomp.0.11.1-macos.3.zip) · [iPad 빌드 안내](docs/IPAD.md) · [모드와 한글 패치](docs/MODS.md)

### Mac 배포판 처음 실행하기

**1. Mac과 다운로드 파일 확인**

Apple 메뉴 → **이 Mac에 관하여**에서 칩 이름과 macOS 버전을 확인하세요. M1 등 Apple Silicon 칩과 macOS 13 이상이 필요합니다.

[릴리스 페이지](https://github.com/knog99999/MHXXRecomp/releases/tag/v0.11.1-macos.3) 아래 **Assets**에서 `macOS-MHXXRecomp.0.11.1-macos.3.zip`을 받으세요. `Source code`는 직접 빌드할 때 쓰는 소스입니다. ZIP을 풀고 **MHXXRecomp.app**을 Finder의 **응용 프로그램** 폴더로 옮기세요.

**2. 게임 파일 넣기**

Finder에서 **Shift + Command + G**를 누르고 아래 한 줄을 붙여 넣은 뒤 Return을 누르세요.

```text
~/Library/Application Support/
```

1. `MHXXRecomp` 폴더가 없다면 **Shift + Command + N**으로 만드세요.
2. 그 안에 `data` 폴더를 만드세요. 이미 있다면 열기만 하면 됩니다.
3. 준비한 일본판 1.5.1의 `exefs`와 `romfs` **두 폴더를 통째로** `data` 안에 복사하세요. `data`를 열자마자 두 폴더가 나란히 보여야 합니다.

```text
~/Library/Application Support/MHXXRecomp/
└── data/
    ├── exefs/
    │   ├── main
    │   └── sdk
    └── romfs/
```

`exefs` 안에 다른 파일이 더 있어도 그대로 두세요. `data/data/exefs`처럼 중간에 폴더가 하나 더 있으면 게임 파일을 찾을 수 없습니다.

**3. 첫 실행과 확인**

Mac의 **터미널** 앱에서 아래 명령으로 Apple 명령어 라인 도구를 설치하세요. 이미 설치되어 있다는 안내가 나오면 다음으로 넘어가세요.

```sh
xcode-select --install
```

응용 프로그램에서 MHXXRecomp를 여세요. 처음에는 게임 코드를 Mac용으로 컴파일합니다. 진행 창이 끝날 때까지 기다리세요. **타이틀 화면이 나오고 F1로 설정이 열리면 성공입니다.** 화면 밝기가 바뀌면 **fn + F1**을 누르세요.

| 여기서 막혔나요? | 먼저 확인할 것 |
| --- | --- |
| Mac이 앱을 열 수 없다고 합니다 | 이 배포판은 Apple 공증을 받지 않았습니다. [다운로드 검증과 열기 안내](docs/MACOS.md#받은-앱이-열리지-않을-때-gatekeeper)를 확인하세요. |
| 게임 파일을 찾지 못합니다 | `data/exefs/main`, `data/exefs/sdk`, `data/romfs`의 이름과 위치, 게임 버전을 확인하세요. |
| 컴파일 중 멈춥니다 | 설치 창이 남았는지 살펴보고 `MHXXRecomp/gamecode/build-log.txt`의 마지막 오류를 확인하세요. |
| 모드 추가 후 종료됩니다 | 다시 실행하기 전에 `log.txt`를 복사하고 [마지막 모드만 빼고 실행](docs/MODS.md#문제가-생겼을-때)하세요. |

메뉴 막대의 **Settings → Open Settings Folder**를 누르면 `MHXXRecomp` 폴더가 열립니다. 로그는 **Show Log in Finder**, 세이브는 **Open Saves Folder**, 모드는 **Open Mods Folder**로 찾을 수 있습니다.

### Mac 배포판 업데이트하기

1. 게임에서 저장하고 iCloud를 쓴다면 **iCloud 저장 완료**를 확인한 뒤 종료하세요. `~/Library/Application Support/MHXXRecomp/save/` 폴더를 다른 곳에 복사하세요. 저장 경로를 바꿨다면 그 위치에서 백업하세요.
2. 새 ZIP을 풀고 **응용 프로그램의 앱만** 교체하세요. 게임 파일, 설정과 모드는 기존 위치에 그대로 둡니다.
3. 다시 열어 기존 헌터가 보이는지 확인하세요. `macos.1` 또는 `macos.2`에서 `macos.3`으로 바꾸면 첫 실행 때 코드를 한 번 다시 컴파일합니다.

### 모드와 한글 패치

[모드 설치 가이드](docs/MODS.md)에서 **키 퀘스트 표시**를 예로 들어 Mac과 iPad의 폴더 위치, 설치 확인, 충돌 해결과 제거 순서를 설명합니다. [영문판 플러그인 호환 목록](docs/gu-plugins.md)에서 지원 범위를 확인하세요.

## 소스에서 빌드하기

Apple Silicon Mac에서 경로에 공백이 없는 폴더를 열고 Mac 배포판과 같은 버전의 소스를 받으세요. 최신 개발 코드를 쓰려면 아래 태그 대신 `develop`을 지정하세요.

```sh
git clone --branch v0.11.1-macos.3 https://github.com/knog99999/MHXXRecomp.git
cd MHXXRecomp
```

- [Mac 빌드 안내](docs/MACOS.md)에 따라 라이브러리와 앱을 빌드합니다.
- [iPad 빌드 안내](docs/IPAD.md)에 따라 Xcode에서 개인 팀으로 서명합니다. iPad 앱에는 본인의 게임에서 생성한 코드가 들어가므로 빌드한 앱은 공유하지 마세요. [개인 서명 갱신 방법](docs/IPAD.md#개인-서명-갱신)도 확인하세요.

## 기여와 출처

그림의 전투 장면과 표지는 [닌텐도 스토어의 게임 소개](https://store-jp.nintendo.com/item/software/D70010000000522), 로고는 [캡콤 공식 매뉴얼](https://game.capcom.com/manual/MHXXS/), 아이루는 [장비 렌더 이미지](https://www.clipartmax.com/max/m2i8A0A0H7b1N4H7/)를 사용했습니다. Mac·iPad의 플레이 화면은 테스트 캡처이며 iPad 설정 화면은 Mac에서 테스트 데이터로 표시한 예시입니다. 게임 이미지의 권리는 각 권리자에게 있습니다.


기능 추가와 오류 수정은 `develop`으로 PR을 보내세요. `main`은 배포용입니다. [개발과 배포 절차](CONTRIBUTING.md) · [Windows 빌드 안내](docs/BUILD.md)

SDK1175의 MHXX Recomp는 Rokk와 기여자들의 [MHGU Recomp](https://github.com/morerokk/MHGURecomp)를 기반으로 합니다.
Mac판은 [mhvuze의 macOS 포트](https://github.com/mhvuze/MHGURecomp/tree/macos)를 옮겼고, iPad판은 [cerroverb의 iOS 포트](https://github.com/cerroverb/MHGURecomp-iOS/tree/5e3bc1d)를 참고했습니다.
한글 패치 제작자와 [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) 개발자에게도 감사드립니다.

프로젝트 코드에는 [MIT 라이선스](LICENSE)가 적용됩니다. 외부 구성 요소의 저작권과 라이선스는 [제3자 고지](THIRD_PARTY_NOTICES)에 정리했습니다.
게임 데이터와 재컴파일한 게임 코드에는 이 라이선스가 적용되지 않습니다. 몬스터헌터는 캡콤의 상표이며, 캡콤과 닌텐도는 이 프로젝트에 참여하거나 이를 승인하지 않았습니다.
