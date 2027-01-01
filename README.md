<div align="center">

<img src="core/resources/icon128.png" width="76" alt="CHECK NODE" />

# CHECK NODE

**실습실·시험장 PC의 웹, AI, 프로그램 접근을 제어하는 Windows 관제 도구**

[![Release](https://img.shields.io/github/v/release/4RG0S/veyon-web?style=flat-square&color=0EA5E9)](https://github.com/4RG0S/veyon-web/releases)
[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011-0078D6?style=flat-square&logo=windows&logoColor=white)](#빌드-및-실행)
[![Stack](https://img.shields.io/badge/Built%20with-C%2B%2B20%20%C2%B7%20Qt%206-41CD52?style=flat-square&logo=qt&logoColor=white)](#빌드-및-실행)
[![Base](https://img.shields.io/badge/Based%20on-Veyon-1F2937?style=flat-square)](#라이선스)
[![License](https://img.shields.io/badge/License-GPL--2.0-2563EB?style=flat-square)](COPYING)

Veyon의 다중 PC 모니터링·원격 제어 기능에<br />
Chrome/Edge URL 차단, Windows WFP 네트워크 필터, 프로세스 차단을 붙였습니다.

[다운로드](https://github.com/4RG0S/veyon-web/releases) · [주요 기능](#주요-기능) · [기본 차단 카탈로그](#기본-차단-카탈로그) · [차단 아키텍처](#차단-아키텍처) · [빌드 및 실행](#빌드-및-실행) · [문서](#문서)

<br />

<img src="docs/assets/hero-master.png" alt="CHECK NODE Master 메인 화면" width="100%" />

</div>

---

## 주요 기능

<table>
  <tr>
    <td width="46%" valign="top">
      <h3>차단 그룹 관리</h3>
      <p>
        검색 포털과 주요 AI 서비스를 체크박스 트리에서 골라
        코딩 시험, AI 서비스 차단 같은 그룹으로 묶어 둡니다.
      </p>
      <ul>
        <li>공통 차단 목록과 개별 그룹을 나눠 관리해 같은 규칙을 반복 입력하지 않아도 됩니다.</li>
        <li>기본 제공 서비스 외에 도메인이나 URL 패턴을 직접 추가할 수 있습니다.</li>
        <li>웹 주소와 실행 파일(<code>.exe</code>) 차단 규칙을 한 그룹에 같이 넣습니다.</li>
        <li>카탈로그(<code>catalog.json</code>)를 바이너리에 포함해 인터넷 연결 없이도 동작합니다.</li>
      </ul>
    </td>
    <td width="54%" align="center" valign="middle">
      <img src="docs/assets/feature-block-groups.png" alt="차단 그룹 설정 화면" width="100%" />
    </td>
  </tr>
  <tr>
    <td width="46%" valign="top">
      <h3>실습실별 PC 선택과 다중 그룹 적용</h3>
      <p>
        실습실별로 묶인 트리에서 대상 PC를 고르고
        여러 차단 그룹을 한꺼번에 적용하거나 해제합니다.
      </p>
      <ul>
        <li>이름이 같은 실습실도 상위 경로(<code>A관 / 실습실 1</code>, <code>B관 / 실습실 1</code>)로 구분합니다.</li>
        <li>PC마다 현재 적용된 그룹(<code>코딩 시험</code>, <code>AI 서비스 차단 외 1건</code>, <code>미적용</code>)과 실패 여부를 목록에 바로 보여줍니다.</li>
        <li>차단을 누르기 전에 합쳐진 URL·앱 목록과 규칙 수(최대 1,000개)를 미리 확인합니다.</li>
      </ul>
    </td>
    <td width="54%" align="center" valign="middle">
      <img src="docs/assets/feature-apply-dialog.png" alt="접근 차단 적용 화면" width="100%" />
    </td>
  </tr>
</table>

### 기본 관제 기능

| 기능 | 설명 |
| --- | --- |
| 화면 모니터링과 원격 제어 | 실습실 PC 화면을 썸네일로 보면서 원격 보기, 원격 제어, 화면 잠금, 데모 송출을 실행합니다. |
| 파일 배포·수집과 전원 제어 | 시험 파일 배포·답안 수집, 원격 전원 제어(WoL·재시작·종료), 텍스트 메시지 전송을 지원합니다. |
| 키 파일 인증과 CLI | RSA 키 파일로 인증하며 `veyon-cli`로 명령줄에서도 제어할 수 있습니다. |

---

## 기본 차단 카탈로그

도메인을 일일이 찾지 않아도 주요 검색 엔진과 AI 서비스를 체크해서 바로 막을 수 있습니다.

검색 및 포털

<kbd>Google (search domains)</kbd> &nbsp; <kbd>Naver / LINE</kbd> &nbsp; <kbd>Bing</kbd>

AI 서비스 / LLM

<kbd>ChatGPT / OpenAI / Sora</kbd> &nbsp; <kbd>Gemini / Google AI / NotebookLM</kbd> &nbsp; <kbd>Claude / Anthropic</kbd> &nbsp; <kbd>Perplexity</kbd> &nbsp; <kbd>Grok / xAI</kbd> &nbsp; <kbd>DeepSeek</kbd> &nbsp; <kbd>GitHub Copilot</kbd>

직접 입력

<kbd>도메인 · URL 패턴</kbd> &nbsp; <kbd>IP · CIDR</kbd> &nbsp; <kbd>실행 파일 (.exe)</kbd>

> 카탈로그는 [`domain-list-community`](https://github.com/v2fly/domain-list-community)와 [Public Suffix List](https://publicsuffix.org/)를 고정 커밋과 SHA-256으로 검증해 만든 뒤 바이너리에 넣어 둡니다. 포함 범위와 갱신 방법은 [docs/ACCESSBLOCK_CATALOG.md](docs/ACCESSBLOCK_CATALOG.md)에 정리해 두었습니다.

---

## 차단 아키텍처

```mermaid
flowchart LR
    M["CHECK NODE Master\n(관리자 PC)"]
    S["Veyon Server\n(대상 PC)"]
    B["Chrome / Edge\nURLBlocklist 정책"]
    W["Windows WFP\n네트워크 필터"]
    P["Process Blocker\n프로세스 감시·종료"]

    M -->|"인증된 FeatureMessage\n(URL · 앱 규칙 전송)"| S
    S --> B
    S --> W
    S --> P
```

| 계층 | 적용 대상 | 동작 방식 | 참고 및 한계 |
| --- | --- | --- | --- |
| 브라우저 정책 | Chrome / Edge | Windows 레지스트리 `URLBlocklist` 정책으로 도메인·URL을 막습니다. | 전체 URL 규칙은 1,000개까지 넣을 수 있습니다. Chrome/Edge 외 브라우저나 VS Code 확장 등은 이 경로로 막히지 않습니다. |
| 네트워크 필터 | IP / 호스트 연결 | Windows Filtering Platform(WFP) 필터 계층에서 아웃바운드 연결을 막습니다. | VPN이나 IP 직접 접속 우회는 실습실 네트워크 환경에 맞춰 따로 확인해야 합니다. |
| 프로세스 차단 | 네이티브 앱 (`.exe`) | 등록한 실행 파일명이 뜨면 실행을 막거나 종료합니다. | `KakaoTalk.exe`, `Discord.exe` 같은 메신저나 데스크톱 앱을 막을 때 씁니다. |

---

## 빌드 및 실행

Windows에서 MSYS2 UCRT64, Qt 6, Ninja로 빌드합니다.

### 1. 사전 준비

- Windows 10 / 11 (x64)
- [MSYS2](https://www.msys2.org/) (`UCRT64` 환경: `cmake`, `ninja`, `gcc`, `qt6-base`, `qt6-svg`, `qt6-tools`, `qca-qt6`, `openssl`, `libfakekey` 등)

### 2. 클론 및 빌드

```powershell
git clone --recursive https://github.com/4RG0S/veyon-web.git
cd veyon-web

cmake -S . -B build -G Ninja `
  -DWITH_QT6=ON `
  -DWITH_BUNDLED_LIBVNC=ON `
  -DWITH_TESTS=ON

cmake --build build -j
```

### 3. 테스트

```powershell
ctest --test-dir build --output-on-failure
python3 tools/update-accessblock-catalog.py --check
```

---

## 문서

- [서비스 도메인 카탈로그 가이드 (`docs/ACCESSBLOCK_CATALOG.md`)](docs/ACCESSBLOCK_CATALOG.md): 카탈로그 포함 범위, 규칙 한도, 갱신 및 검증 절차
- [AccessBlock 차기 아키텍처 명세 (`docs/specs/README.md`)](docs/specs/README.md): 머신 싱글톤 브로커, 웹·프로세스 제어 상세 명세

---

## 라이선스

- CHECK NODE / Veyon 코어 및 플러그인: [GNU General Public License v2.0](COPYING) (원본 프로젝트: [Veyon](https://github.com/veyon/veyon))
- 서비스 도메인 카탈로그 (`domain-list-community` 파생 데이터): MIT License (`data/accessblock/` 고지 포함)
- Public Suffix List (`public_suffix_list.dat`): MPL-2.0 License (`data/accessblock/` 원문 포함)
