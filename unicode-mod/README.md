# wfdu — WinFD Unicode ファイル名対応

WinFD は CP932（Shift-JIS）専用の ANSI プログラムです。絵文字・`é`・`〜`（U+301C）・ハングルなど、CP932 で表せない文字を含むファイル名を扱えません。
`version.dll` の代役を WinFD のフォルダに置いてファイル名を変換し、これらのファイルを一覧・表示・コピー・移動・削除・展開できるようにしたものです。あわせて、元の WinFD が今の Windows で起こす不具合のいくつかも直します。

- 作成: 2026-12-11
- 対象: `C:\app\WinFD627\WinFD.exe`（1.05b 627 p5 + 7z 改造。exe 本体は変更していない）
- 最新: v17（2026-12-23）

| 版 | 日付 | 内容 |
| --- | --- | --- |
| v1〜v2 | 2026-12-11 | ファイル名の変換（開く・コピー・移動・削除・展開など） |
| v3 | 2026-12-11 | 終了時に固まる不具合の対策（元の WinFD の不具合） |
| v4 | 2026-12-11 | 一覧で本来の文字を表示する |
| v5 | 2026-12-13 | UTF-8 の zip 対応（`..\utf8zip-mod\README.md`） |
| v6 | 2026-12-13 | ショートカット作成で名前が化ける問題を修正 |
| v7 | 2026-12-13 | クリップボードへのコピーを修正（Explorer に貼り付けられなかった） |
| v8 | 2026-12-13 | プロパティが開かない不具合を修正（元の WinFD の不具合） |
| v9 | 2026-12-14 | ビュワーの検索で固まる不具合の対策（元の WinFD のメモリの不具合） |
| v10 | 2026-12-14 | 濁点などの結合文字（macOS 由来の NFD の名前）の後ろに空白が見える問題を修正 |
| v11 | 2026-12-14 | 簡体字・絵文字など、CP932 に無い文字の後ろに空白が見える問題を修正（本来の幅で詰めて描く） |
| v12 | 2026-12-14 | パスに CP932 に無い文字があると、メディア再生（Enter）ができない問題を修正 |
| v13 | 2026-12-15 | 長い名前が `?` になる問題と、長い名前のフォルダが空白になり操作できない問題を修正 |
| v14 | 2026-12-16 | zip の中身が表示されない（「アーカイブの中にファイルがありません」となる）問題を修正（v5 からの不具合） |
| v15 | 2026-12-16 | 名前だけを描く所（zip の中身の一覧など）で、é や絵文字の後ろに空白が見える問題を修正 |
| v16 | 2026-12-16 | zip を展開先を指定して展開すると、中のフォルダが無視されて全部が直下に展開される問題を修正（v5 からの不具合） |
| v17 | 2026-12-23 | ビュワーで続けて検索すると落ちる不具合と、文字の選択中に落ちる不具合の対策（元の WinFD の不具合） |

