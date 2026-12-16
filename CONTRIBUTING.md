# 개발과 배포

이 포크는 Git Flow를 사용합니다. **일반 변경은 `develop`으로 PR을 보내세요.** GitHub의 기본 브랜치인 `main`은 배포용입니다. `mhxx`는 원본 프로젝트와 비교할 때 사용합니다.

| 작업 | 시작 지점 | 작업 브랜치 예시 | PR 대상 |
|---|---|---|---|
| 새 기능 | `develop` | `feat/controller-layout` | `develop` |
| 일반 오류 수정 | `develop` | `fix/audio-reconnect` | `develop` |
| 문서·개발 도구 | `develop` | `docs/setup`, `chore/build` | `develop` |
| 배포 준비 | `develop` | `release/0.12.0` | `main` |
| 배포된 버전의 긴급 수정 | `main` | `hotfix/save-load` | `main` |
| 배포 변경을 개발에 반영 | `main` | `main` | `develop` |

## 일반 변경

아래 예시는 이 포크를 `origin`으로 사용합니다. 다른 포크에서 기여할 때는 이 저장소의 최신 `develop`에서 시작해 본인 포크에 푸시하세요.

```sh
git fetch origin
git switch --no-track -c feat/controller-layout origin/develop
git config --local branch.feat/controller-layout.gh-merge-base develop
```

작업을 커밋한 뒤 변경 목록과 테스트 결과를 확인하고 PR을 엽니다.

```sh
git diff --stat origin/develop...HEAD
git diff --check origin/develop...HEAD
git push -u origin feat/controller-layout
gh pr create --repo knog99999/MHXXRecomp --base develop --head feat/controller-layout
```

PR에는 영향을 받는 플랫폼과 실제로 검증한 범위를 적어 주세요. 게임 파일, 생성된 게임 코드, 세이브, 키, 개인 서명 정보는 각자 로컬에 보관합니다.

## 배포와 긴급 수정

1. 배포할 변경이 모이면 `origin/develop`에서 `release/<버전>`을 만듭니다. 배포된 버전에 긴급 수정이 필요하면 `origin/main`에서 `hotfix/<주제>`를 만듭니다.
2. 해당 브랜치에서 빌드와 실기 점검을 마친 뒤 `main`으로 PR을 엽니다. 배포와 동기화 PR은 **Create a merge commit**으로 합쳐 공통 이력을 유지합니다.
3. 배포할 때는 `main`에 머지된 커밋에 버전 태그를 붙이고 릴리스를 게시합니다. PR 머지만으로 태그나 배포 파일이 생성되지는 않습니다.
4. `main`에서 `develop`으로 동기화 PR을 열어 배포 준비 중의 수정과 긴급 수정을 반영합니다. 충돌이 있으면 최신 `develop`에서 동기화 브랜치를 만들고 `origin/main`을 병합해 충돌을 해결한 후 `develop`으로 PR을 엽니다.

Git Flow 검사는 `main`을 대상으로 한 PR의 출발 브랜치가 `release/*` 또는 `hotfix/*`인지 확인합니다. 일반 변경에서 이 검사가 실패하면 GitHub의 PR 편집 화면에서 대상 브랜치를 `develop`으로 바꾸세요.
