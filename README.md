# WinFD 改造（7z・Unicode ファイル名・UTF-8 zip 対応）

古い日本製ファイラー WinFD 1.05b Build 627（非公式パッチ p5 版）に、次の 3 つの機能を加える改造です。

| 改造 | 内容 | 方式 | 詳細 |
| --- | --- | --- | --- |
| 7z 対応 | 7z 書庫を展開せずに閲覧・展開する | exe の 3 か所を書き換え ＋ 7-zip32.dll を `UNGCA32.DLL` に改名して置く | [7z-mod/README.md](7z-mod/README.md) |
| Unicode ファイル名対応 | 絵文字・`é`・`〜`・ハングルなどを含むファイル名を扱う。一覧での表示、ショートカット作成、クリップボードへのコピー、プロパティにも対応 | `version.dll` の代役（exe は変更しない） | [unicode-mod/README.md](unicode-mod/README.md) |
| 元の WinFD の不具合の修正 | 終了時に固まってプロセスが残る不具合、右クリックメニューの「プロパティ」が何も開かない不具合、ビュワーの検索で固まる不具合（メモリの確保が小さすぎる 2 か所。v9） | `version.dll` に含む | [unicode-mod/README.md](unicode-mod/README.md) |
| UTF-8 の zip 対応 | zip の中の UTF-8 のファイル名を正しく扱う | `version.dll` が zip の処理を 7-zip32 に回す | [utf8zip-mod/README.md](utf8zip-mod/README.md) |

作者の環境での導入状態と、新しいパッチが出たときの手順は [改造メモ.md](改造メモ.md) にあります。

## 無保証
**この改造（ソース、スクリプト、ビルド済みの `version.dll` を含む）は無保証です。** 「現状のまま」提供し、動作・正確さ・特定の目的への適合性について、明示・黙示を問わず一切保証しません。この改造を使ったこと、または使えなかったことによって生じた損害（ファイルの消失・破損、データの損失、システムの不具合などを含む）について、作者は一切の責任を負いません。ご自身の判断と責任でお使いください。正式な条件は [LICENSE](LICENSE)（MIT License）の英文に従います。

## 注意事項
- **この改造は、WinFD の公式版ではなく、非公式パッチ版を土台にしています。** 対象は、WinFD 1.05b Build 627 に、ghhin 氏の非公式累積修正パッチ p5（「ヘルプ → バージョン情報」で `Version 1.05b 627 p5` と表示されるもの）を当てた `WinFD.exe` です。
  - 非公式パッチ: https://github.com/ghhin/winfd-patches （2026-12-08 のコミット `ce7d12b` の内容を使いました）
  - パッチなしの β627 の SHA-256: `3f8d9bc68911fb7995528444d2b693cd7ecd1e698072bd280af0c95db0e7f9b6`
  - p5 の SHA-256: `56fe73591c4de25dc597ea28715ec3f41b4f4272f332c7ae3e5a8c7fd0743de4`
- 7z 対応のスクリプトは、書き換え位置をバイト列で探すので、パッチなしの 627 と 6.19 にも適用できました。ただし、実際に WinFD を使って確かめたのは p5 だけです。
- `version.dll` は exe を書き換えないので、p5 以外の版でも動く見込みがあります。ただし、確かめたのは p5 だけです。
- **WinFD 用の拡張モジュール `WfdTool.dll` は、少し古い版だけで確認しています。** `WfdTool.dll` は WinFD に付属するものではなく、柳 直樹 氏が作ったシェアウェアです。作者の環境では WfdTool.dll の最新版が安定して動かないため、わざとこの版を使っています。ほかの版の WfdTool.dll では確認していません。
  - WfdTool.dll 1.22.9.10（1999-10-09 付け、SHA-256 `e70a394137bbf1ed40c9f6cf485e1e3d4a9e7e95cf38ef224dd463ff0479d295`）
  - WfdTlex.dll 1.22.10.9（SHA-256 `2981e3248544afccd449de64bcb98266316a422cad8b6918ad555bda05c10d87`）
  - ショートカット作成とプロパティの対応は、WfdTool.dll の関数を名前で扱うので、ほかの版でも動く見込みはあります。
- この改造は、WinFD の作者、非公式パッチの作者、WfdTool.dll の作者、7-zip32 の各作者のいずれとも関係がありません。この改造について、これらの方々に問い合わせないでください。
- 動作は保証しません。使う前に、元の `WinFD.exe` と大事なデータをバックアップしてください。コピー・移動・削除・展開の動作は、まずテスト用のファイルで確かめてください。
- WinFD はシェアウェアです。WinFD 付属の使用許諾契約書（`License.txt`）に従い、使用料を支払って使ってください。
- `WfdTool.dll` もシェアウェアです。作者の条件に従って使ってください。

