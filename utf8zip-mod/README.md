# UTF-8 の zip 対応（zip の中のファイル名の文字化け対策）

- 作成: 2026-12-13
- 対象: `C:\app\WinFD627\WinFD.exe`（1.05b 627 p5 ＋ 7z 改造。exe 本体は変更していない）
- 方式: `version.dll`（unicode-mod）の v5 に組み込んだ。ソースは `unicode-mod\src\zipredir.c`。
- 状態: 自動テスト合格（`test_zip.exe` 62/62。エンジンが ungarbled 版の場合と UNGCA32 だけの場合の両方）。WinFD での確認: v14（2026-12-16）で、zip の中身の一覧とビュワーでの表示を確かめた。v16（2026-12-16）で、フォルダを保った展開を確かめた。

## 症状と原因
最近の zip 作成ソフト（7-Zip、Windows 11、macOS、Linux など）は、zip の中のファイル名を UTF-8 で記録する。WinFD がそれを開くと、ファイル名が化けていた。

| zip の種類 | LMZIP32 1.20 | UNZIP32 5.42 | 7-zip32 9.22（UNGCA32） | 7-zip32 ungarbled 26.04 |
| --- | --- | --- | --- | --- |
| UTF-8（目印あり） | 化ける | 化ける | 正しい | 正しい |
| UTF-8・目印なし・作成環境 Unix（macOS / Linux） | 化ける | 化ける | 化ける | **正しい** |
| UTF-8・目印なし・作成環境 MS-DOS（まれ） | 化ける | 化ける | 化ける | 化ける |
| 従来の Shift-JIS | 正しい | 正しい | 正しい | 正しい |

- 「目印」は、zip の各項目にある「名前は UTF-8」というフラグ（bit 11）を指す。
- WinFD は zip を `LMZIP32.DLL`（設定で `UNZIP32.DLL` に切り替えられる）で開く。どちらの DLL も、名前のバイト列を変換せずに WinFD に返していた。

## 仕組み
WinFD.exe が `LMZIP32.DLL` / `UNZIP32.DLL` から次の関数を `GetProcAddress` で取得したときに、`version.dll` の関数を返す。

- 対象の関数: `Unzip` / `UnZip`（命令）、`CheckArchive`、`OpenArchive`、`FindFirst`、`FindNext`、`CloseArchive`
- 処理するエンジン: WinFD フォルダの `7-zip32.dll`（ungarbled 版）を使う。ない場合は `UNGCA32.DLL`（7z 改造で入れた 7-zip32 9.22）を使う。
- 7-zip32 は名前を Unicode にしてから `WideCharToMultiByte` で返す。その時点で wfdu の変換（CP932 ＋ 外字 4 バイト）がかかるので、絵文字なども扱える。
- 圧縮（`Zip`）、`GetVersion`、`GetRunning` などは、元の LMZIP32 のままにした。

### WinFD が送る命令と、7-zip32 に送る命令
2026-12-13 に、WinFD の実際の呼び出しを記録して確認した。

| WinFD → LMZIP32 | 意味 | 7-zip32 へ |
| --- | --- | --- |
| `-v "書庫"` | 一覧（WinFD はこの文字から中身の一覧を作る） | 7-zip32 で項目を読み、元の DLL と同じ書式の文字を作る（v14） |
| `-x -j -o "書庫" "一時フォルダ\" "名前"` | 表示のための取り出し（フォルダを保つ） | `x -aoa "書庫" "一時フォルダ\" @リスト` |
| `-u -j -o "書庫" "展開先\" @$UNPACK.LST` | U キーの展開（フォルダを保つ） | 新しいものだけ選んでから `x -aoa ...` |
| `-u -o ...`（`-j` なし） | 「ディレクトリ構造を無視する」をオンにした展開 | 新しいものだけ選んでから `e -aoa ...` |

- `-j` の意味は DLL によって逆になる（2026-12-16 に元の DLL で確かめた）。LMZIP32 では `-j` ありでフォルダを保ち、なしで直下に展開する。UNZIP32（Info-ZIP）では `-j` ありでフォルダを無視する。呼ばれた DLL の意味で読み、フォルダを保つときは `x` に、直下に展開するときは `e` に変換する（v16。v5〜v15 は UNZIP32 の意味で読んでいたので、LMZIP32 の設定ではフォルダが無視されていた）。`-o` または `-u` があるときは `-aoa`（上書き）、どちらもないときは `-aos`（既存のファイルは飛ばす）にする。
- `-u` は 7-zip32 に同じ機能がない。そこで項目を一覧し、展開先にないもの、または展開先より 2 秒を超えて新しいものだけを選んで渡す。
- `-P パスワード` は `-p` に変換する。
- `-v` の結果（v14 で修正）: v5〜v13 は `l "書庫"` の結果（7-Zip の書式）をそのまま返していた。WinFD はその書式を読めず、「アーカイブの中にファイルがありません」となって zip の中身を表示できなかった。v14 からは、`OpenArchive`・`FindFirst`・`FindNext` で項目を読み、呼ばれた DLL（LMZIP32 または UNZIP32）と同じ書式の文字を作る（名前の区切りは `/`）。
- 名前は一時リストファイルで渡す。`*.*` は `*` に変換する（7-Zip の `*.*` は「拡張子があるもの」という意味になるため）。

