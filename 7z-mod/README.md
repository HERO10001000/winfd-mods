# WinFD 7z 対応改造 作業記録

作業日: 2026-12-11
対象: WinFD 1.05b Build 627 + 非公式パッチ p5（`C:\app\WinFD627\WinFD.exe`）
結果: 7z 書庫の一覧表示・ファイル表示・展開が WinFD 上で動作することを確認済み

---

## 1. 再改造の手順（同じ版の場合）

1. 改造前の p5 版 `WinFD.exe` を用意する（パッチなしの β627 に、https://github.com/ghhin/winfd-patches の p5 を当てたもの）。
2. `7z922002.zip`（7-ZIP32.DLL 9.22.00.02。入手先は下の「入手元」）を入手して `original\` に置き、展開して `7-zip32.dll` を取り出す。このファイルはリポジトリに含めていない。
3. PowerShell で実行する。

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File C:\app\WinFD627\7z-mod\Build-WinFD7z.ps1 `
       -WinFDExe   C:\app\WinFD627\WinFD_p5.bak `
       -SevenZipDll <展開先>\7-zip32.dll `
       -OutDir     C:\app\WinFD627\7z-out
   ```

4. 出力された `WinFD_7z.exe` と `UNGCA32.DLL` を WinFD のフォルダに置く。**DLL は exe と同じフォルダに必須。**

スクリプトは書き換え位置を**バイト列のパターンで検索**します（2026-12-11 に固定オフセット方式から変更）。

- 3 つのパターンがどれも「ちょうど 1 か所」見つかったときだけ書き出します。0 か所や複数か所なら、何も書き出さずに止まります。
- 入力が検証済みの p5 の場合は、出力ハッシュも照合します。
- それ以外の版では警告を出したうえで適用を試みます。
- 入力ファイルは変更しません。出力先に同名ファイルがあれば中止します。

動作確認の結果:

| 入力 | 結果 |
| --- | --- |
| 627 p5 | 検証済みの出力と完全一致（`e07d3b76…`） |
| 627 パッチなし（WinFD.org） | 同じ位置で適用。変更は想定どおりの 28 バイトのみ |
| 6.19 | 別の位置（0x8434A / 0x21F4 / 0x846A8）で適用可。WinFD での動作は未確認 |
| 7z 改造済み exe | 「見つかりません」で中止（二重適用の防止） |

| ファイル | SHA-256 |
| --- | --- |
| 入力: WinFD.exe（627 p5） | `56fe73591c4de25dc597ea28715ec3f41b4f4272f332c7ae3e5a8c7fd0743de4` |
| 入力: 7-zip32.dll 9.22.00.02 | `a82d2b10960f9ebaf5b9d56e2f495c72c22f5de542740d585ab14cb0b291999c` |
| 入力: 7z922002.zip（配布 zip） | `a78a17da73df8790a93a3ed9664788301e5dc8a9dff9d45cda7faa900135d7b7` |
| 出力: WinFD_7z.exe | `e07d3b76b57348bb6273ffc0a6ec72948f69623dd5e0befb00062f291f0c1fbb` |
| 出力: UNGCA32.DLL | `e1aca94c5b613c5722061e38468a182bc7ac9ba71dbcebaea638a158eedc0d72` |

## 2. 仕組み

WinFD は統合アーカイバ DLL の名前・API 接頭辞・拡張子を固定の表で持っており（.data 0x487030〜、1件 0x42 バイト）、7-ZIP32.DLL には対応していない。

| 種別フラグ | DLL | 接頭辞 | 拡張子 |
| --- | --- | --- | --- |
| 0x0001 | UNLHA32 | Unlha | LZH |
| 0x0002 | LMZIP32 | Unzip | ZIP |
| 0x0004 | UNZIP32 | UnZip | ZIP |
| 0x0008/0x0010 | TAR32 | Tar | TAR/TAZ/TGZ/BZ2/GZ/Z |
| 0x0020 | UNARJ32J | Unarj | ARJ |
| 0x0040 | CAB32 | Cab | CAB |
| 0x0080 | UNRAR32 | Unrar | RAR |
| **0x0100** | **UNGCA32** | **UnGCA** | **GCA → 7Z に転用** |
| 0x0200 | BGA32 | Bga | GZA/BGA |

ほぼ使われない GCA の枠を 7z 用に転用した。

- **EXE 側**: 拡張子を `7Z` にし、GCA 専用の処理を 7-zip32.dll 向けに直す。
- **DLL 側**: 公式 7-zip32.dll の関数名 `SevenZip*`（66個）を `UnGCA*` に書き換え、`UNGCA32.DLL` という名前にする。関数名は短くなるだけで、並び順は変わらない（GetProcAddress の二分探索に必要）。

## 3. EXE の書き換え箇所（ファイルオフセット。この exe はファイル位置 = RVA、ImageBase 0x400000）

| オフセット | 元 | 新 | 理由 |
| --- | --- | --- | --- |
| 0x8735C | `GCA\0` | `7Z\0\0` | 拡張子の照合用 |
| 0x87360 | `GCA\0` | `7Z\0\0` | 表示用の拡張子一覧 |
| 0x228B | `BF 10 00 00 00` | `BF 00 00 00 00` | GCA の時だけ CheckArchive にモード 0x10 を渡している（0x402284）。7-zip32 はモード4以上で FALSE を返すため「不正な 7Z ファイルです」になる → モード0に |
| 0x876D8 | `ex` | `x` | GCA 展開コマンド → 7-zip のパス付き展開 |
| 0x876D0 | ` -yx0` | ` -aoa` | 上書き指定時 → 全て上書き |
| 0x876C8 | ` -yx1` | （空） | 上書きしない指定時 → 7-zip の確認ダイアログ |
| 0x876C0 | ` -xx0` | （空） | GCA 固有スイッチ |
| 0x876B8 | ` -xx1` | （空） | GCA 固有スイッチ |
| 0x876B0 | ` -p ` | ` -p` | 7-zip はパスワードを `-pXXX` で指定 |

展開スイッチは関数 0x402720 で組み立てる（GCA 分岐は 0x4029F5）。上の文字列はどれも GCA 分岐からしか参照されないことを確認済み。

展開先の書式 `%s "%s" "%s" "%s"`（0x4267D9 など）は全形式で共通。7-zip32 の `<command> 書庫 基準ディレクトリ\ ファイル` 書式とそのまま合うので、変更していない。

## 4. 調べ方（別の版に適用する場合）

まずは `Build-WinFD7z.ps1` をそのまま実行してみる（パターン検索なので、該当箇所が変わっていなければ自動で適用される）。
「見つかりません」「複数」で止まった場合や、適用後に動かない場合は、次の手順で調べ直す。

1. 書庫表の位置: exe 内の `UNGCA32` / `UnGCA` / `GCA` 文字列を検索する。
2. CheckArchive モード: `66 81 FE 00 01 75 05 BF 10 00 00 00`（`cmp si,0x100 / jne / mov edi,0x10`）を検索する。
3. 展開コマンド: 文字列 `ex`、` -yx0` などを探し、それを push しているコードが GCA 分岐だけであることを確認する。
4. エラーの調べ方: エラーメッセージ文字列 → それを参照するコード → 戻り値の分岐、の順にたどる。`tools\dis.py` で逆アセンブルできる（要 `pip install capstone`。作業用 venv 推奨）。

   ```
   python -I tools\dis.py <exe> <開始ファイルオフセット16進> <長さ16進>
   ```

## 5. tools フォルダ

| ファイル | 用途 |
| --- | --- |
| `pe_exports.ps1` | PE のセクションとエクスポート名を一覧表示する |
| `dis.py` | 32bit 逆アセンブル（capstone）。文字列参照に注釈を付ける |
| `test_ungca.ps1` | UNGCA32.DLL 単体テスト（バージョン・判定・一覧・`e` 展開）。**32bit PowerShell で実行** |
| `test_check.ps1` | CheckArchive をモード別に呼ぶテスト（32bit） |
| `test_x.ps1` | WinFD と同じ `x -aoa` 形式の展開テスト（32bit） |

32bit PowerShell: `C:\Windows\SysWOW64\WindowsPowerShell\v1.0\powershell.exe`

例:

```powershell
& C:\Windows\SysWOW64\WindowsPowerShell\v1.0\powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File tools\test_ungca.ps1 -DllDir C:\app\WinFD627 -Archive C:\app\WinFD627\7zテスト\テスト.7z `
  -OutDir C:\temp\ext -Extract "sub\日本語ファイル.txt"
```

## 6. 制限・注意

- 改造版では GCA 書庫は開けない。
- 7z ではパス無視展開（WinFD の「ディレクトリを無視」）が効かず、常にフォルダ構成付きで展開される。
- 7-zip32.dll 9.22 は 2017 年版のため、新しい 7-Zip の特殊なフィルタ付き書庫は読めない可能性がある。その場合は非公式の新版 ytakanashi/7-zip32_ungarbled（<https://github.com/ytakanashi/7-zip32_ungarbled>）の 32bit 版 7-zip32.dll を `-SevenZipDll` に指定する。関数名が全て `SevenZip*` で始まればスクリプトの汎用処理で変換できる（ハッシュ未検証の警告が出る）。
- 書庫を作成（圧縮）する操作は未検証。GCA の枠はもともと展開専用。

## 7. 入手元

- 7-ZIP32.DLL 9.22.00.02（秋田 稔 氏）: https://www.madobe.net/archiver/lib/7-zip32.html （`7z922002.zip`）
- 作者サイト: http://akky.xrea.jp/
- 参考: 4.42.00.03 以前には脆弱性あり（JVN#62868899）。9.22.00.02 は対象外。
