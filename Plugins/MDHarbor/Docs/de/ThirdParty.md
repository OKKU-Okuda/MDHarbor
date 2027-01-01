# Komponenten von Drittanbietern

[Maßgeblicher englischer Hinweis](../../THIRD_PARTY_NOTICES.md) · [Einrichtung und Verwendung](Guide.md)

Die [MIT](../../LICENSE)-Lizenz gilt für den von OKKU-Okuda erstellten Quelltext von MDHarbor sowie die zugehörige Dokumentation, Übersetzungen, Skill-Definitionen und Werkzeuge. Für externe Komponenten gelten ihre jeweiligen Lizenzen.

## Unreal Editor und Werkzeuge

Dieses Quellpaket ist für Unreal Editor 5.9 vorgesehen. Es enthält den Plugin-Quelltext und die kompilierten Plugin-Übersetzungen. Beziehen Sie Unreal Engine, SDKs und Editorkomponenten separat. Das Paket enthält keine Engine-Installation, keinen von der Engine generierten Code, keine Editor-Binärdateien und kein SDK. [MDHarbor.uplugin](../../MDHarbor.uplugin) deklariert fünf Editormodule. Ihre Build-Regeln geben die Abhängigkeiten an.

[MDHarbor](../../Source/MDHarbor/MDHarbor.Build.cs) · [MDHarborMcp](../../Source/MDHarborMcp/MDHarborMcp.Build.cs) · [MDHarborTests](../../Source/MDHarborTests/MDHarborTests.Build.cs) · [MDHarborMermaid](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) · [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests/MDHarborMermaidTests.Build.cs)

Der Editor verwendet Slate, SourceControl und weitere Unreal-Module. Die MCP-Integration nutzt ToolsetRegistry. Nur der Mermaid-Renderer bindet bei Desktop-Zielen mit aktiviertem CEF das Modul WebBrowser ein. Seine Tests liegen in einem eigenen Modul. Beide Module befinden sich unter `Source/Mermaid/`. PowerShell, Git, Versionsverwaltungs- und KI-Clients sind separate Werkzeuge.

## Optionale Mermaid-Laufzeit

[MDHarborMermaidPage.cpp](../../Source/Mermaid/MDHarborMermaid/Private/Preview/MDHarborMermaidPage.cpp) enthält JavaScript, das den Diagrammtext an eine lokale Webansicht übergibt und SVG anzeigt. **Die Mermaid-Laufzeit und die darin gebündelten Abhängigkeiten sind von dieser Quellverteilung ausgeschlossen.** Das geprüfte npm-Paket nennt für Mermaid 11.14.0 die MIT-Lizenz und als Ursprungsprojekt `github.com/mermaid-js/mermaid`.

[Install-Mermaid.bat](../../Install-Mermaid.bat) prüft über [Install-Mermaid.ps1](../../Tools/Mermaid/Install-Mermaid.ps1) zuerst installierte Dateien und danach bei Bedarf den lokalen npm-Cache. Sie können auch das Originalarchiv `mermaid-11.14.0.tgz` angeben. Fehlt der Cache-Eintrag, wird nur nach Bestätigung oder mit der ausdrücklichen Option `-AllowDownload` ein Abruf von `https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz` zugelassen. Umleitungen werden abgelehnt. Ein abweichendes lokales Paket stoppt die Installation. Das Installationsprogramm führt weder npm noch Paketskripte aus und sendet keine Dokumenttexte. `-Check`, `-FromCache`, ein lokales Archiv und die alleinige Batchoption `-NoPause` bleiben offline.

## Geprüfter Paketinhalt

Vor dem Entpacken prüft das Installationsprogramm die Archivgröße von 15.866.602 Byte und den folgenden npm-Integritätswert. Nur die zwei aufgeführten Dateien werden in `Resources/ThirdParty/mermaid/` installiert. Für beide werden Länge und SHA-256 geprüft. Vor der Aktivierung kontrolliert [MDHarborMermaidRuntime.cpp](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) unabhängig davon die Längen und BLAKE3-Prüfsummen.

```text
sha512-GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g==
```

| Archiveintrag | Installierter Name | Byte | SHA-256 |
| --- | --- | ---: | --- |
| `package/LICENSE` | `LICENSE` | 1089 | `ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80` |
| `package/dist/mermaid.min.js` | `mermaid.min.js` | 3164970 | `217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87` |

Die Originallizenz und eingebettete Hinweise wie der Kommentar `Bundled license information` bleiben erhalten. Die Source Map des Pakets verweist auf 69 verschiedene Kombinationen aus Paketname und Version unter `.pnpm` sowie einen Pfad für `path-browserify`. Das gebündelte JavaScript enthält unter anderem Code aus DOMPurify, js-yaml, Lodash und Cytoscape. Diese Auswahl erfasst die Lizenzbedingungen nicht vollständig. Gleiche Prüfsummen bestätigen die geprüften Bytes und geben keine Garantie für den aktuellen Sicherheitsstand.

Die lokal installierten Dateien sind von der Git-Verfolgung, Git-Archiven und dem Plugin-Paket ausgeschlossen. Lassen Sie sie auch bei der Quellverteilung weg. [Test-SourceArchive.ps1](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1) prüft das Quell-ZIP. Die Bedingungen der Abhängigkeiten, Urheberhinweise, Lizenztexte und möglichen Quelltextanforderungen für eine Weitergabe des JavaScript-Pakets sind noch nicht vollständig geprüft.
