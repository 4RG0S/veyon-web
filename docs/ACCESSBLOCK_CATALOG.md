# 서비스 도메인 카탈로그

Master의 **Block groups → Services (Chrome / Edge)**에서 서비스를 선택하고 Save한다.
공통 규칙에 선택하면 모든 적용 대상에, 개별 그룹에 선택하면 그 그룹을 적용할 때 포함된다.
**Block access**에서는 공통 + 선택 그룹 + 수동 규칙을 합친 실제 전송 목록을 확인한다.
기존 설정은 서비스 선택이 없는 상태로 호환된다. 서비스 ID만 사용자 설정에 저장하므로
새 카탈로그로 빌드한 Master에서 다음 적용부터 갱신된 도메인 목록을 사용한다.

## 데이터와 적용 범위

- `data/accessblock/sources.json`에 서비스와 원본 목록 이름, 고정 커밋, SHA-256을 기록한다.
- `domain-list-community`의 `domain:`/접두사 없는 항목은 루트와 하위 도메인,
  `full:` 항목은 정확한 호스트만 차단한다. `include:`의 속성 필터와 `&` 소속도 해석한다.
- Google 검색 항목은 PSL 기준 등록 도메인 이름이 `google`인 항목을 원본에서 추출한다.
  `google.com`, `google.co.kr` 등과 그 하위 도메인이 포함되며 Gmail 등 같은 도메인을
  사용하는 다른 기능도 영향을 받을 수 있다. Naver 목록에는 LINE 등 계열 서비스가 포함된다.
- Gemini/Google AI, OpenAI, Anthropic, Perplexity, xAI, DeepSeek, GitHub Copilot과
  국제/중국 AI 범주를 제공한다. 넓은 AI 범주에는 개발 도구·API·관련 제품도 포함된다.
- 원본 목록의 `regexp:`, `keyword:`, `@ads`, `@telemetry` 및 PSL의 공용 접미사
  (ICANN/PRIVATE 모두)는 제외한다. 제외 내역은 `catalog.json`의 `omitted`에 남긴다.
  따라서 원본 geosite 규칙 전체와 동일한 차단 결과를 보장하지 않는다.
- `http://host`, `https://host`로 변환하므로 기존 slave의 Chrome/Edge URLBlocklist 경로로
  전달된다. `full:`은 `https://.host`처럼 선행 점을 보존한다. 경로·검색 쿼리를 한정하지
  않으므로 같은 호스트의 `/search?q=...`도 대상이다. DNS/IP 목록 확장에는 의존하지 않는다.
- 다른 브라우저, 네이티브 앱, VPN, IP 직접 접속까지 보장하지 않는다. 적용 결과는 기존
  Windows 정책 처리와 상태 응답에 따르며, 실제 Windows 환경에서 확인해야 한다.
- 전체 URL 목록에 보수적으로 1,000개 한도를 적용한다. 앱 목록은 전송 형식상 1,024개다.
  서비스 간 중복/상위 도메인 포함 관계를 정리하고, 수동 규칙은 완전히 같은 항목만 제거한다.
  대상 PC의 외부 브라우저 정책 때문에 여유 공간이 더 적으면 기존 server 검증이 적용을 거부한다.
  알 수 없는 서비스 ID와 용량 초과를 조용히 누락하거나 일부만 보내지 않는다.
- CLI는 URL 인자를 생략할 때 Master 프로필의 공통 서비스 선택을 사용한다.
  명시적 CLI/Web API URL 목록은 기존처럼 직접 전달하며 서비스 ID를 새 API로 받지는 않는다.

## 재생성과 갱신

일반 빌드와 실행은 네트워크/Python 없이 동봉된 `catalog.json` Qt 리소스를 사용한다.
관리자가 아래 명령으로 고정된 DLC 원본을 내려받아 재생성할 수 있다. Python 3.9 이상이 필요하다.

```sh
python3 tools/update-accessblock-catalog.py
python3 tools/update-accessblock-catalog.py --check
# 같은 커밋의 로컬 Git 저장소를 쓰면 다운로드 불필요
python3 tools/update-accessblock-catalog.py --dlc-dir /path/to/domain-list-community --check
```

상위 데이터 갱신 시 `sources.json`의 DLC 커밋·archive URL·SHA-256을 함께 갱신한다.
PSL은 공식 `https://publicsuffix.org/list/public_suffix_list.dat`에서 내려받아 원문 그대로
교체하고 헤더의 버전·커밋 및 SHA-256을 기록한다. 내려받은 데이터와 라이선스 변경을 검토한
뒤 생성기를 실행하고 `catalog.json`의 변경·제외 항목·규칙 수를 검토하여 Master를 다시 빌드한다.
실행 중 자동 다운로드는 하지 않으며, 생성/검증 실패 시 기존 catalog.json은 보존한다.

검증은 `python3 tests/unit/test_accessblock_catalog.py` 및 `WITH_TESTS=ON` 빌드의
`AccessBlockCatalogTest`에서 수행한다. 후자는 실제 리소스 로딩·설정 저장·그룹 전환·규칙 병합을
검사하며 Windows 브라우저/레지스트리 종단간 시험을 대체하지 않는다.

## 라이선스와 배포

DLC 파생 카탈로그에는 MIT 고지를, 수정하지 않은 PSL 원문에는 MPL-2.0 고지를 보존했다.
각 원문 라이선스와 출처는 `data/accessblock/`에 있다. PSL은 생성 단계의 검증에만 사용하며
배포 파일에도 원본 소스 형식으로 제공한다. Domains Project는 서비스 분류가 없어 포함하지 않았다.

CMake 설치는 `share/veyon/accessblock/`, Windows NSIS 설치는
`third-party/accessblock/`에 데이터·고지·라이선스를 함께 설치한다. DLL/EXE를 수동으로
묶어 배포할 때도 `data/accessblock/`을 동봉한다. 저장소 전체의 GPL 의무는 별도로 유지된다.