- WinFD 上での確認: 一覧表示・ファイル操作・7z・終了処理（v4、2026-12-11）。コピーと貼り付け・ファイル名の文字のコピー・ドラッグ・ショートカット（v7、2026-12-13）。プロパティ（1 つ・絵文字の名前・マークした複数のファイル。v8、2026-12-13）。
- WinFD 上での確認（v9、2026-12-14）: ビュワーの検索（広いビュワーで、1 回目の検索で固まらない）。
- WinFD 上での確認（v10、2026-12-14）: NFD の濁点を含む名前が、空白なしで表示され、サイズ・日付の列もずれない。
- WinFD 上での確認（v17、2026-12-23、試験用の WinFD）: 広いビュワーでの連続検索が、v16 では 10 回目あたりで落ち、v17 では 30 回続けても落ちない。普段使いの WinFD に入れても落ちないことを確認した。
- 自動テスト（v17）: test_codefix.exe 61/61（パッチなしの β627、p5、p5 ＋ 7z 改造）。v16 までの試験と、zip の test_zip.exe 62/62（2 通り）もすべて通った。
- WinFD 上での確認（v16、2026-12-16）: zip の全ファイルを展開先を指定して展開すると、中のフォルダが保たれる。「ディレクトリ構造を無視する」をオンにすると直下に展開される。zip の中のフォルダにあるファイルもビュワーで開ける。
- WinFD 上での確認（v15、2026-12-16）: zip の中身の一覧で、é や絵文字の名前が空白なしで表示される。
- 自動テスト（v15・v16）: v14 と同じ項目がすべて通った。render_cmp に名前だけを描く例を追加した。zip の test_zip.exe は 62/62（2 通り。展開後のフォルダ構造を元の DLL と比べる試験を追加）。
- WinFD 上での確認（v14、2026-12-16）: zip で Enter を押すと中身の一覧が開き、日本語・絵文字・フォルダの名前も表示される。zip の中のファイルをビュワーで開ける。
- 自動テスト（v14）: v13 と同じ項目がすべて通った。zip の test_zip.exe は 50/50（2 通り。`-v` の文字を元の DLL の出力と比べる試験を追加）。
- WinFD 上での確認（v13、2026-12-15）: 長い簡体字・絵文字の名前が `?` にならずに表示され、ビュワーで開ける。パス全体が 259 文字・462 文字になる長い名前のフォルダに入れて、中のファイルを開ける。
- 自動テスト（v13）: v12 と同じ項目と、新しい test_long.exe 50/50 がすべて通った。
- WinFD 上での確認（v12、2026-12-14）: パスに「—」を含む mp3（ネットワークドライブ）が Enter で再生される。
- 自動テスト（v12）: v8 と同じ項目と、新しい test_mci.exe 4/4 がすべて通った。
- WinFD 上での確認（v11、2026-12-14）: 簡体字を含む名前が詰めて表示され、サイズ・日付の列もずれない。
- 自動テスト（v11）: v8 と同じ項目がすべて通った。render_cmp に簡体字と絵文字の例を追加した。
- 自動テスト（v10）: v8 と同じ項目がすべて通った。render_cmp に結合文字の例（濁点・é・埋めの空白がない行）を追加した。
- 自動テスト（v9）: v8 と同じ項目がすべて通った。
- 自動テスト（v8）: test.exe 38/38、test_arc.exe 7/7、test_free、render_cmp、test_clip.exe 11/11、test_wfdtool.exe 6/6、test_prop.exe 9/9、zip の test_zip.exe 34/34（2 通り）。
- 旧版は `C:\app\WinFD627\version_v4.dll` ～ `version_v7.dll` として残してある。

## 導入・削除
- 導入: `build\version.dll` を WinFD.exe と同じフォルダに置く。
- 削除: その `version.dll` を消す（WinFD 終了後）。完全に元の動作に戻る。
- ログ: 同じフォルダに `wfdu.log` があるあいだだけ、横取りしたモジュールや処理を記録する。

## 仕組み
1. WinFD は `VERSION.dll` を静的に読み込む。`version.dll` は KnownDLLs にないので、exe のフォルダにある代役が先に読まれる。本物の機能は `%windir%\System32\version.dll`（WOW64 では SysWOW64）に中継する。
2. 起動時に、WinFD.exe と exe のフォルダにある DLL のインポートテーブル（IAT）を書き換える。
3. 書き換えた側が後から `LoadLibrary` で読んだ DLL（書庫 DLL・Susie プラグインと、その依存 DLL）も書き換える。
   - `%windir%` 内の DLL は、CompanyName が Microsoft のものは除外する。UNLHA32 / UNRAR32 などのサードパーティー製は対象にする。
   - Windows が自分で読み込んだシェル拡張（WinRAR・7-Zip の右クリックメニューなど）は対象外にする。
4. 横取りする API:
   - **kernel32**: `FindFirstFile(Ex)A`, `FindNextFileA`, `CreateFileA`, `DeleteFileA`, `Create/RemoveDirectory(Ex)A`, `CopyFile(Ex)A`, `MoveFile(Ex)A`, `Get/SetFileAttributes(Ex)A`, `Set/GetCurrentDirectoryA`, `GetFullPathNameA`, `GetShort/LongPathNameA`, `GetTempPathA`, `GetTempFileNameA`, `SearchPathA`, `FindFirstChangeNotificationA`, `GetDiskFreeSpace(Ex)A`, `GetDriveTypeA`, `GetVolumeInformationA`, `WinExec`, `_lopen`, `MultiByteToWideChar`, `WideCharToMultiByte`（WinFD.exe 本体には入れない）, `LoadLibrary(Ex)A/W`, `GetProcAddress`, `FreeLibrary`（WinFD.exe 本体だけ）, `SetDefaultDllDirectories`（書庫 DLL だけ）
   - **shell32**: `SHFileOperationA`, `ShellExecute(Ex)A`, `SHGetFileInfoA`, `DragQueryFileA`, `SHGetPathFromIDListA`
   - **user32 / gdi32**: `ExtTextOutA`, `TextOutA`, `DrawTextA`, `SetClipboardData`
   - **ole32**: `CoCreateInstance`
   - **version**: `GetFileVersionInfo(Size)(Ex)A`
   - `GetProcAddress` も横取りするので、p5 パッチが動的に取得する `MultiByteToWideChar` なども変換される。WinFD.exe が書庫 DLL や `WfdTool.dll` から取得する一部の関数は、代わりの関数に差し替える（v5、v8。`WINMM.DLL` の `mciSendCommandA` は v12）。

