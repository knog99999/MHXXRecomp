# iPad에서 MHXX 실행하기

개인 기기에서 시험하는 빌드입니다. iPad Air 11형 M2에서 타이틀과 설정 메뉴 진입, DualSense 인식을 확인했습니다.
실기용 arm64를 대상으로 하며 터치 조작 패드는 없습니다. 게임패드를 연결해 사용하세요.

게임 코드는 본인이 준비한 일본판 1.5.1 파일에서 생성해 실행 파일에 링크합니다.
실행 파일, 서명된 앱, 게임 데이터, 세이브, 개인 프로파일은 각자 로컬에 보관하세요.
빌드 구조와 iOS 대응은 [MHGURecomp-iOS](https://github.com/cerroverb/MHGURecomp-iOS/tree/5e3bc1d)를 참고했습니다.

## Mac에서 준비하기

Apple Silicon Mac에서 iPhoneOS SDK가 포함된 Xcode를 한 번 실행하고, Python 3와 CMake를 준비합니다.
테스트에 사용한 CMake는 3.31입니다. 저장소 경로에는 공백이 없어야 합니다.
다음 예시는 macOS판에서 이미 사용하는 게임 폴더에 `exefs/main`, `exefs/sdk`, `romfs`가 있을 때 사용합니다.

```sh
export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
make PLATFORM=ipad gen GAME="$HOME/Library/Application Support/MHXXRecomp/data"
make PLATFORM=ipad -j4
open build-ipad/MHXXRecomp.xcodeproj
```

두 make 명령은 순서대로 실행합니다. 최초 빌드에서 SDL3, FFmpeg, shaderc, MoltenVK를 내려받아 해시를 확인합니다.
이후 런타임만 수정했다면 두 번째 make 명령만 실행해도 됩니다. Xcode는 만들어진 실행 파일을 앱으로 묶고 서명합니다.
서명 팀과 앱 ID는 `build-ipad/` 아래의 로컬 프로젝트에 남아 다음 빌드에도 유지됩니다.

## 설치하고 실행하기

1. iPad를 USB로 연결해 Mac을 신뢰하고 개발자 모드를 켭니다. Xcode의 실행 대상으로 연결된 iPad를 선택합니다.
2. **Signing & Capabilities**에서 **Personal Team**을 선택합니다. 첫 설치 시 본인 계정에서 사용 가능한 고유한 Bundle Identifier를 지정하고 이후에는 유지합니다.
3. **Product → Scheme → Edit Scheme → Run → Info**에서 **Debug executable**을 끕니다. 런타임이 직접 처리하는 메모리 접근 신호에 디버거가 먼저 멈출 수 있습니다.
4. **Product → Run**으로 설치합니다. 기기에 개발자 신뢰 안내가 나오면 **설정 → 일반 → VPN 및 기기 관리**에서 본인의 개인 개발자 계정을 확인합니다.
5. iPad **파일 → 나의 iPad → 몬스터헌터 더블크로스 → data**에 본인의 `exefs`와 `romfs`를 복사합니다. 복사를 마치면 게임에서 **다시 확인**을 누릅니다.

| 앱 문서 폴더 안의 경로 | 용도 |
| --- | --- |
| `data/exefs`, `data/romfs` | 코드 생성에 사용한 것과 같은 버전의 게임 파일 |
| `save/save_0` | 기기 전용 세이브 |
| `mods` | 각 모드의 하위 폴더 |
| `textures/load` | 선택한 텍스처 팩 |
| `log.txt` | 최근 실행 로그. 오류가 나면 다시 열기 전에 복사해 둡니다. |

## 개인 서명 갱신

[Apple의 무료 개인 팀 안내](https://developer.apple.com/kr/help/account/basics/about-your-developer-account/)에 따르면 프로비저닝 프로파일은 7일간 유효합니다.
갱신할 때는 게임을 저장하고 종료한 다음 `save` 폴더를 백업합니다. **앱을 삭제하면 앱에 저장한 파일도 잃을 수 있습니다.**
같은 프로젝트와 같은 개인 팀, 같은 앱 ID로 기존 기기를 선택해 **Product → Run**으로 다시 설치합니다.
실행 파일이 남아 있다면 코드 생성이나 원본 파일 복사를 반복할 필요가 없습니다.
이 빌드에서는 Mac과 iPad가 각각 별도의 세이브를 사용합니다.
