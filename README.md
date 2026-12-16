# MHXX Recomp for Mac and iPad

<strong>몬스터헌터 더블크로스 Nintendo Switch Ver.</strong>를 Apple Silicon Mac과 iPad에서 네이티브로 실행하는 비공식 포크입니다.
[SDK1175의 MHXX Recomp](https://github.com/SDK1175/MHXXRecomp)에 **솔로 밸런스**와 **iCloud 세이브**를 추가했습니다.
혼자 사냥할 때는 집회소 난이도를 마을 수준으로 낮출 수 있습니다. Mac에서 퀘스트를 마치고 iPad에서 같은 헌터로 다음 퀘스트를 시작할 수도 있습니다.

| 기기 | 시작하기 | 준비물 |
| --- | --- | --- |
| Mac | [macOS 실험판 다운로드](https://github.com/knog99999/MHXXRecomp/releases/tag/v0.11.1-macos.3) · [설치 순서](#mac-배포판-처음-실행하기) | Apple Silicon Mac, macOS 13 이상 |
| iPad | [직접 빌드하고 설치하기](docs/IPAD.md) | Apple Silicon Mac, Xcode, 개인 서명, 게임패드 |
| Windows | [원본 Windows판 0.11.1](https://github.com/SDK1175/MHXXRecomp/releases/tag/0.11.1) · [런처 사용법](docs/manual.md) | Windows 10 이상 64비트, AVX2, Vulkan 1.2 |

> Mac 배포판 `v0.11.1-macos.3`에서 [iCloud 세이브와 최근 세 기록 복원](#mac과-ipad에서-이어서-플레이하기)을 사용할 수 있습니다. iPad판은 실험 단계이며 본인 게임 파일로 [직접 빌드하고 서명](docs/IPAD.md)해야 합니다.

본인이 소유한 **일본판 게임에 1.5.1 업데이트를 적용한 파일**이 필요합니다.
저장소와 Mac 배포판에는 게임 코드와 데이터, 키, 한글 패치, 고해상도 텍스처 팩이 들어 있지 않습니다.

## 이 포크에서 달라진 점

원본의 재컴파일 도구로 Switch 게임 코드를 변환한 뒤 Mac과 iPad에서 직접 실행하도록 컴파일합니다.
그래픽은 MoltenVK를 통해 Metal로 처리합니다. 원본의 모드와 텍스처 교체 기능도 사용할 수 있습니다. 런처는 Windows 전용입니다.

| [iPad 그래픽 프리셋](docs/IPAD.md#그래픽-프리셋) | [솔로 밸런스](docs/manual.md#솔로-밸런스) |
| --- | --- |
| ![절전, 균형, 고화질 중 균형을 선택한 iPad 설정 화면](docs/images/ipad-presets.png) | ![솔로 목표 체력 0.95와 경직 및 부위 파괴 보정을 켠 화면](docs/images/ipad-solo.png) |

Mac에서 테스트 데이터로 실행한 iPad 설정 화면입니다.

### iPad에서 터치로 설정 바꾸기

화면 **왼쪽 위**를 누르면 게임 설정과 모드 설정을 열 수 있습니다. **오른쪽 위**를 누르면 iCloud 세이브가 열립니다.
사냥에는 게임패드가 필요합니다. iPad Air 11형 M2에서 타이틀 화면과 설정 메뉴, DualSense 인식을 확인했습니다.

**그래픽 및 오디오**에서 프리셋을 고르세요. 절전은 최대 30 fps, 균형과 고화질은 최대 60 fps로 동작합니다.
프레임 제한은 저장 즉시 바뀌고, 해상도는 앱을 다시 열면 바뀝니다. [현재 해상도와 기기 열 상태 확인하기](docs/IPAD.md#발열과-화면-품질)

### 60 fps로 사냥하고 잠시 쉬기

60 fps에서도 관통 공격의 타격 간격, 근접 공격 판정과 몬스터에게 밀리는 거리를 30 fps 원작에 맞춰 보정합니다.
이 보정은 자동으로 적용되며 솔로 밸런스 설정과 독립적으로 동작합니다.

오프라인에서 **화면 → 게임 일시 정지**를 선택하세요. Mac에서는 **F6** 또는 **fn + F6**로 멈추고 다시 시작할 수 있습니다.
iPad에서는 다른 앱으로 전환하면 오프라인 게임이 자동으로 멈춥니다. 돌아와서 [화면 가운데를 탭하면 이어서 플레이](docs/IPAD.md#다른-앱을-보고-돌아오기)할 수 있습니다.
사냥 중 L3로 납도하거나 R3로 세 버튼을 동시에 입력하려면 [조작 설정](docs/manual.md#사냥-조작과-일시-정지)을 확인하세요.

### 혼자 사냥할 때 체력과 부위 파괴 조정하기

퀘스트 출발 전에 **기타 → 솔로 밸런스**를 켜고 저장하세요. Mac에서는 **기타 → 몬스터 체력 배율** 아래에 있습니다.
솔로 밸런스는 기본으로 꺼져 있습니다. 게임 파일에서 배율을 계산하므로 별도 모드가 필요 없습니다. **1인 배율**은 1.00을 권장합니다.

- **마을**에서는 기본 설정으로 대형 몬스터의 체력을 원래의 95%로 맞춥니다.
- **1인 집회소**에서는 같은 등급의 마을 퀘스트 중 해당 몬스터 한 마리를 사냥하는 퀘스트를 찾습니다. 기본 목표는 이 퀘스트들의 체력 중앙값의 95%입니다. 비교할 퀘스트가 없으면 배율을 추정합니다. 여러 마리를 사냥할 때는 원래 체력 차이를 유지합니다.
- **2~4인 집회소**에서는 기존 인원별 설정을 그대로 씁니다.

**경직·부위 파괴치도 배율 적용**을 켜 두면 경직, 부위 파괴, 꼬리 절단에 필요한 수치도 체력과 같은 비율로 줄어듭니다.

### Mac과 iPad에서 이어서 플레이하기

기본값은 기기별 저장입니다. 처음 연결하기 전에 두 기기의 `save/save_0` 폴더를 각각 백업하세요.
같은 Apple 계정의 iCloud Drive를 사용하고, [연결 안내](docs/IPAD.md#icloud-세이브)에 따라 이어서 플레이할 기록이 있는 기기부터 연결하세요.

- **Mac**에서는 기본 세이브 경로를 사용하고 메뉴 막대의 **Settings → iCloud 세이브**를 엽니다.
- **iPad**에서는 게임 화면 오른쪽 위를 눌러 **폴더 연결**을 선택합니다. **iCloud Drive → MHXX Saves** 폴더로 이동해 **열기**를 누릅니다.

기기를 바꿀 때는 게임에서 저장하고 **iCloud 저장 완료**를 확인한 다음 게임을 종료하세요. 다른 기기에서 게임을 새로 열면 이어서 플레이할 수 있습니다.
두 기기에서 같은 세이브로 동시에 플레이하면 기록이 충돌할 수 있습니다.

잘못 저장했다면 최근 세 기록 중 하나를 골라 **이 버전으로 복원**을 누르세요. 다음 실행에 적용됩니다. 모드와 설정은 기기별로 관리합니다.

### Windows, Mac, iPad에서 함께 플레이하기

Mac 배포판 `v0.11.1-macos.3`와 같은 태그의 iPad판은 원본 Windows판 `0.11.1`과 멀티플레이 호환 버전을 맞췄습니다.
각자 다른 세이브로 게임 안의 **로컬 통신**을 선택하세요. [같은 네트워크와 인터넷에서 방 찾기](docs/IPAD.md#windows-및-mac과-함께-플레이하기)

iPad의 [음성 채팅](docs/IPAD.md#음성-채팅)은 기본으로 꺼져 있습니다. **그래픽 및 오디오 → 음성 채팅**에서 마이크를 테스트하고 **누르고 말하기**를 설정할 수 있습니다.

Mac에서 세 플랫폼의 통신 코드를 두 개씩 짝지어 접속과 합성 음성 전송을 확인했습니다. 실제 기기 간 퀘스트 진행과 마이크 대화는 아직 검증하지 못했습니다.

## Mac 배포판 업데이트하기

게임을 종료하고 `~/Library/Application Support/MHXXRecomp/save/`를 백업한 뒤 응용 프로그램 폴더의 앱만 교체하세요.
게임 파일, 설정과 모드는 기존 위치에 그대로 두세요. `v0.11.1-macos.1` 또는 `v0.11.1-macos.2`에서 업데이트하면 첫 실행 때 게임 코드를 한 번 다시 컴파일합니다.

## Mac 배포판 처음 실행하기

1. [릴리스 페이지](https://github.com/knog99999/MHXXRecomp/releases/tag/v0.11.1-macos.3)에서 `macOS-MHXXRecomp.0.11.1-macos.3.zip`을 받아 압축을 풀고 `MHXXRecomp.app`을 **응용 프로그램**으로 옮깁니다.
2. Apple 명령어 라인 도구가 없다면 터미널에서 `xcode-select --install`을 실행하고 설치를 마칩니다.
3. Finder에서 **⇧⌘G**를 누르고 `~/Library/Application Support/`로 이동합니다. 아래처럼 폴더를 만들고 `exefs`와 `romfs`를 통째로 복사합니다.

```text
~/Library/Application Support/MHXXRecomp/
└── data/
    ├── exefs/
    │   ├── main
    │   └── sdk
    └── romfs/
```

앱을 처음 열면 Mac에서 게임 코드를 컴파일합니다. 배포판은 Apple 공증을 받지 않았습니다. 실행이 차단되면 [앱이 열리지 않을 때의 안내](docs/MACOS.md#받은-앱이-열리지-않을-때-gatekeeper)를 확인하세요.

게임 설정은 **F1**로 엽니다. 화면 밝기가 바뀌면 **fn + F1**을 누르세요.
메뉴 막대의 **Settings**에서 모드와 세이브 폴더, 실행 로그를 열 수 있습니다.
무기와 방어구 이름이 일본어로 남아 있다면 MHXX와 MHGU 한글 패치를 이용해 [장비 이름을 바꾸는 모드](docs/MACOS.md#선택-사항--게임-안의-무기방어구-이름-한글화)를 만들 수 있습니다.

## 소스에서 빌드하기

Apple Silicon Mac에서 경로에 공백이 없는 폴더를 열고 Mac 배포판과 같은 버전의 소스를 받으세요. 최신 개발 코드를 쓰려면 아래 태그 대신 `develop`을 지정하세요.

```sh
git clone --branch v0.11.1-macos.3 https://github.com/knog99999/MHXXRecomp.git
cd MHXXRecomp
```

- [Mac 빌드 안내](docs/MACOS.md)에 따라 라이브러리와 앱을 빌드합니다.
- [iPad 빌드 안내](docs/IPAD.md)에 따라 Xcode에서 개인 팀으로 서명합니다. iPad 앱에는 본인의 게임에서 생성한 코드가 들어가므로 빌드한 앱은 공유하지 마세요. [개인 서명 갱신 방법](docs/IPAD.md#개인-서명-갱신)도 확인하세요.

## 기여와 출처

기능 추가와 오류 수정은 `develop`으로 PR을 보내세요. `main`은 배포용입니다. [개발과 배포 절차](CONTRIBUTING.md) · [Windows 빌드 안내](docs/BUILD.md)

SDK1175의 MHXX Recomp는 Rokk와 기여자들의 [MHGU Recomp](https://github.com/morerokk/MHGURecomp)를 기반으로 합니다.
Mac판은 [mhvuze의 macOS 포트](https://github.com/mhvuze/MHGURecomp/tree/macos)를 옮겼고, iPad판은 [cerroverb의 iOS 포트](https://github.com/cerroverb/MHGURecomp-iOS/tree/5e3bc1d)를 참고했습니다.
한글 패치 제작자와 [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) 개발자에게도 감사드립니다.

프로젝트 코드에는 [MIT 라이선스](LICENSE)가 적용됩니다. 외부 구성 요소의 저작권과 라이선스는 [제3자 고지](THIRD_PARTY_NOTICES)에 정리했습니다.
게임 데이터와 재컴파일한 게임 코드에는 이 라이선스가 적용되지 않습니다. 몬스터헌터는 캡콤의 상표이며, 캡콤과 닌텐도는 이 프로젝트에 참여하거나 이를 승인하지 않았습니다.
