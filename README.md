<div align="center">

<img src="core/resources/icon128.png" width="76" alt="CHECK NODE" />

# CHECK NODE

**실습실·시험장 PC의 웹·AI·앱 접근을 실시간으로 통제하는 오픈소스 관제 도구**

[![Release](https://img.shields.io/github/v/release/4RG0S/veyon-web?style=flat-square&color=0EA5E9)](https://github.com/4RG0S/veyon-web/releases)
[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011-0078D6?style=flat-square&logo=windows&logoColor=white)](#빌드-및-실행)
[![Stack](https://img.shields.io/badge/Built%20with-C%2B%2B20%20%C2%B7%20Qt%206-41CD52?style=flat-square&logo=qt&logoColor=white)](#빌드-및-실행)
[![Base](https://img.shields.io/badge/Based%20on-Veyon-1F2937?style=flat-square)](#라이선스)
[![License](https://img.shields.io/badge/License-GPL--2.0-2563EB?style=flat-square)](COPYING)

Veyon 기반의 실시간 다중 PC 모니터링·원격 제어 환경에<br />
Chrome/Edge 브라우저 정책, Windows WFP 네트워크 차단, 프로세스 차단을 결합했습니다.

[다운로드](https://github.com/4RG0S/veyon-web/releases) · [주요 기능](#주요-기능) · [기본 차단 카탈로그](#기본-차단-카탈로그) · [차단 아키텍처](#차단-아키텍처) · [빌드 및 실행](#빌드-및-실행) · [문서](#문서)

<br />

<img src="docs/assets/hero-master.png" alt="CHECK NODE Master 메인 화면" width="100%" />

</div>

---

## 주요 기능

<table>
  <tr>
    <td width="46%" valign="top">
      <h3>서비스·AI 원클릭 차단 그룹</h3>
      <p>
        검색 포털과 주요 AI/LLM 서비스를 카테고리 체크박스 트리로 선택해
        <strong>코딩 시험</strong>, <strong>AI 서비스 차단</strong> 같은 재사용 가능한 차단 그룹을 만듭니다.
      </p>
      <ul>
        <li><strong>공통 차단 목록 + 개별 그룹</strong> 조합으로 중복 설정 제거</li>
        <li>내장 서비스 카탈로그와 <strong>사용자 지정 도메인·URL 패턴</strong> 병합</li>
        <li>웹 규칙과 함께 <strong>실행 파일명(<code>.exe</code>)</strong> 차단 규칙 통합 관리</li>
        <li>오프라인 내장 카탈로그(<code>catalog.json</code>)로 외부 네트워크 없이 동작</li>
      </ul>
    </td>
    <td width="54%" align="center" valign="middle">
      <img src="docs/assets/feature-block-groups.png" alt="차단 그룹 설정 화면" width="100%" />
    </td>
  </tr>
  <tr>
    <td width="46%" valign="top">
      <h3>실습실 단위 선택 · 다중 그룹 동시 적용</h3>
      <p>
        위치(실습실)별로 묶인 체크박스 트리에서 대상 PC를 고르고,
        여러 차단 그룹을 한 번에 겹쳐 적용하거나 즉시 해제합니다.
      </p>
      <ul>
        <li>동일 이름의 실습실도 위치 경로별(<code>A관 / 실습실 1</code>, <code>B관 / 실습실 1</code>)로 정확히 분리</li>
        <li>PC별 현재 적용 상태(<code>코딩 시험</code>, <code>AI 서비스 차단 외 1건</code>, <code>미적용</code>)와 적용·해제 실패 여부를 즉시 표시</li>
        <li>전송 전 합쳐진 URL·앱 규칙 목록과 총 규칙 수(한도 1,000개)를 사전 확인</li>
      </ul>
    </td>
    <td width="54%" align="center" valign="middle">
      <img src="docs/assets/feature-apply-dialog.png" alt="접근 차단 적용 화면" width="100%" />
    </td>
  </tr>
</table>

### 함께 제공하는 기본 관제 기능

| 기능 | 설명 |
| --- | --- |
| **실시간 화면 모니터링 & 원격 제어** | 실습실 전체 PC 화면을 썸네일로 실시간 확인하고, 필요 시 원격 보기·원격 제어·화면 잠금·데모 송출 |
| **파일 배포 · 수집 & 전원 제어** | 시험 파일 일괄 배포·답안 수집, 원격 전원 켜기(WoL)·재시작·종료 및 텍스트 메시지 전송 |
| **CLI 및 키 파일 인증** | RSA 키 파일 기반 인증과 `veyon-cli` 명령줄 인터페이스를 통한 자동화·배치 제어 |

---

## 기본 차단 카탈로그

별도 도메인을 하나씩 수집하지 않아도, 주요 검색 엔진과 AI 서비스 도메인 묶음을 체크 한 번으로 적용할 수 있습니다.

**검색 및 포털**

<kbd>Google (search domains)</kbd> &nbsp; <kbd>Naver / LINE</kbd> &nbsp; <kbd>Bing</kbd>

**AI 서비스 / LLM**

<kbd>ChatGPT / OpenAI / Sora</kbd> &nbsp; <kbd>Gemini / Google AI / NotebookLM</kbd> &nbsp; <kbd>Claude / Anthropic</kbd> &nbsp; <kbd>Perplexity</kbd> &nbsp; <kbd>Grok / xAI</kbd> &nbsp; <kbd>DeepSeek</kbd> &nbsp; <kbd>GitHub Copilot</kbd>

**사용자 지정 규칙**

<kbd>도메인 · URL 패턴</kbd> &nbsp; <kbd>IP · CIDR</kbd> &nbsp; <kbd>실행 파일 (.exe)</kbd>

> 카탈로그 데이터는 [`domain-list-community`](https://github.com/v2fly/domain-list-community)와 [Public Suffix List](https://publicsuffix.org/)를 고정 커밋·SHA-256 검증으로 생성해 바이너리에 내장합니다. 자세한 범위와 갱신 방법은 [docs/ACCESSBLOCK_CATALOG.md](docs/ACCESSBLOCK_CATALOG.md)를 참고하세요.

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
| **브라우저 정책** | Chrome / Edge | Windows 레지스트리 `URLBlocklist` 정책으로 도메인·URL 차단 | 전체 URL 규칙 1,000개 한도 적용. Chrome/Edge 외 브라우저·IDE 확장(예: VS Code Copilot)은 별도 제어 필요 |
| **네트워크 필터** | IP / 호스트 연결 | Windows Filtering Platform(WFP) 필터 계층에서 아웃바운드 연결 차단 | VPN·직접 IP 우회 여부는 환경별 정책 점검 필요 |
| **프로세스 차단** | 네이티브 앱 (`.exe`) | 등록된 실행 파일명 감지 시 실행 차단 및 종료 | 메신저(`KakaoTalk.exe`, `Discord.exe`)·데스크톱 AI 앱 등 제어 |

---

## 빌드 및 실행

Windows 환경에서 **MSYS2 UCRT64 + Qt 6 + Ninja** 기준으로 빌드하고 테스트합니다.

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

### 3. 테스트 및 카탈로그 무결성 검증

```powershell
ctest --test-dir build --output-on-failure
python3 tools/update-accessblock-catalog.py --check
```

---

## 문서

- [서비스 도메인 카탈로그 가이드 (`docs/ACCESSBLOCK_CATALOG.md`)](docs/ACCESSBLOCK_CATALOG.md) — 카탈로그 포함 범위, 규칙 한도, 갱신 및 검증 절차
- [AccessBlock 차기 아키텍처 명세 (`docs/specs/README.md`)](docs/specs/README.md) — 머신 싱글톤 브로커, 웹·프로세스 제어 상세 명세

---

## 기여자

<a href="https://github.com/4RG0S/veyon-web/graphs/contributors">
  <img src="https://contrib.rocks/image?repo=4RG0S/veyon-web" alt="Contributors" />
</a>

---

## 라이선스

- **CHECK NODE / Veyon 코어 및 플러그인**: [GNU General Public License v2.0](COPYING) (원본 프로젝트: [Veyon](https://github.com/veyon/veyon))
- **서비스 도메인 카탈로그 (`domain-list-community` 파생 데이터)**: MIT License (`data/accessblock/` 고지 포함)
- **Public Suffix List (`public_suffix_list.dat`)**: MPL-2.0 License (`data/accessblock/` 원문 포함)
