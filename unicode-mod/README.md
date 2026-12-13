# wfdu — WinFD Unicode ファイル名対応

WinFD は CP932（Shift-JIS）専用の ANSI プログラムです。絵文字・`é`・`〜`（U+301C）・ハングルなど、CP932 で表せない文字を含むファイル名を扱えません。
`version.dll` の代役を WinFD のフォルダに置いてファイル名を変換し、これらのファイルを一覧・表示・コピー・移動・削除・展開できるようにしたものです。

- 作成: 2026-12-11
- 対象: `C:\app\WinFD627\WinFD.exe`（1.05b 627 p5 + 7z 改造。exe 本体は変更していない）
- 状態: 自動テスト合格（test.exe 38/38、test_arc.exe 7/7、test_free、render_cmp）。WinFD での実使用（一覧表示・ファイル操作・7z・終了処理）も問題なし（v4、2026-12-11 確認）
- 最新: v5（2026-12-13）。UTF-8 の zip 対応を追加した（`..\utf8zip-mod\README.md`）。v4 は `C:\app\WinFD627\version_v4.dll` として残してある。

## 導入・削除
- 導入: `build\version.dll` を WinFD.exe と同じフォルダに置く。
- 削除: その `version.dll` を消す（WinFD 終了後）。完全に元の動作に戻る。
- ログ: 同じフォルダに `wfdu.log` があるあいだだけ、横取りしたモジュールを記録する。

## 仕組み
1. WinFD は `VERSION.dll` を静的に読み込む。`version.dll` は KnownDLLs にないので、exe のフォルダにある代役が先に読まれる。本物の機能は `%windir%\System32\version.dll`（WOW64 では SysWOW64）に中継する。
2. 起動時に、WinFD.exe と exe のフォルダにある DLL のインポートテーブル（IAT）を書き換える。
3. 書き換えた側が後から `LoadLibrary` で読んだ DLL（書庫 DLL・Susie プラグインと、その依存 DLL）も書き換える。
   - `%windir%` 内の DLL は、CompanyName が Microsoft のものは除外する。UNLHA32 / UNRAR32 などのサードパーティー製は対象にする。
   - Windows が自分で読み込んだシェル拡張（WinRAR・7-Zip の右クリックメニューなど）は対象外にする。
4. 横取りする API:
   - **kernel32**: `FindFirstFile(Ex)A`, `FindNextFileA`, `CreateFileA`, `DeleteFileA`, `Create/RemoveDirectory(Ex)A`, `CopyFile(Ex)A`, `MoveFile(Ex)A`, `Get/SetFileAttributes(Ex)A`, `Set/GetCurrentDirectoryA`, `GetFullPathNameA`, `GetShort/LongPathNameA`, `GetTempPathA`, `GetTempFileNameA`, `SearchPathA`, `FindFirstChangeNotificationA`, `GetDiskFreeSpace(Ex)A`, `GetDriveTypeA`, `GetVolumeInformationA`, `WinExec`, `_lopen`, `MultiByteToWideChar`, `WideCharToMultiByte`（WinFD.exe 本体には入れない）, `LoadLibrary(Ex)A/W`, `GetProcAddress`
   - **shell32**: `SHFileOperationA`, `ShellExecute(Ex)A`, `SHGetFileInfoA`, `DragQueryFileA`, `SHGetPathFromIDListA`
   - **version**: `GetFileVersionInfo(Size)(Ex)A`
   - `GetProcAddress` も横取りするので、p5 パッチが動的に取得する `MultiByteToWideChar` なども変換される。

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

- `ExtTextOutA` / `TextOutA` では、各文字の送り幅を A 版で描いた場合とまったく同じにする（`lpDx` があればバイトごとの和、なければ `GetTextExtentPoint32A` で 1 文字ずつ測る）。後ろの列の位置は変わらない。
- `DrawTextA` は `DrawTextW` にそのまま置き換えるので、本来の文字幅で詰めて描かれる（ダイアログ用）。
- 足りない字形は Windows のフォントリンクが補う。ＭＳ ゴシックで、絵文字（白黒）・é・〜・ハングルの表示を確認済み。
- `test\render_cmp.c` で、代役 DLL のあり／なしを画素単位で比較した。違いは印の枠の中だけで、枠の外の文字は 1 ドットも動かない。
  - ただし、外字表示のときは文字の背景の帯が 1 ドット高かった。普通の行と同じ高さにそろったので、その分だけは変わる。
- まだ外字のまま表示されるもの: タイトルバー、ステータスバー、ツリー、ダイアログの入力欄など（`SetWindowTextA` / `SendMessageA` で設定される文字）。

## UTF-8 の zip 対応（v5、2026-12-13）
WinFD.exe が `LMZIP32.DLL` / `UNZIP32.DLL` から zip を開く関数を取得すると、`src\zipredir.c` の関数を返す。処理は 7-zip32（WinFD フォルダの `7-zip32.dll`、なければ `UNGCA32.DLL`）が行うので、zip の中の UTF-8 の名前も正しく扱える。

- 詳細は `..\utf8zip-mod\README.md` を参照。
- 書庫 DLL からの `SetDefaultDllDirectories` の呼び出しは、何もせず成功を返すようにした。7-zip32 ungarbled 版が、プロセス全体の DLL 検索先を変えてしまうため。
- `wfdu_nozip` という空ファイルを置くと、zip の処理だけ元の LMZIP32 に戻せる。

## 制限
- 一覧以外のタイトルバー・ツリー・ダイアログの入力欄などでは、変換した文字は外字（四角など）2 文字で表示される。
- 名前の変更で新しく絵文字を入力することはできない。既存の文字を残したままの変更はできる。外字 2 文字の片方だけを消すと名前が壊れる。
- 外字（EUDC）を 2 文字続けて入力すると、変換結果と区別できない場合がある。
- 1 つの名前が 259 バイトを超えると、従来どおり `?` に置き換わる。

## ファイル
| パス | 内容 |
| --- | --- |
| `src\wfdu.c`, `src\version.def` | 代役 DLL のソース |
| `src\zipredir.c` | zip を 7-zip32 で処理する部分（v5。`wfdu.c` が `#include` する） |
| `test\test.c` | ファイル操作のテスト（作業フォルダを引数に指定） |
| `test\test_arc.c` | 書庫 DLL（UNGCA32 = 7-zip32）のテスト |
| `build.ps1` | ビルド（Python の `ziglang` パッケージが必要） |
| `build\` | ビルド結果 |

## ビルド
```powershell
python -m venv C:\temp\wfdu-venv
C:\temp\wfdu-venv\Scripts\python -m pip install ziglang
powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 -Python C:\temp\wfdu-venv\Scripts\python.exe
```

## テスト
`test.exe` と `version.dll` を同じフォルダに置き、空の作業フォルダ（ASCII のパス）を指定して実行する。
`version.dll` を外して実行すると、従来の WinFD と同じ失敗が再現する（36 項目中 21 項目が失敗）。