### 7-zip32 ungarbled 版の副作用への対策
ungarbled 版（7-Zip 19.00 以降が土台）は、最初の処理のときに `SetDefaultDllDirectories(SYSTEM32 | USER_DIRS)` をプロセス全体に対して呼ぶ。そのままでは、WinFD が自分のフォルダの DLL（LMZIP32、UNGCA32、WfdTool など）を名前で読めなくなる（`test_dlldir.exe` で再現した。エラー 126）。
`version.dll` は、書庫 DLL からのこの呼び出しを横取りして何もしない（WinFD.exe 本体からの呼び出しは対象外）。`wfdu.log` があれば `SetDefaultDllDirectories(c00) from an archiver DLL ignored` と記録する。

## 導入・解除
- 導入: `version.dll`（v5）と `7-zip32.dll` を WinFD.exe と同じフォルダに置く。
- zip だけ元に戻す: WinFD のフォルダに、`wfdu_nozip` という名前の空ファイルを置く（WinFD の再起動は不要。次に zip を開いたときから効く）。
- ungarbled 版をやめる: `7-zip32.dll` を消す。目印ありの UTF-8 の zip は UNGCA32 で引き続き読める。

## 7-zip32.dll（ungarbled 版）
- 名称: 7-zip32.dll/7-zip64.dll/7z.dll 文字化け対策版 Ver.26.04.00.01（x@rgs / Y.R.Takanashi 氏、LGPL、非公式版）
- 配布元: https://frostmoon.sakura.ne.jp/7-zip32_ungarbled/ 。ソースは https://github.com/ytakanashi/7-zip32_ungarbled 。
- 入手したファイル: `7z2604001_ungarbled.zip`（md5 `cdba4393cd05efac31d7e9ff8576a3c9`。配布ページの値と一致）。このリポジトリには含めていない。試験で使う場合は、配布元から入手して `original\` に置く。
- 使っているのは、その中の通常版 `7-zip32.dll`（32bit、sha256 `50b2e0dc0849f70e6f25ca2bb7250be0820e68b22570bb5c9b07edda0d3df9cf`、署名なし）。
- `7-zip32-full\`（7z.dll 対応版）は使わない。7-Zip 本体のインストールが必要になるため。
- 動作には `Normaliz.dll` が必要（Windows 10 には標準で入っている）。
- 目印なしの zip は、作成環境が Unix の場合だけ UTF-8 として読む（`Src\CPP\7zip\Archive\Zip\ZipItem.cpp` の `GetUnicodeString`）。UTF-8 として正しくない名前は、従来どおり CP932 として読む。macOS の分解された名前（NFD）は NFC にまとめ直す。

## 制限
- 作成環境が MS-DOS で、目印のない UTF-8 の zip は化けたまま（ungarbled 版の判定対象外）。
- zip の圧縮は従来どおり LMZIP32 で行う。絵文字などの名前は外字 4 バイトのまま記録されるので、ほかのソフトでは化ける（この改造の前からの制限）。
- ungarbled 版は、作者自身が「非公式版で、何が起こるかわからない」と断っている。

## ファイル
| パス | 内容 |
| --- | --- |
| `..\unicode-mod\src\zipredir.c` | 中継処理のソース（`wfdu.c` が `#include` する） |
| `test\test_zip.c` | WinFD と同じ手順で LMZIP32 を呼ぶ試験（62 項目。`-v` の文字が元の LMZIP32・UNZIP32 の出力と 1 バイトも違わないこと、展開後のフォルダ構造が元の DLL と同じことの確認を含む） |
| `test\list_zip.c`, `test\compare.py` | DLL ごとに名前の読め方を比べる道具 |
| `test\test_dlldir.c` | `SetDefaultDllDirectories` の副作用の再現と、対策の確認 |
| `test\make_zips.py` | 試験用 zip（`test\z\`）を作り直す |
| `test\run_tests.ps1` | ビルドと試験を、WinFD フォルダとは別の作業フォルダで行う |
| `C:\app\WinFD627\utf8zipテスト\` | WinFD で手で試すための zip |

## 試験
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File C:\app\WinFD627\utf8zip-mod\test\run_tests.ps1 -Python C:\temp\wfdu-venv\Scripts\python.exe
```
`test\run\` に、新しくビルドした `version.dll` と、LMZIP32・UNGCA32・7-zip32 の写しを置いて試験する。動作中の WinFD のファイルには触れない。`-v` の比較のため、名前を変えた写し `LMZIP32o.DLL`・`UNZIP32o.DLL`（横取りされない）も置く。UNZIP32 は `test\UNZIP32_542.DLL`（UNZIP32.DLL 5.42、各自で入手）があるときだけ比べる。