## 文字の変換方式
| 元の文字 | A 側での表現 |
| --- | --- |
| CP932 で正確に往復できる文字 | 通常の CP932 |
| それ以外（絵文字、`é`、U+301C、ハングル、PUA、孤立サロゲートなど） | 4 バイト `[F0-F9][80-FC][F0-F9][80-FC]` |

- 4 バイトの値は `値 = idx1 × 1250 + idx2`、`idx = (先行バイト − 0xF0) × 125 + (後続バイト − 0x80)`。U+10FFFF まで表せる。
- このバイト列は CP932 の外字 2 文字として正しい DBCS なので、WinFD はそのまま扱える。
- 後続バイトを 0x80 以上に限定しているので、`\` や `|` などの ASCII 記号と紛らわしいバイトは出ない。
- PUA（U+E000〜F8FF）は常に 4 バイト表現にするので、本物の外字と変換結果が混ざらない。

## WinFD 終了時の無限ループ対策（v3、2026-12-11）
WinFD には、DLL を「`GetModuleHandle` で見つからなくなるまで `FreeLibrary` を繰り返す」処理（627 p5 では 0x44E31D）があり、回数の上限がない。

- 別のモジュールがその DLL に依存していると、DLL がいつまでもメモリから消えず、終了処理が永久にループする。実例では、`WINMM.dll` を QUARTZ.dll・MSVFW32.dll・StartMenuHelper32.dll が使っていた。
- このとき、ウィンドウは消えるがプロセスが残る。次に起動した WinFD は先に起動している側に処理を任せようとして待つので、「起動しない」ように見える。

対策として、WinFD.exe からの `FreeLibrary` だけを横取りし、同じハンドルに 64 回続けて呼ばれたら `FALSE`（ERROR_BUSY）を返す。WinFD はそれを失敗として扱い、次の DLL の解放に進む。打ち切ったときは `wfdu.log` に `FreeLibrary loop stopped ...` と記録する。

`test\test_free.c` で再現と修正を確認済み。代役 DLL なしでは 1 万回で打ち切るまで止まらず、ありでは 65 回目で抜ける。依存している DLL は動いたままになる。

## 表示対応（v4、2026-12-11）
`ExtTextOutA` / `TextOutA`（gdi32）と `DrawTextA`（user32）を横取りし、印の部分を本来の文字に戻して W 版で描画する。

- `ExtTextOutA` / `TextOutA` では、行全体の幅を A 版で描いた場合とまったく同じにする（`lpDx` があればバイトごとの和、なければ `GetTextExtentPoint32A` で 1 文字ずつ測る）。後ろの列の位置は変わらない。
- v10 までは、印の文字にも A 版の送り幅（4 バイト＝半角 4 文字ぶん）をそのまま与えていた。そのため、全角の文字（簡体字・絵文字など）では後ろに全角 1 文字ぶん、半角の文字（é など）では半角 3 文字ぶんの空白が見えていた。v11（2026-12-14）からは、`GetTextExtentPoint32W` で字形の幅を測り、半角何文字ぶんで足りるかを求め（切り上げ。字形が次の文字に重ならないように）、その幅で描く。余った幅は、下の結合文字と同じく、後ろの埋めの空白に回す。
- 結合文字（macOS 由来の NFD 名の濁点 U+3099 や、é を分解した U+0301 など）は v10（2026-12-14）から特別扱いする。印は 4 バイトなので全角 2 文字ぶんの幅を取るが、字形は直前の文字に重なるため、後ろに空白が残って見えていた。そこで、NFC の合成形があれば直前の文字と合成し（て＋゛→で）、送り幅を 0 にする。余った幅は、その後ろで最初に 2 つ以上続く空白（WinFD が列をそろえるための埋め）に回す。サイズや日付の列は動かない。そのような空白が無ければ（名前だけを描く zip の中身の一覧や、名前が長くて列いっぱいの行など）、余った幅は描く文字列の最後に回す（v15 から。v14 まではそれぞれの文字の直後に戻していたので、é や絵文字の後ろに空白が見えていた）。文字列全体の幅は変わらないので、後ろの列は動かない。
- é・ü・ñ など、合成済みの文字は Windows の文字種別で「結合文字」の印（`C3_NONSPACING`）も付いているが、「文字」の印（`C3_ALPHA`）も付いている。v15 から、`C3_ALPHA` が付いた文字は結合文字として扱わない（v14 までは é の送り幅が 0 になる場合があった）。
- WinFD は名前の長さをバイト数で数えて「…」で切るので、印の文字を含む名前は、表示が詰まったあとも、実際に入る長さより手前で切れることがある。
- `DrawTextA` は `DrawTextW` にそのまま置き換えるので、本来の文字幅で詰めて描かれる（ダイアログ用）。
- 足りない字形は Windows のフォントリンクが補う。ＭＳ ゴシックで、絵文字（白黒）・é・〜・ハングルの表示を確認済み。
- `test\render_cmp.c` で、代役 DLL のあり／なしを画素単位で比較した。v4 では、違いは印の枠の中だけで、枠の外の文字は 1 ドットも動かなかった。v10・v11 では、印の文字より後ろで埋めの空白より前の文字が左に詰まり、埋めの空白より後ろ（サイズ・日付など）は動かない。
  - ただし、外字表示のときは文字の背景の帯が 1 ドット高かった。普通の行と同じ高さにそろったので、その分だけは変わる。
- まだ外字のまま表示されるもの: タイトルバー、ステータスバー、ツリー、ダイアログの入力欄、右クリックメニューの項目名など（`SetWindowTextA` / `SendMessageA` / メニュー関数で設定される文字）。

## UTF-8 の zip 対応（v5、2026-12-13）
WinFD.exe が `LMZIP32.DLL` / `UNZIP32.DLL` から zip を開く関数を取得すると、`src\zipredir.c` の関数を返す。処理は 7-zip32（WinFD フォルダの `7-zip32.dll`、なければ `UNGCA32.DLL`）が行うので、zip の中の UTF-8 の名前も正しく扱える。

- 詳細は `..\utf8zip-mod\README.md` を参照。
- 書庫 DLL からの `SetDefaultDllDirectories` の呼び出しは、何もせず成功を返すようにした。7-zip32 ungarbled 版が、プロセス全体の DLL 検索先を変えてしまうため。
- `wfdu_nozip` という空ファイルを置くと、zip の処理だけ元の LMZIP32 に戻せる。
- v16 の修正: LMZIP32 と UNZIP32 では `-j` の意味が逆になる（LMZIP32 は `-j` ありでフォルダを保ち、なしで直下に展開する。UNZIP32 は `-j` ありでフォルダを無視する）。v5〜v15 は UNZIP32 の意味で読んでいたので、LMZIP32 を使う設定（標準）では、フォルダを保つはずの展開が直下になり、zip の中のフォルダにあるファイルをビュワーで開くときも食い違っていた。v16 からは、呼ばれた DLL の意味どおりに読む。
- v14 の修正: WinFD は、一覧の命令（`-v`）が返す文字から zip の中身の一覧を作る。v5〜v13 は 7-zip32 の一覧の文字（書式が違う）をそのまま返していたので、WinFD が読めず「アーカイブの中にファイルがありません」となっていた。v14 からは、呼ばれた DLL（LMZIP32 または UNZIP32）と同じ書式の文字を作って返す。

## ショートカット作成（v6、2026-12-13）
WinFD は、ショートカットを拡張機能 DLL `WfdTool.dll` の `CreateShortCut` で作る。`CreateShortCut` は `CoCreateInstance(CLSID_ShellLink, IID_IShellLinkA)` を使う。ANSI の文字列は Windows のシェルが自分で変換するので、絵文字などを含む名前では、リンク先・説明・作業フォルダが外字に化けていた（`test\test_wfdtool.c` で再現した）。

- `CoCreateInstance`（ole32）を横取りし、`IShellLinkA` を求められたら、本物の `IShellLinkW` を包んだ `IShellLinkA` を返す（`src\shlink.c`）。すべての文字列を、外字 4 バイトの変換で W 版に渡す。
- `IPersistFile` など、ほかのインターフェースは本物のオブジェクトがそのまま返す。
- `WfdTool.dll` のバイナリには依存しない。`IShellLinkA` を使うモジュールなら、どれでも同じように効く。`IShellLinkW` を使うモジュールには何もしない。
- `wfdu.log` があれば `IShellLinkA wrapped` と記録する。

## クリップボード（v7、2026-12-13）
WinFD.exe は、ファイルをクリップボードに入れるとき、DROPFILES 構造体を自分で ANSI 形式（`fWide = 0`）で作る（627 p5 では 0x46DA50）。WfdTool の `ClipBoardCopy` は使っていない。
絵文字などの名前は外字 4 バイトのまま入るので、Explorer は CP932 として読んで存在しないパスと判断し、貼り付けても何も起きなかった（2026-12-13 に利用者が確認）。ファイル名を文字としてコピーした場合（CF_TEXT）も、ほかのソフトでは外字に化けていた。

- `SetClipboardData`（user32）を横取りする（`src\clipbd.c`）。
- CF_HDROP が ANSI で外字 4 バイトを含むときは、Unicode の DROPFILES（`fWide = TRUE`）に作り直して渡す。
- CF_TEXT が外字 4 バイトを含むときは、本来の文字の CF_UNICODETEXT も一緒に入れる。CF_TEXT はそのまま残すので、WinFD 自身が貼り付けるときは従来どおり動く。
- 外字 4 バイトを含まないデータは、何も変えずに渡す。
- `test\test_clip.c` で、WinFD と同じ形で入れて、Explorer と同じ形で読み戻せることを確認した（11 項目）。WinFD 上でも、Explorer への貼り付けとメモ帳への貼り付けを確認した。
- `wfdu.log` があれば `clipboard: CF_HDROP rebuilt as Unicode` などと記録する。

## プロパティ（v8、2026-12-13）
WinFD の右クリックメニューの「（ファイル名） のプロパティ」「マークファイルのプロパティ」を選んでも、何も開かなかった。**これは元の WinFD の不具合で、普通の名前でも、`version.dll` がなくても起きる**（`test_prop` の元になった試験で、改造なしの状態で確認した）。

- 原因: WinFD はプロパティを `WfdTool.dll` の `OpenPropSheet(HWND, LPCSTR リスト)` で開く。`OpenPropSheet` はシェルの右クリックメニューを作って「properties」を実行するが、`IContextMenu::QueryContextMenu` にメニューの入れ先として NULL を渡している。今の Windows はこれを受け付けないので、何も開かずに終わる。
- 対策: WinFD.exe が `WfdTool.dll` から `OpenPropSheet` を取得すると、`src\propsheet.c` の代わりの関数を返す。`WfdTool.dll` のバイナリは書き換えない（関数名で差し替えるだけ）。確認したのは WfdTool.dll 1.22.9.10 だけ（下の「WfdTool.dll の機能と対応状況」を参照）。
  - 1 つのファイル: `SHObjectProperties(SHOP_FILEPATH)`
  - 同じフォルダの複数のファイル: `SHCreateDataObject` ＋ `SHMultiFileProperties`（1 つの画面にまとめて表示）
  - 別々のフォルダのファイル: 1 つずつ `SHObjectProperties`
  - リストは外字 4 バイトの変換で W 版にするので、絵文字などを含む名前も正しく表示される。
- `test\test_prop.c` で、普通の名前・絵文字の名前・2 つのファイルのそれぞれでプロパティの画面が開き、題名に本来の名前が出ることを確認した（9 項目）。WinFD 上でも、普通のファイル・`😀絵文字.txt`・「マークファイルのプロパティ」の 3 つで正しく開くことを確認した（2026-12-13）。
- `wfdu.log` があれば `properties: OpenPropSheet replaced`、`properties: SHObjectProperties -> 1` などと記録する。

## WinFD 本体のメモリの不具合の対策（v9、2026-12-14）
ビュワーで検索すると WinFD が固まる不具合を調べたところ、**WinFD 本体（パッチなしの β627 と p5 の両方）が、確保したメモリより多く書き込んでいる**箇所が 2 つ見つかった。はみ出した書き込みがメモリの管理情報を壊し、あとでメモリの処理が回り続けて固まっていた。

| 場所（p5） | 内容 | 確保 | 必要 |
| --- | --- | --- | --- |
| 0x447F1D | 拡張コマンドの名前（`comtitle000`〜`103`）。起動時に読み込む | 0x1A00 バイト | 104 個 × 0x65 = 0x2908 バイト（67 個目以降がはみ出す） |
| 0x46C9F0 | ビュワーの検索で、1 行の文字ごとに持つ位置の表 | 0x320 バイト（200 文字分） | 1 行の文字数 × 4 バイト。ビュワーの幅が 200 文字を超えるとはみ出す |

- 対策: WinFD.exe からの `LocalAlloc(LPTR, 0x1A00)` を 0x2A00 に、`LocalAlloc(LPTR, 0x320)` を 0x1000（v17 からは 0x2000）に大きくする（`src\heapfix.c`）。どちらの大きさも WinFD.exe の中で 1 か所ずつしか使われていない（β627 と p5 で確認）。exe は書き換えない。
- 調べ方: 試験用のフォルダで、WinFD を自作の簡易デバッガーの下で、ページヒープ（はみ出した瞬間に止まるメモリの検査）を有効にして動かした。
  - 改造していない p5 は、起動時に 1 つ目の場所で止まった。exe の確保の大きさを直すと、検索で 2 つ目の場所で止まった。
  - 両方を直すと、検査ありでも検査なしでも、1 回目の検索で固まらなくなった。
  - 改造していない p5 ＋ v9 でも、検査ありで 2 か所とも止まらないことを確認した。
- `wfdu.log` があれば `heapfix: LocalAlloc 1a00 -> 2a00` などと記録する。
- v9 のあとも残っていた不具合（続けて検索すると落ちる）は、v17 で直した（次の節）。

## WinFD 本体のビュワーのクラッシュの対策（v17、2026-12-23）
WinFD 本体（パッチなしの β627 と p5）の 2 つの処理を、起動時にメモリの上でだけ直す（`src\codefix.c`。exe のファイルは変えない）。場所はバイト列で探し、想定と違う版では何もしない。

| 場所（p5） | 症状 | 原因 | 対策 |
| --- | --- | --- | --- |
| 0x46C9E0（検索） | 広いビュワーで続けて検索すると落ちる（0x46CF03） | 1 行の文字用と、文字の種類の印用に、スタックを 200 バイトずつしか取っていない。その直後が戻り先で、200 桁目を全角文字がまたぐ行を調べると、印が戻り先を上書きする | 作業場所をそれぞれ 0x700 バイトに広げる（位置の表も 0x2000 バイトにする） |
| 0x46C1CD（マウスでの文字の選択） | 選択中に落ちる（0x46C1ED） | 行の位置を「行 × (桁数 ＋ 7)」で計算する。ウィンドウの幅を変えた直後は、桁数だけが新しく、行のバッファは古い幅のままなので、バッファの外を読むことがある | 位置がバッファの外なら、最後の行より下を指したときと同じく何もしない |

- 検索: 以前は「検索履歴を入れ直す処理（0x46C880）からの戻り先が壊れる」と見ていたが、実際に壊れていたのは、同じスタックの位置を使う検索本体（0x46C9E0）の戻り先（0x46CF89 → 0x46CF02）だった。
- 選択: 0x46C1ED で落ちた記録は実際に残っているが、WinFD の画面の操作では再現させていない。上の原因はコードから読み取ったもので、同じ条件を試験で作ると 0x46C1ED の処理が落ち、対策で落ちなくなることを確かめた。
- `test\test_codefix.c` は、WinFD.exe の 2 つの処理を直接呼ぶ。`nofix-search` / `nofix-select` を付けると対策なしで動き、落ちることを確かめられる。
- `wfdu.log` があれば `codefix: 3` と記録する（1 = 検索、2 = 選択、3 = 両方を直した）。

## メディア再生（v12、2026-12-14）
WinFD は、mp3・wav・mid などのファイルで Enter キーを押すと、Windows の MCI で再生する。開けなかったときは、代わりにビュワーで中身を表示する。

- 症状: パスに CP932 に無い文字（「—」U+2014 など）があると、再生されずにビュワーで表示された。ネットワークドライブかどうかは関係ない（ネットワークドライブでも、普通の名前なら再生できる）。
- 原因: WinFD.exe は `WINMM.DLL` の `mciSendCommandA` を `GetProcAddress` で取得し、`MCI_OPEN`（`MCI_OPEN_TYPE | MCI_OPEN_ELEMENT`）でファイルを開く（p5 の 0x44EE77、0x44F53A）。この関数は横取りしていなかったので、印のままのパスが MCI に渡り、ファイルが見つからなかった。
- 対策: WinFD.exe が `mciSendCommandA` を取得すると、`src\mci.c` の代わりの関数を返す。要素名（または別名）に印がある `MCI_OPEN` だけを、本来の文字に戻して `mciSendCommandW` で開く。ほかの命令は、そのまま本物に渡す。
- `test\test_mci.c` で、「—」・絵文字・é・簡体字を含むパスの wav が開けて長さを取れることを確認した（v11 では開けない）。WinFD 上でも、ネットワークドライブの「—」を含むフォルダの mp3 が再生されることを確認した。
- `wfdu.log` があれば `mci: MCI_OPEN via W -> 0 (dev 1)` などと記録する。

## 長い名前・長いパス（v13、2026-12-15）
CP932 に無い文字は 1 文字 4 バイトの印になるので、名前やパスが WinFD の扱える長さを超えやすい。

- 症状 1: 印にした名前が 259 バイト（`WIN32_FIND_DATAA` の `cFileName` に入る長さ）を超えると、`?` に置き換わって読めず、開けなかった。
- 症状 2: パスが長いフォルダは、中身の一覧（`フォルダ\*`）が Windows の 260 文字の制限を超えて、空白や「ファイルがありません」になった。
- 症状 3: 2 を避けて長いパスを渡すと、WinFD 本体がパスを 290 バイト以上にすると「Path=」が空白になり、そのあと落ちる（ASCII だけの名前でも同じ。元の WinFD の制限）。
- 対策 1（別名）: 長すぎる名前は「先頭＋印＋拡張子」の別名で WinFD に渡す。印は U+10FFFF より大きい値の 4 バイトで、省略した部分を DLL が覚えておき、Windows に渡すときに元の名前に戻す。一覧では「…」と表示する。
- 対策 2（`\\?\`）: 長いパスは `\\?\` 付きで W 版 API に渡す。`SetCurrentDirectoryW` が受け付けない長いカレントフォルダは、DLL の中で持ち、相対パスはそれを基準にする。
- 対策 3（長さの予算）: WinFD に見せるパスは 247 バイト（フォルダの中に短い名前が入る余地を残す）以内に収める。収まらないときは、その部分を別名にする。別名は残りの長さの半分までにして、下の階層の分を残す。それでも収まらないほど深いフォルダは、`SetCurrentDirectoryA` を「長すぎる」エラーにして落ちないようにする。
- 別名は、同じ名前と同じ親フォルダなら毎回同じになる（一覧の名前と `GetCurrentDirectoryA` のパスが一致する）。
- 別名は WinFD を起動している間だけ有効。設定や履歴に保存したパスに別名が入っていると、次に起動したときには開けない。
- `test\test_long.c` で、長い名前の一覧・開く・名前の変更、長いフォルダの中の一覧・カレントフォルダ・コピー・削除、入れ子の長いフォルダのパスが 259 バイト以内になることを確認した。

## 既知の問題（元の WinFD の不具合）
- **同じ文書で続けて検索すると落ちる**: 公開用リポジトリの `README.md`（約 12KB、2026-12-14 時点）をビュワーで広く開き、「wfdtool」を続けて検索すると、10 回目で WinFD が落ちる（毎回同じ）。
  - `version.dll` なしで、exe の確保の大きさだけを直した WinFD でも、同じように落ちた。v9 が原因ではない。
  - 落ちる場所: 検索ダイアログの処理の中。検索履歴のドロップダウンを入れ直す関数（p5 の 0x46C880）から戻るときに、戻り先が壊れていて（0x46CF2F が 0x46CF02 になる）、0x46CF03 で落ちる。壊している処理は突き止めていない。
  - Windows の記録には、改造を始める前（2026-12-07、12-09）にも、WinFD がビュワーの同じあたり（0x46C1ED）で落ちた記録がある。

## WfdTool.dll の機能と対応状況
`WfdTool.dll` は、柳 直樹 氏が作った WinFD 用の拡張モジュール（シェアウェア）で、WinFD には付属していない。このリポジトリにも含めていない。

- 作者のサイト: <http://homepage2.nifty.com/NYanagi/WfdTool.html>（WinFD の公式サイトの[ダウンロードのページ](https://www.starseed.ne.jp/winfd/download.html)からリンクされているが、今は見られない）
- 非公式の入手先: <https://hccweb6.bai.ne.jp/booboo/download.html>

> **確認した版**: WfdTool.dll 1.22.9.10（1999-10-09、SHA-256 `e70a394137bbf1ed40c9f6cf485e1e3d4a9e7e95cf38ef224dd463ff0479d295`）と WfdTlex.dll 1.22.10.9（SHA-256 `2981e3248544afccd449de64bcb98266316a422cad8b6918ad555bda05c10d87`） だけ。WfdTool.dll の最新版ではない。作者の環境では最新版が安定して動かないため、わざとこの少し古い版を使っている。ほかの版の WfdTool.dll では確認していない。

`WfdTool.dll` は WinFD のフォルダにあるので、起動時から A 版 API の変換の対象になっている。WinFD.exe が使う機能の対応状況は次のとおり。

| 機能 | 処理 | 状態 |
| --- | --- | --- |
| ショートカット作成 | `CreateShortCut` → `IShellLinkA` | v6 で対応。試験と WinFD 上で確認 |
| クリップボードへのコピー・切り取り | WinFD.exe 自身が ANSI の DROPFILES を作る | v7 で対応。試験と WinFD 上で確認 |
| ドラッグ | `DoDragAction`。パスを `MultiByteToWideChar` で変換し、`ParseDisplayName` → データオブジェクト | 対応済み。WinFD 上で確認 |
| プロパティ | `OpenPropSheet` | v8 で代わりの関数に差し替え（元の WinFD の不具合も直る）。試験と WinFD 上で確認 |
| ごみ箱へ移動・元に戻す | `SHFileOperationA` | 対応済み |
| 「送る」メニュー | `SHGetPathFromIDListA`、`ParseDisplayName` 経由 | 変換は効くはず（コードを読んで確認） |
| ファイルを開く／保存のダイアログ | `GetOpenFileNameA`（comdlg32 は Windows の DLL なので変換しない） | 絵文字などの名前は `?` になる（未対応） |

## 制限
- 一覧以外のタイトルバー・ツリー・ダイアログの入力欄・右クリックメニューの項目名などでは、変換した文字は外字（四角など）2 文字で表示される。
- 名前の変更で新しく絵文字を入力することはできない。既存の文字を残したままの変更はできる。外字 2 文字の片方だけを消すと名前が壊れる。
- 外字（EUDC）を 2 文字続けて入力すると、変換結果と区別できない場合がある。
- 長い名前は「先頭…拡張子」の別名で表示される（v13）。別名は WinFD を起動している間だけ有効。
- 「ファイルを開く／保存」のダイアログでは、絵文字などの名前は `?` になる。

## ファイル
| パス | 内容 |
| --- | --- |
| `src\wfdu.c`, `src\version.def` | 代役 DLL のソース |
| `src\zipredir.c` | zip を 7-zip32 で処理する部分（v5） |
| `src\shlink.c` | ショートカット用の `IShellLinkA` の代役（v6） |
| `src\clipbd.c` | クリップボードの `SetClipboardData` の処理（v7） |
| `src\propsheet.c` | `OpenPropSheet` の代わりの関数（v8） |
| `src\heapfix.c` | WinFD 本体が小さく確保するメモリを大きくする（v9） |
| `src\codefix.c` | WinFD 本体のビュワーの 2 つの処理を、メモリの上で直す（v17） |
| `src\mci.c` | メディア再生の `mciSendCommandA` の代わりの関数（v12） |
| `test\test.c` | ファイル操作の試験 |
| `test\test_arc.c` | 書庫 DLL（UNGCA32 = 7-zip32）の試験 |
| `test\test_free.c` | 終了時の無限ループの再現と対策の試験 |
| `test\render_cmp.c`, `test\render_test.c` | 表示の画素比較 |
| `test\test_clip.c` | クリップボードの試験（クリップボードを使い、最後に空にする） |
| `test\test_wfdtool.c` | `WfdTool.dll` のショートカット作成の試験 |
| `test\test_prop.c` | プロパティの試験（プロパティの画面を開いて、すぐ閉じる） |
| `test\test_mci.c` | メディア再生の試験（無音の wav を作って MCI で開き、すぐ閉じる） |
| `test\test_long.c` | 長い名前・長いパスの試験（一時フォルダに作って、最後に消す） |
| `test\test_codefix.c` | WinFD 本体の検索と選択の処理を直接呼ぶ試験（v17） |
| `build.ps1` | ビルド（Python の `ziglang` パッケージが必要） |
| `run_tests.ps1` | すべての試験を、別の作業フォルダで実行する |
| `build\` | ビルド結果 |

`src\` の `zipredir.c`・`shlink.c`・`clipbd.c`・`propsheet.c`・`heapfix.c`・`codefix.c`・`mci.c` は、`wfdu.c` が `#include` する。

## ビルド
```powershell
python -m venv C:\temp\wfdu-venv
C:\temp\wfdu-venv\Scripts\python -m pip install ziglang
powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 -Python C:\temp\wfdu-venv\Scripts\python.exe
```

## テスト
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File run_tests.ps1 -WinFD <WfdTool.dll・WfdTlex.dll・UNGCA32.DLL があるフォルダ>
```
- `build\` の試験と `version.dll` を、`test-run\` という作業フォルダに写して実行する。動作中の WinFD のファイルには触れない。
- `WfdTool.dll` や `UNGCA32.DLL` が見つからないときは、それを使う試験を飛ばす。
- `test_clip` はクリップボードを上書きして、最後に空にする。`test_prop` はプロパティの画面を一瞬開いて閉じる。
- `version.dll` を外して `test.exe` を実行すると、従来の WinFD と同じ失敗が再現する（36 項目中 21 項目が失敗）。
- zip の試験は `..\utf8zip-mod\test\run_tests.ps1` で行う。