## 既知の問題（元の WinFD の不具合）
次の問題は、**元の WinFD 1.05b Build 627 の不具合**です。

### ビュワーの検索で固まる（v9 で対策）
- **症状**: ビュワーを広く開いて検索すると、WinFD が応答しなくなります（CPU を 1 コア分使い続け、自然には戻りません）。パッチなしの β627、p5、p5 ＋ この改造（v8 まで）のどれでも起きました。
- **原因**: WinFD 本体が、確保したメモリより多く書き込む箇所が 2 つありました（起動時に読む拡張コマンドの名前と、ビュワーの検索で使う表）。はみ出した書き込みがメモリの管理情報を壊し、あとでメモリの処理が回り続けていました。
- **対策**: `version.dll` v9 が、この 2 か所で確保するメモリを大きくします（exe は書き換えません）。1 回目の検索で固まることはなくなりました。詳しくは [unicode-mod/README.md](unicode-mod/README.md) の「WinFD 本体のメモリの不具合の対策」を参照してください。

### 続けて検索すると落ちる（v17 で対策）
- **症状**: ビュワーを広く（200 桁より広く）開いて検索を続けると、WinFD が落ちることがありました。
- **原因**: 検索の処理が、1 行を 200 バイトの作業場所に写していて、広いビュワーではみ出していました。
- **対策**: `version.dll` v17 が、起動時にメモリの上で作業場所を広げます（exe は書き換えません）。

### 文字の選択中に落ちる（v17 で対策）
- **症状**: ビュワーでマウスで文字を選択しているときに、WinFD が落ちることがありました。
- **原因**: ウィンドウの幅を変えた直後などに、行のバッファの外を読むことがあります。
- **対策**: `version.dll` v17 が、バッファの外を指す位置を無視します。詳しくは [unicode-mod/README.md](unicode-mod/README.md) を参照してください。

## このリポジトリに含めていないもの
次のファイルは、それぞれの配布元から入手してください。

| ファイル | 入手先 |
| --- | --- |
| WinFD 1.05b Build 627（`wfd_b627.exe`） | https://www.starseed.ne.jp/winfd/beta/index.html |
| 非公式パッチ p5 | https://github.com/ghhin/winfd-patches |
| `WfdTool.dll`（柳 直樹 氏作の WinFD 用拡張モジュール。シェアウェア。ショートカット作成・プロパティなどで使う） | WinFD の公式サイトのリンク先からは、今はダウンロードできません。非公式のサイトから入手できます: <https://hccweb6.bai.ne.jp/booboo/download.html> |
| 7-ZIP32.DLL 9.22.00.02（`7z922002.zip`。7z 対応で使う） | https://www.madobe.net/archiver/lib/7-zip32.html |
| 7-zip32.dll 文字化け対策版 26.04.00.01（UTF-8 zip 対応で使う。なくても、目印のある UTF-8 の zip は読める） | https://frostmoon.sakura.ne.jp/7-zip32_ungarbled/ |

WinFD 本体と、改造した `WinFD.exe` は含めていません。`WinFD.exe` は、`7z-mod/Build-WinFD7z.ps1` で手元の p5 から作ります。

## ビルド済みの version.dll
Unicode ファイル名対応と UTF-8 zip 対応の `version.dll`（32bit）は、GitHub の Releases から入手できます。自分でビルドする必要はありません。

- 配布ファイル: `wfdu-v17.zip`（`version.dll`、`LICENSE`、`README.txt`）
- `version.dll`（v17）の SHA-256: `5afd0aa9727b19dd5031bc9b1c6a5f50d98f04b4307a89a1ef5c03c30e9aaac8`
- 今の `unicode-mod/src` を `unicode-mod/build.ps1` でビルドすると、同じ SHA-256 のファイルができます。
- v10 からの変更: 簡体字・絵文字などの後ろに空白が見える問題の修正（v11）、パスにそれらの文字があるとメディア再生ができない問題の修正（v12）、長い名前が `?` になる問題と、長い名前のフォルダが空白になり操作できない問題の修正（v13）、zip の中身が表示されない問題の修正（v14。v5 からの不具合）、名前だけを描く所で é や絵文字の後ろに空白が見える問題の修正（v15）、zip を展開するとフォルダが無視される問題の修正（v16。v5 からの不具合）、ビュワーで続けて検索したときと文字を選択しているときに落ちる不具合の対策（v17。元の WinFD の不具合）。
- 電子署名はしていません。入手したら、SHA-256 を確かめてから使ってください。
- 上の「無保証」のとおり、動作は保証しません。

