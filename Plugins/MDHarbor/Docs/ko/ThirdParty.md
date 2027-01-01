# 서드 파티 구성 요소

[영문 원본 고지](../../THIRD_PARTY_NOTICES.md) · [설치 및 사용](Guide.md)

OKKU-Okuda가 작성한 MDHarbor의 소스, 문서, 번역, 스킬 정의와 도구에는 [MIT](../../LICENSE) 라이선스가 적용됩니다. 외부 구성 요소에는 각자 고유한 라이선스가 적용됩니다.

## Unreal Editor와 도구

이 소스 패키지는 Unreal Editor 5.9용이며 플러그인 소스와 컴파일된 플러그인 번역을 포함합니다. 언리얼 엔진, SDK와 에디터 구성 요소는 별도로 확보합니다. 엔진 설치 파일, 엔진에서 생성된 코드, 에디터 바이너리, SDK는 포함되지 않습니다. [MDHarbor.uplugin](../../MDHarbor.uplugin)에 에디터 모듈 다섯 개가 선언되어 있습니다. 각 빌드 규칙에서 의존성을 확인할 수 있습니다.

[MDHarbor](../../Source/MDHarbor/MDHarbor.Build.cs) · [MDHarborMcp](../../Source/MDHarborMcp/MDHarborMcp.Build.cs) · [MDHarborTests](../../Source/MDHarborTests/MDHarborTests.Build.cs) · [MDHarborMermaid](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) · [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests/MDHarborMermaidTests.Build.cs)

에디터는 Slate, SourceControl 등의 언리얼 모듈을, MCP 연동은 ToolsetRegistry를 사용합니다. CEF를 켠 데스크톱 빌드에서 Mermaid 렌더러만 WebBrowser를 링크합니다. 렌더러와 해당 테스트는 `Source/Mermaid/` 아래의 개별 모듈입니다. PowerShell, Git, 버전 관리 클라이언트와 AI 클라이언트는 별도 도구입니다.

## 선택 사항인 Mermaid 런타임

플러그인의 [MDHarborMermaidPage.cpp](../../Source/Mermaid/MDHarborMermaid/Private/Preview/MDHarborMermaidPage.cpp)에는 다이어그램 원문을 로컬 웹 뷰로 보내 SVG를 표시하는 JavaScript가 있습니다. **이 소스 배포본에는 Mermaid 런타임과 번들 의존성이 포함되지 않습니다.** 검증된 npm 패키지는 Mermaid 11.14.0의 라이선스를 MIT로, 원본 프로젝트를 `github.com/mermaid-js/mermaid`로 명시합니다.

[Install-Mermaid.bat](../../Install-Mermaid.bat)는 [Install-Mermaid.ps1](../../Tools/Mermaid/Install-Mermaid.ps1)를 통해 설치된 파일을 확인한 뒤 필요한 경우 로컬 npm 캐시를 검사합니다. 원본 `mermaid-11.14.0.tgz`를 지정할 수도 있습니다. 캐시가 없으면 사용자가 다운로드를 승인하거나 `-AllowDownload`를 명시한 경우에만 `https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz`에서 받습니다. 리디렉션은 거부하며 로컬 패키지가 일치하지 않으면 중지합니다. npm이나 패키지 스크립트를 실행하거나 문서 본문을 보내지 않습니다. `-Check`, `-FromCache`, 로컬 압축 파일 지정과 배치 파일에서 `-NoPause`만 사용한 실행은 오프라인입니다.

## 검증된 패키지 내용

압축 해제 전에 설치 프로그램은 압축 파일 크기 15,866,602바이트와 아래 npm 무결성 값을 확인합니다. `Resources/ThirdParty/mermaid/`에 설치되는 파일은 표의 두 개뿐이며 각각 크기와 SHA-256을 검사합니다. 활성화 전에 [MDHarborMermaidRuntime.cpp](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp)에서도 두 파일의 크기와 BLAKE3 값을 독립적으로 확인합니다.

```text
sha512-GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g==
```

| 압축 파일 항목 | 설치된 이름 | 바이트 | SHA-256 |
| --- | --- | ---: | --- |
| `package/LICENSE` | `LICENSE` | 1089 | `ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80` |
| `package/dist/mermaid.min.js` | `mermaid.min.js` | 3164970 | `217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87` |

원본 라이선스와 `Bundled license information` 주석 등 내장된 고지를 유지합니다. 패키지의 소스 맵은 `.pnpm` 아래 서로 다른 패키지 이름과 버전 69쌍 및 별도의 `path-browserify` 경로를 참조합니다. 번들에는 DOMPurify, js-yaml, Lodash, Cytoscape 등의 코드가 들어 있습니다. 이 목록은 일부만 다루며 전체 라이선스 조건을 확인해 주지 않습니다. 해시 일치는 검사한 바이트를 식별할 뿐 현재의 안전성을 보장하지 않습니다.

로컬에 설치한 두 파일은 Git 추적, Git 아카이브와 플러그인 패키지에서 제외합니다. 소스 배포본에도 포함하지 마세요. [Test-SourceArchive.ps1](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1)로 소스 ZIP을 확인합니다. JavaScript 번들 재배포에 필요한 의존성 조건, 저작자 표시, 라이선스 전문과 제공할 소스에 관한 검토는 완료되지 않았습니다.
