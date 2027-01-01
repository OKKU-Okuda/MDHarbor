# MDHarbor 0.7.1

Unreal Engine 5.9 · Win64 · Development Editor · [README](README.md) · [日本語](README_ja.md)

## 0.7.1

- Open English and Japanese sheets in the editor, create pairs and switch languages while preserving separate drafts and undo histories.
- Unreal references support display names, inline chips and standalone cards. Quick Preview keeps navigation in the originating preview. Git status uses the last fetched upstream when available.
- Review import, export, Unreal MCP and reference skills individually. An optional startup check reports available local updates without overwriting edited files.
- Large sheets require fewer UTF-8 and Markdown scans. Plain table previews skip unused scrollbars. Use the `MDHarbor::` CPU scopes in Unreal Insights to examine slow operations, and filter the Output Log by module.
- [MCP verification](Docs/en/Testing.md) reuses one verified connection for Japanese and English checks. Short-lived requests keep background editors responsive between tests without changing editor preferences.
- 日英シートの作成と切り替えに対応し、下書きと編集履歴を言語ごとに保持します。
- UE 参照に表示名、インライン表示、カードを追加しました。クイックプレビュー内の移動先を修正し、Git の取得済み追跡先との比較に対応しました。
- 取り込み、書き出し、Unreal MCP、参照のスキルを個別に確認できます。起動時の更新通知は設定で切り替えられ、ローカルの編集には手を加えません。
- 大きなシートで UTF-8 と Markdown の重複した走査を減らし、単純な表のセルではプレビューに不要なスクロールバーの生成を省きました。遅い操作は Unreal Insights の `MDHarbor::` で始まる CPU 計測区間で調べられます。出力ログも担当モジュール別に絞れます。
- [MCP の一括検証](Docs/ja/Testing.md)では、接続先を確認して日英の検査で接続を共有します。UE の設定を変えずに、バックグラウンドでの検査間の待ち時間を短縮しました。

- The 95 vector icons are readable when opened directly in a browser. They retain their original Slate tint and dimensions in Unreal Editor.
- ブラウザーで直接開いても 95 点のアイコンを確認できるようにしました。UE 内では従来の色とサイズを維持します。
- 在浏览器中直接打开 95 个图标时也能看清图形，UE 内的颜色和尺寸保持不变。
- 95개 아이콘을 브라우저에서 바로 확인할 수 있습니다. UE의 색상과 크기는 그대로 유지됩니다.
- Les 95 icônes sont lisibles dans le navigateur. Leur teinte et leur taille dans UE restent inchangées.
- Alle 95 Symbole sind im Browser sichtbar. Farbe und Größe in UE bleiben unverändert.
- Los 95 iconos se ven al abrirlos en el navegador. Conservan su color y tamaño en UE.
- Os 95 ícones aparecem ao abrir os arquivos no navegador. A cor e o tamanho no UE continuam iguais.

## 0.7.0

## [English](Docs/en/Guide.md)

- Resize an image by dragging a handle or choose a width, alignment and description together. Move an entire list branch, find a destination for a block or swap two selections.
- Select text for underline, highlighting, size and spacing. Right-click or press `Shift+F10` for contextual commands. The editor uses its own scalable icons.

## [日本語](Docs/ja/Guide.md)

- 画像の端をドラッグして幅を変えられます。説明、配置、幅をまとめて適用することもできます。リストの子項目をまとめて移動したり、移動先のブロックを検索して入れ替えたりできます。
- 文字を選択して下線、マーカー、文字サイズ、行間を調整できます。右クリックか `Shift+F10` でその場所の操作を開けます。アイコンを拡大率に合わせて描画する自作のベクターに変更しました。

## [简体中文](Docs/zh-Hans/Guide.md)

- 拖动手柄即可调整图片大小，也可以同时设置宽度、对齐方式和说明。支持随父项移动子项，搜索目标块或交换两组块。
- 选中文字即可设置下划线、高亮、字号和间距。右键单击或按 `Shift+F10` 打开上下文菜单。编辑器现使用自制的矢量图标。

## [한국어](Docs/ko/Guide.md)

- 이미지의 조절점을 끌어 크기를 바꾸거나 너비, 맞춤, 설명을 한 번에 적용할 수 있습니다. 하위 항목을 함께 이동하거나 블록을 검색해 자리를 바꿀 수 있습니다.
- 텍스트를 선택해 밑줄, 강조, 글자 크기와 간격을 조절합니다. 마우스 오른쪽 버튼을 클릭하거나 `Shift+F10`을 눌러 상황에 맞는 메뉴를 엽니다. 편집기 전용 벡터 아이콘을 추가했습니다.

## [Français](Docs/fr/Guide.md)

- Redimensionnez une image en tirant une poignée ou réglez sa largeur, son alignement et sa description en une fois. Déplacez un élément avec ses sous-éléments, cherchez un bloc de destination ou permutez deux groupes de blocs.
- Sélectionnez du texte pour le souligner, le surligner, changer sa taille ou ajuster l’espacement. Un clic droit ou `Maj+F10` ouvre le menu contextuel. L’éditeur utilise ses propres icônes vectorielles.

## [Deutsch](Docs/de/Guide.md)

- Ziehen Sie an einem Bildgriff oder ändern Sie Bildbreite, Ausrichtung und Beschreibung in einem Schritt. Verschieben Sie Listeneinträge mit ihren Unterpunkten, suchen Sie den Zielblock oder tauschen Sie zwei Blockgruppen.
- Markieren Sie Text, um ihn zu unterstreichen, hervorzuheben oder Größe und Abstände anzupassen. Ein Rechtsklick oder `Umschalt+F10` öffnet das Kontextmenü. Der Editor nutzt eigene skalierbare Symbole.

## [Español](Docs/es/Guide.md)

- Arrastra un controlador para redimensionar una imagen o aplica a la vez el ancho, la alineación y la descripción. Mueve un elemento con sus subelementos, busca el bloque de destino o intercambia dos grupos de bloques.
- Selecciona texto para subrayarlo, resaltarlo o ajustar el tamaño y el espaciado. Haz clic con el botón derecho o pulsa `Mayús+F10` para abrir el menú contextual. El editor usa iconos vectoriales propios.

## [Português (Brasil)](Docs/pt-BR/Guide.md)

- Arraste uma alça para redimensionar a imagem ou aplique largura, alinhamento e descrição de uma só vez. Mova um item com os subitens, busque o bloco de destino ou troque dois grupos de blocos de lugar.
- Selecione o texto para sublinhar, realçar ou ajustar o tamanho e o espaçamento. Clique com o botão direito ou pressione `Shift+F10` para abrir o menu de contexto. O editor usa ícones vetoriais próprios.