## 使い方の概要
1. WinFD 1.05b Build 627 を入手し、非公式パッチ p5 を当てる。
2. 7z 対応: `7z-mod/Build-WinFD7z.ps1` で `WinFD.exe` を書き換え、`UNGCA32.DLL` を作る（[7z-mod/README.md](7z-mod/README.md)）。
3. Unicode ファイル名・UTF-8 zip 対応: Releases の `version.dll`（または自分でビルドしたもの）を、WinFD.exe と同じフォルダに置く。
4. UTF-8 zip をより広く読むには、文字化け対策版の 32bit `7-zip32.dll` も WinFD.exe と同じフォルダに置く。

元に戻すには、置いたファイルを消し、元の `WinFD.exe` に戻します。

## ビルドと試験
Python 3 が必要です。C コンパイラには、pip の `ziglang` パッケージ（zig cc）を使います。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\setup-env.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\unicode-mod\build.ps1 -Python C:\temp\wfdu-venv\Scripts\python.exe
powershell -NoProfile -ExecutionPolicy Bypass -File .\unicode-mod\run_tests.ps1 -WinFD <WinFDのフォルダ>
powershell -NoProfile -ExecutionPolicy Bypass -File .\utf8zip-mod\test\run_tests.ps1 -Python C:\temp\wfdu-venv\Scripts\python.exe -WinFD <WinFDのフォルダ> [-SevenZipDll <文字化け対策版の7-zip32.dll>]
```
- `unicode-mod\build\version.dll` ができます。
- 試験は、WinFD のフォルダから `WfdTool.dll`・`WfdTlex.dll`・`UNGCA32.DLL`・`LMZIP32.DLL` を写して、別の作業フォルダで行います。動作中の WinFD のファイルには触れません。
- `unicode-mod\run_tests.ps1` は、クリップボードを上書きして最後に空にします。また、プロパティの画面を一瞬開いて閉じます。

`testdata/` には、WinFD で手で試すためのファイル（7z、Unicode 名、UTF-8 の zip）があります。

## 謝辞
この改造は、次の方々のソフトウェアと成果の上に成り立っています。

- **Naoto.T 氏**: WinFD の作者（https://www.starseed.ne.jp/winfd/ ）
- **ghhin 氏**: WinFD β627 非公式累積修正パッチの作者。改造の土台にした p5 を公開している（https://github.com/ghhin/winfd-patches ）
- **柳 直樹 氏**: WinFD 用の拡張モジュール `WfdTool.dll`（シェアウェア）の作者。作者のサイト <http://homepage2.nifty.com/NYanagi/WfdTool.html> は、WinFD の公式サイトの[ダウンロードのページ](https://www.starseed.ne.jp/winfd/download.html)からリンクされているが、今は見られない。この改造は WfdTool.dll の関数を名前で扱うだけで、ファイルは含めていない
- **秋田 稔 氏**: 7-zip32.dll（統合アーカイバ仕様の 7-Zip ライブラリ）の作者。7z 対応では、7-zip32.dll 9.22.00.02 の関数名を書き換えて `UNGCA32.DLL` として使う
- **x@rgs（Y.R.Takanashi）氏**: 7-zip32.dll 文字化け対策版の作者（https://frostmoon.sakura.ne.jp/7-zip32_ungarbled/ 、https://github.com/ytakanashi/7-zip32_ungarbled ）
  - 文字化け対策版には、**市丸 剛 氏**（64bit 化）、**Yak! 氏**（UTF-8-MAC 対応パッチ）の成果も含まれている
- **Igor Pavlov 氏**: 7-Zip の作者
- **N.Yanagi 氏**: LMZIP32.DLL の作者（WinFD が zip に使う DLL。この改造では呼び出し方を調べただけで、ファイルは含めていない）

7-zip32.dll と文字化け対策版は、GNU LGPL で配布されています。`UNGCA32.DLL` や `7-zip32.dll` を他人に配る場合は、LGPL に従って、ライセンス文とソースの入手先を添えてください。

## ライセンス
このリポジトリのソース・スクリプト・文書・試験用ファイルは、[MIT License](LICENSE) で公開します。

MIT License が及ぶのは、このリポジトリに含まれるファイルだけです。WinFD 本体、非公式パッチ、WfdTool.dll、7-zip32.dll（LGPL）、LMZIP32.DLL などは、それぞれの作者の条件に従います。
