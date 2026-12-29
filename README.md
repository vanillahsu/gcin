# gcin-patchkit 使用手冊

gcin-patchkit 是 Edward Liu 的 gcin 2.9.4 的 fork，不是原作者發行的版本（原作者的討論區在
<http://hyperrate.com/dir.php?eid=67>），問題請回報到這個專案。專案改了名字，但程式、函式庫、
input method module 與設定目錄 `~/.gcin` 都還叫 gcin，可以直接取代原本的 gcin。

gcin 是 X Window 上的中文輸入法伺服器，支援注音、詞音、倉頡、行列、大易、嘸蝦米等 `.gtab`
表格輸入法，也可以載入新酷音、小麥注音、好打注音、日文 Anthy 等模組。應用程式可以透過
GTK 2/3/4、Qt 5/6 的 input method module 或 XIM 連到 gcin。

相對於 gcin 2.9.4，gcin-patchkit 另外加上：

- GTK 4 與 Qt 6 的 input method module，並修正 Wayland、HiDPI 與密碼欄位的問題。
- 原生 Wayland `input-method-v2` 橋接程式 `gcin-wayland`（支援 wlroots compositor、長按連發、HiDPI 縮放、設定熱重載與垂直選字窗）。
- 新酷音（libchewing）、小麥注音（McBopomofo）與好打注音（Guanyinma）模組；這些模組和日文 Anthy 都有自己的設定視窗。
- 改用 CMake 建置，拿掉原本的 `./configure`，以及 Qt 3、Qt 4 與 Windows 的建置；程式碼裡的 Windows 分支也一併刪除。
- 一套在 Xvfb 裡實際打字的測試，見 [tests/README.md](tests/README.md)。
- 許多記憶體安全、卡住與當掉問題的修正。

本文使用 UTF-8 編碼。

## 1. 安裝

### 1.1. FreeBSD

```sh
# pkg install zh-gcin
```

應用程式要透過各自工具包的 immodule 使用 gcin，請再裝 `zh-gcin-gtk2`、`zh-gcin-gtk3`、
`zh-gcin-gtk4`、`zh-gcin-qt5` 或 `zh-gcin-qt6`。其他輸入法另外包成 `zh-gcin-anthy`（日文）、
`zh-gcin-chewing`（新酷音）、`zh-gcin-guanyinma`（好打注音）和 `zh-gcin-mcbopomofo`（小麥注音）。

### 1.2. Debian / Ubuntu

```sh
# apt install gcin
```

各發行版內附的是上游的 gcin，不含本文提到的新模組與修正。

### 1.3. 從原始碼編譯

需要 CMake 3.20 以上、pkg-config、GTK+ 3、libX11 與 libXtst 的開發套件。
GTK+ 2、GTK 4、Qt 5、Qt 6、Anthy、libchewing 與 App Indicator 有裝就會用。

```sh
$ cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr/local
$ cmake --build build -j
# cmake --install build
```

打包時可以用 `DESTDIR=/tmp/stage cmake --install build` 裝到暫存目錄。每個可選的模組各是一個
component，只想包其中一個時可以只裝它，例如 `cmake --install build --component gtk4-im`。
component 有 `anthy`、`chewing`、`mcbopomofo`、`guanyinma`、`gtk2-im`、`gtk3-im`、`gtk4-im`、
`qt5-im`、`qt6-im`、`wayland`，其餘的檔案都在 `Unspecified`。

常用的選項（`-D選項=ON/OFF`）：

| 選項 | 預設 | 說明 |
|---|---|---|
| `GCIN_USE_XIM` | ON | 支援 XIM |
| `GCIN_USE_TRAY` | ON | 系統列圖示 |
| `GCIN_USE_INDICATOR` | ON | 有 App Indicator 時用它當系統列 |
| `GCIN_USE_GCB` | ON | gcb 剪貼區管理 |
| `GCIN_USE_I18N` | OFF | 翻譯的訊息 |
| `GCIN_USE_ANTHY` | ON | 日文 Anthy，優先使用 anthy-unicode |
| `GCIN_USE_CHEWING` | ON | 新酷音，需要 libchewing |
| `GCIN_USE_MCBOPOMOFO` | OFF | 小麥注音，見下文 |
| `GCIN_USE_GUANYINMA` | OFF | 好打注音，見下文 |
| `GCIN_USE_GTK2_IM` / `GTK3_IM` / `GTK4_IM` | ON | GTK 的 input method module |
| `GCIN_USE_QT5` / `GCIN_USE_QT6` | ON | Qt 的 input method module |
| `GCIN_USE_WAYLAND` | OFF | 原生 Wayland `input-method-v2` 橋接程式 `gcin-wayland`（實驗性） |
| `GCIN_DOC_VERSION_DIR` | ON | 文件放在 `doc/gcin-<版本>`，OFF 則放在 `doc/gcin` |
| `GCIN_HARDENING` | ON | stack protector、FORTIFY_SOURCE、RELRO 與 PIE |
| `GCIN_DEBUG` | OFF | 除錯訊息，嚴重錯誤時 abort |

GTK 只從自己的目錄載入 input method module。安裝路徑不是 `/usr` 時，打包者通常要用
`GCIN_GTK2_IM_DIR`、`GCIN_GTK3_IM_DIR`、`GCIN_GTK4_IM_DIR` 指定 GTK 的目錄。

小麥注音與好打注音需要另外的原始碼，所以預設不編：

```sh
# 小麥注音：需要 fcitx5-mcbopomofo 的原始碼，以及 ICU、json-c、fmt
$ cmake -S . -B build -DGCIN_USE_MCBOPOMOFO=ON -DGCIN_MCBOPOMOFO_SOURCE=/path/to/fcitx5-mcbopomofo

# 好打注音：需要 KeyKey 的原始碼、Rust 1.85 以上的 cargo，以及 SQLite、json-c
# （Debian 12 內附的 cargo 是 1.65，太舊）
$ cmake -S . -B build -DGCIN_USE_GUANYINMA=ON -DGCIN_GUANYINMA_SOURCE=/path/to/KeyKey
```

`GCIN_CARGO_ARGS` 可以傳給 cargo 更多參數，例如 `--offline`。

原生 Wayland 橋接程式 `gcin-wayland`（需要 `wayland-client`、`xkbcommon`、`pangocairo` 與 `wayland-scanner`，protocol XML 已內附於 `wayland/protocols/`）：

```sh
$ cmake -S . -B build -DGCIN_USE_WAYLAND=ON
```

### 1.4. 自己打包

- **Debian：** 把 `debian-pkg` 複製成 `debian`，再執行 `dpkg-buildpackage -b -us -uc`；也可以直接用 Docker 腳本一鍵打包（`-e` 會一併建置 `gcin-mcbopomofo` 與 `gcin-guanyinma`）：
  ```sh
  $ ./scripts/build-deb.sh -b debian:12 -p linux/arm64 -e -o dist/bookworm-arm64
  ```
- **RPM：** 用 `git archive --prefix=gcin-2.9.4/ -o gcin-2.9.4.tar.gz HEAD` 做出原始碼壓縮檔，放到
  `~/rpmbuild/SOURCES`，再執行 `rpmbuild -bb gcin.spec`。

## 2. 讓應用程式使用 gcin

在登入時執行的 script（例如 `~/.xprofile`、`~/.xinitrc`）設定：

```sh
export GTK_IM_MODULE=gcin
export QT_IM_MODULE=gcin
export XMODIFIERS=@im=gcin
gcin &
```

- **GTK**：裝好 module 後要更新 GTK 的 module 清單。多數套件會自動處理，自己編譯的話：
  ```sh
  # gtk-query-immodules-2.0 --update-cache
  # gtk-query-immodules-3.0 --update-cache
  # gio-querymodules /usr/lib/gtk-4.0/4.0.0/immodules   # 依實際路徑
  ```
- **Qt 5 / Qt 6**：module 是 `platforminputcontexts` 的 plugin，`QT_IM_MODULE=gcin` 就會使用。
- **原生 Wayland（`gcin-wayland`）**：在支援 `zwp_input_method_v2` 與 `zwp_virtual_keyboard_v1` 的 compositor（如 Sway、Hyprland、labwc、cage 等 wlroots 系列）下，可於啟動 `gcin` 後再執行 `gcin-wayland &`，讓純 `text-input-v3` 程式也能輸入並使用原生候選字視窗；Weston（使用 v1）與 GNOME Mutter 目前不支援此協議，仍需透過 `GTK_IM_MODULE=gcin` / `QT_IM_MODULE=gcin`。
  - 若出現 `another input method is already active`，代表已有其他程式佔住 `zwp_input_method_v2`（常見為 `fcitx5`、`ibus` 或虛擬鍵盤如 Raspberry Pi OS Bookworm 預設自動啟動的 `squeekboard`）；請先停止該程式（例如 `pkill -x squeekboard`），或於系統設定停用螢幕虛擬鍵盤後再啟動 `gcin-wayland`。
  - 候選窗會自動從 `~/.gcin/config/` 讀取字型家族（`gcin-font-name`）、字型大小、配色與垂直選字窗設定（`gtab-vertical-select`），並支援檔案變更時熱重載；另外支援滑鼠點擊選字、滾輪與點擊 `▲`/`▼` 箭頭翻頁、以及 `wp_fractional_scale_v1` + `wp_viewporter` 非整數縮放。
  - 常用參數：`--help`、`--version`、`--debug`；亦附 systemd user unit 範本 `gcin-wayland.service`（安裝於 `<datadir>/gcin/`）。
- **Raspberry Pi OS Bookworm / `labwc`（含 reTerminal）設定範例**：
  1. 在 **Preferences → Raspberry Pi Configuration → Display → On-screen keyboard** 關掉 `squeekboard`。
  2. 在 `~/.config/labwc/environment` 寫入（原生 Wayland 程式走 `gcin-wayland`，XWayland 程式走 XIM）：
     ```sh
     GTK_IM_MODULE=wayland
     QT_IM_MODULE=wayland
     XMODIFIERS=@im=gcin
     ```
  3. 在 `~/.config/labwc/autostart` 寫入：
     ```sh
     gcin &
     (sleep 1; gcin-wayland) &
     ```
  4. 若需要好打注音或小麥注音，請另外安裝 `gcin-guanyinma` / `gcin-mcbopomofo` 套件。
- **其他程式**：透過 XIM 連到 gcin，XIM 的名稱來自 `XMODIFIERS`。

應用程式透過 GTK/Qt module 連線時，若發現 gcin 沒有在執行，會自動啟動它。
設定 `GCIN_IM_CLIENT_NO_AUTO_EXEC` 可以關掉這個行為。

## 3. 使用 gcin

### 3.1. 介面簡介

按 Ctrl-Space 叫出 gcin 視窗。在視窗上輸入法名稱的按鈕按滑鼠右鍵，會打開設定程式
gcin-tools；按左鍵會打開符號輸入視窗。

### Emoji 輸入法

在輸入法選單切換到 **Emoji**（`emoji.gtab`，共用切換鍵 `/`），即可在 X11 或 `gcin-wayland` 下直接輸入英文 shortcode 選取 emoji 上字（例如 `smile` → 😀、`heart` → ❤️、`thumbsup` → 👍、`tw` → 🇹🇼、`rocket` → 🚀）。
Debian / Raspberry Pi OS 請確認已安裝 `fonts-noto-color-emoji` 以顯示彩色圖示。

### 3.2. 詞音輸入法

- *一* 與 *不* 的同音字詞很多，輸入時以口語發音為主。例如 *不會* 的 *不* 要打第 2 聲。
- 在詞音中按向上鍵可以查近音字，例如 ㄥ/ㄣ、ㄓ/ㄗ。
- 打完一個詞前兩個字的注音，會跳出選詞的視窗，可以按 Shift + 數字選詞，不理它也可以，
  打下一個字時視窗會自動關掉。這個功能可以在 gcin-tools 裡關掉。
- 加入新詞：把游標移到要存的詞句開頭，按 Shift-Enter，會把游標位置到編輯區結尾的內容存成詞，
  游標也會跳到結尾，方便繼續輸入。
- 只要字在注音表裡，標點與特殊符號也可以存成詞，也支援半形字。
- Ctrl-U 清除整個編輯區。
- 加錯詞時，在 gcin-tools 用「詞庫編輯」修改或刪除，剛加的詞在檔案最後。輕聲是 `1`。
  請用 UTF-8 存檔。
- 可以在注音表中自己加入或刪除符號或字：
  ```sh
  $ cd ~/.gcin
  $ phod2a pho.tab > pho.tab.src     # 轉成文字檔
  $ $EDITOR pho.tab.src
  $ phoa2d pho.tab.src               # 轉回 gcin 的 pho.tab
  ```

### 3.3. 詞音標點符號輸入

取發音的第一個注音符號，加上輕聲（˙）或 1/2/3/4 聲。要輸入注音符號本身，就按向下鍵或空白鍵選。

| 按鍵 | 輸出 | 說明 |
|---|---|---|
| ㄐ | 。 | 句點 |
| ㄉ | ， | 逗號 |
| ㄇ | ： | 冒號 |
| ㄨ˙ | ？ | 問號 |
| ㄈ | ； | 分號 |
| ㄊ | ！ | 驚嘆號 |
| ㄊ | 他、她 | |
| ㄊ˙ | 他、她 | 不想和！混在一起時用這個 |
| ㄋ | 你、妳 | |
| ㄉˋ | 、 | 頓號 |
| ㄉˊ | ‧ | 點 |
| ㄑ˙ | ＄ | 錢 |
| ㄒ˙ | ＊ | 星 |
| `[` `]` | 「」『』 | 直接按中括號，最容易使用 |
| ㄌ˙ | 了 | |
| ㄌˊ | – | 連接號 |
| ㄌ | …、了 | 省「略」號 |
| ㄇˇ ㄇˋ | 《 》 | 書「名」號 |
| ㄆˋ | — | 破折號 |
| ㄒ | ℃ | 攝氏 |
| ㄒˊ | ㏄ | 毫升 |
| ㄉ˙ | 的 | |
| ㄍ | 個 | |
| ㄍ˙ | ♂ | 公 |
| ㄇ˙ | ♀、嗎、麼 | 母 |

- 也可以用酷音的 Shift + `,./;'` 輸入標點。滑鼠停在符號視窗的按鈕上約一秒，會顯示對應的注音按鍵。
- 使用許氏鍵盤時有些符號不能用，例如「。」，這是許氏鍵盤先天的限制。
- 在詞音中按 `[` `]` 再用空白鍵，可以選各種括號、引號與書名號的組合。
- 可以用注音輸入半形或全形的數字（0..9 與 `-`），也可以加入含數字的詞，例如「7月」「5點」，
  或者把「周潔輪：0935-123456」存成詞，之後打姓名再用 Shift 選。
- 類似微軟新注音的前導字元：在詞音的中文狀態按一下 `` ` ``，再按任何可以輸入字元的鍵，
  就可以輸入各種符號。

### 3.4. 自訂符號表

- 符號輸入視窗的內容在 `~/.gcin/symbol-table`。gcin 發現檔案改了，會自動重新載入。
- Alt-Shift-按鍵送出的字串在 `~/.gcin/phrase.table`。
- Ctrl-按鍵送出的字串在 `~/.gcin/phrase-ctrl.table`。

### 3.5. gtab 表格輸入法

輸入法清單在 `gtab.list`。gcin 先找 `~/.gcin/gtab.list`，再找系統的 `share/gcin/table/gtab.list`；
`~/.gcin` 裡的 `.gtab` 檔也會優先使用。每一行的格式是：

```
輸入法名稱 按鍵 檔案 圖示
```

按 Ctrl-Alt-按鍵 就會切換到該輸入法。名稱前面有 `!` 的輸入法預設不啟用，可以在 gcin-tools 的
「內定輸入法 & 開啟/關閉」打開。

#### 3.5.1. 行列輸入法

gcin 內附葉光哲先生根據廖明德先生提供的對照檔整理的行列表格，支援 CJK 七萬餘字，
包含 Unicode 前 20902 字、一些特殊符號與 Extension A、B，在清單中叫「行列大字集」（`ar30-big.gtab`）。

#### 3.5.2. 倉頡、行列可以輸入詞嗎？

可以。倉頡與行列直接打 `linux` 就會出現 linux，其他輸入法可以自己把詞加在 `.cin` 的最後，再用
`gcin2tab` 重新產生 `.gtab`：

```
tw 台灣
down 下載
talk 聊天
net 上網
```

新加的按鍵最好不要和原有的重複；就算和單字重複也可以，按空白鍵後就能選字或詞。

#### 3.5.3. 嘸蝦米

`noseeing.gtab` 僅供測試，長期使用請購買合法授權。按 Ctrl-Alt-9 使用，也可以在 gcin-tools
設成內定輸入法。

#### 3.5.4. 拼音一定要打音調嗎？

gtab 的拼音輸入法要打音調。打完拼音後按 1/2/3/4/5 或空白鍵會進入選字，其中 1 和空白鍵只顯示第一聲的字。
詞音也可以設定成拼音輸入。

### 3.6. 模組輸入法

| 輸入法 | 按鍵 | 說明 |
|---|---|---|
| 新酷音 | Ctrl-Alt-`[` | libchewing |
| 小麥注音 | Ctrl-Alt-`;` | McBopomofo |
| 好打注音 | Ctrl-Alt-`'` | Guanyinma，有智慧選字與逐字選字兩種方式 |
| 日本 anthy | Ctrl-Alt-`=` | 日文 |
| 內碼 | Ctrl-Alt-`0` | Big5 或 Unicode 內碼 |

這些輸入法預設不啟用，要在 gcin-tools 的「內定輸入法 & 開啟/關閉」打開。啟用後，gcin-tools 會多出
「新酷音設定」「小麥注音設定」「好打注音設定」「日本anthy設定」等按鈕。

- 小麥注音的設定存在 `~/.gcin/config/mcbopomofo.json`，好打注音的設定存在 `~/.gcin/config/guanyinma.json`，
  Anthy 的設定存在 `~/.gcin/config/anthy.conf`。按「確定」後，gcin 會在沒有正在組字時自動套用，不用重新啟動。
- 好打注音的「清除學習資料」會刪掉它記住的詞和選字，這無法復原。
- 小麥注音與好打注音的候選字會以反白標出目前選到的字。

#### 3.6.1. 日文 Anthy

- 切換到「日本anthy」，開始打羅馬拼音。
- Enter 送出編輯區的內容。
- 空白鍵轉換「假名←→漢字」「平假名←→片假名」「假名←→符號」，再按一次空白鍵可以選其他的轉換結果。
- F7 切換片假名，F8 切換半形片假名，再按一次回到預設。
- 選字鍵和中英切換鍵沿用詞音的設定。
- Shift-Left/Right 調整詞的範圍。
- Shift 可以切換日文與英文。
- 「日本anthy設定」可以選 `,` `.` 打出「、。」「，．」或「，。」，以及羅馬拼音預設顯示成平假名或片假名。
- 自訂詞用字典工具 kasumi 管理：F11 是管理模式，F12 是加詞模式，設定視窗的「編輯字典」也會打開它。
  使用 anthy-unicode 時要裝 kasumi-unicode，它的執行檔一樣叫 `kasumi`。
- 也可以直接編輯使用者字典：原版 anthy 在 `~/.anthy/private_words_default`，anthy-unicode 在
  `~/.config/anthy/` 底下，例如加入「としば #T35*500 東芝」。

### 3.7. 按鍵功能一覽表

部分按鍵在某些視窗管理員或應用程式中可能無法作用。

| 按鍵 | 功能 |
|---|---|
| `*` | gtab 拆碼中代表任意數量的字元；非 gtab 輸入法中輸出 * 或 ＊ |
| `?` | gtab 拆碼中代表任意一個字元；輸出 ? 或 ？ |
| `` ` `` | gtab 輸入法中開啟同音字選擇視窗 |
| `<` | 注音輸入法顯示上一頁重複字 |
| `'` | 詞音中輸出全形、符號 |
| `h` / `l` | 詞音 vi 編輯模式中游標左移、右移一個字元 |
| `x` | 詞音 vi 編輯模式中刪除一個字元 |
| `q` / `Q` | 詞音使用許氏鍵盤時選同音字（和向下鍵一樣） |
| Alt+Shift+按鍵 | 輸出 `phrase.table` 定義的字串 |
| Alt+Space | 可設定為輸入法開關 |
| BackSpace | 清除一個拆碼；清除編輯區的一個字元 |
| CapsLock | 詞音、日本 anthy 切換中英文 |
| Ctrl+Alt+Space | 在輸入視窗畫紅色的 X，協助除錯 |
| Ctrl+Alt+`,` | 符號視窗開關 |
| Ctrl+Alt+`0` | 內碼輸入法 |
| Ctrl+Alt+`3` | 注音輸入法 |
| Ctrl+Alt+`6` | 詞音輸入法 |
| Ctrl+Alt+`=` | 日本 anthy |
| Ctrl+Alt+`[` `;` `'` | 新酷音、小麥注音、好打注音 |
| Ctrl+Alt+其他按鍵 | 切換到 `gtab.list` 指定的 gtab 輸入法，例如 1 倉頡、7 大易、8 行列、9 嘸蝦米 |
| Ctrl+Alt+`g` / `r` | 輸出前一次的字串 |
| Ctrl+Shift | 循環切換輸入法 |
| Ctrl+Shift+`;` | 非 XIM 模式輸出全形冒號 |
| Ctrl+Space | 輸入法開關 |
| Ctrl+`e` | 詞音切換 vi 編輯模式 |
| Ctrl+`u` | 清除詞音編輯區 |
| Ctrl+按鍵 | 輸出 `phrase-ctrl.table` 定義的字串 |
| Delete | 刪除編輯區游標所在的字；刪除內碼輸入法的一個拆碼 |
| Down | 詞音中選同音字 |
| End / Home | 關閉選擇視窗，移到編輯區末端／最前端 |
| Enter | 送出編輯區內容 |
| Escape | 清除所有拆碼；關閉 gtab 同音字選擇視窗 |
| F11 / F12 | 日本 anthy 中呼叫 kasumi 管理模式／加詞模式（先圈選要加的詞再按 F12） |
| Left / Right | 關閉選擇視窗，在編輯區左移／右移一個字元 |
| PageDown / 數字盤 `+` | gtab、日本 anthy 顯示下一頁重複字（在末頁則回到第一頁） |
| PageUp / 數字盤 `-` | gtab、日本 anthy 顯示上一頁重複字（到第一頁為止） |
| Shift | 可設定為詞音、日本 anthy 切換中英文 |
| Shift+Enter | 詞音新增詞（從游標位置到編輯區末端） |
| Shift+Space | 全形開關；可設定為輸入法開關 |
| Shift+按鍵 | 可設定在 gtab 中取代 Alt+Shift+按鍵 |
| Shift+數字 | 詞音中選候選詞 |
| Shift+標點 | 詞音中輸出全形標點 |
| Space | 拆碼完成顯示候選字；翻頁；送出第一個候選字；輸出半形或全形空白；注音與詞音中的一聲 |
| Tab | 詞音中代替 Enter 送出；可設定為詞音切換中英文 |
| Up | 詞音中選近音字 |
| Windows+Space | 可設定為輸入法開關 |
| 滑鼠左鍵 | 符號視窗開關；系統列的繁體轉簡體開關 |
| 滑鼠中鍵 | 選擇輸入法 |
| 滑鼠右鍵 | 執行 gcin-tools；系統列顯示選單 |
| 滑鼠滾輪 | 在符號視窗內循環切換上一組／下一組符號表 |

## 4. 常見問題

### 4.1. 為什麼 gcin 的輸入視窗有時候不跟著游標？

GTK 程式要設定 `GTK_IM_MODULE=gcin`，Qt 程式要設定 `QT_IM_MODULE=gcin`。走 XIM 的程式要用
over-the-spot 才會跟著游標。

### 4.2. 怎麼確定程式用的是 gcin 自己的 GTK/Qt module？

- 在 GTK 程式的編輯區按滑鼠右鍵，選單中的輸入法若是 *gcin Input Method* 就對了。
- 執行程式前設定 `export GCIN_CONNECT_MSG_ON=1`，連上 gcin 時終端機會顯示
  `connected to unix socket addr ...`，用 TCP 時則是 `gcin client connected to server ...`。

### 4.3. 用 GTK/Qt module 比 XIM 好在哪裡？

- gcin 結束或重新啟動時，程式比較不會跟著當掉或卡住。
- 程式的 locale 不是 UTF-8 也可以輸入所有的 UTF-8 字。
- 有 key release event，詞音可以用 Shift 切換中英文。
- input focus 的處理比 XIM 好。
- 程式直接和 gcin 傳資料，不經過 X server，延遲較小。
- gcin 沒有在執行時，會自動啟動它。

只需要執行一個 gcin，就能同時服務 GTK、Qt 與 XIM 的程式。

### 4.4. 可以啟動多個 gcin 嗎？

可以。XIM 的名稱取自 `XMODIFIERS=@im=XXXX` 的 `XXXX`，例如：

```sh
export XMODIFIERS=@im=gcin_test
```

應用程式用同樣的設定就會連到那一個 gcin。

### 4.5. 可以在遠端使用 gcin 嗎？

可以。在 gcin-tools →「內定輸入法 & 開啟/關閉」勾選「遠端 client 程式支援」，預設使用 port 9999，
被佔用時會往下找 10000、10001……，client 會從 `XMODIFIERS` 找到對應的 port。有防火牆的話要打開這些 port。

gcin 在 NAT 或防火牆裡面、透過 ssh X11 forwarding 使用時，有兩種做法：

- 改用 XIM：
  ```sh
  $ export GTK_IM_MODULE=xim
  $ export QT_IM_MODULE=xim
  ```
- 在遠端另外執行一個 gcin，變成本機的連線：
  ```sh
  $ export XMODIFIERS=@im=gcin2
  $ gcin &
  ```

傳輸只有很簡單的編碼，搭配 ssh X11 forwarding 才安全。XIM 的已知缺點是 XIM server 結束時，
有些程式會跟著結束或卡住，而且沒有 key release event，詞音無法用 Shift 切換中英文。

### 4.6. 用 su 或 sudo 之後無法使用 gcin？

在 gcin-tools →「內定輸入法 & 開啟/關閉」打開「遠端 client 程式支援」，再重新登入試試看。

### 4.7. 使用者資料毀損，要怎麼還原成原來的設定？

```sh
$ rm -rf ~/.gcin
```

自己的詞庫也會一起不見。要搬到別台機器，複製這個目錄就可以。

### 4.8. 內定輸入法存在哪裡？

`~/.gcin/config/default-input-method`。

### 4.9. 怎麼用 xxx.cin 新增輸入法？

1. `.cin` 若還是 Big5 編碼，先轉成 UTF-8：
   ```sh
   $ mv file.cin file.cin.big5
   $ iconv -f big5 -t utf-8 file.cin.big5 > file.cin
   ```
2. 轉成 `.gtab`：
   ```sh
   $ gcin2tab file.cin
   $ cp file.gtab ~/.gcin/
   ```
3. 編輯 `~/.gcin/gtab.list`（可以從系統的 `gtab.list` 複製一份），依格式加入一行，例如：
   ```
   行列 8 ar30.gtab ar30.png
   ```
4. 用 Ctrl-Alt-按鍵 切換。注音與詞音固定在 3 和 6，不能更改。

gcin 的 `.cin` 格式和 xcin 有些不同，不支援第三欄位。

### 4.10. `.cin` 的 `%space_style` 與 `%keep_key_case` 是什麼？

`%space_style` 決定空白鍵的行為。gcin-tools 中設成「由 .gtab 指定」時，切換輸入法也會自動切換：

```
1:      嘸蝦米、大易
2:      倉頡等
4:      行列輸入法
```

`%keep_key_case` 用在需要分大小寫的輸入法，例如舊版的日文表格：

```
%selkey 1234567890
%space_style 4
%keep_key_case
%keyname begin
```

### 4.11. 終端機裡無法用 Ctrl-Alt-按鍵 切換輸入法？

用 Ctrl-Shift 循環切換。例如只想在注音與行列之間切換，就在 gcin-tools →「內定輸入法 & 開啟/關閉」
只勾選這兩個。

### 4.12. 有些程式按 Enter 送不出詞音的編輯區？

有些程式會把 Enter 吃掉，不交給 gcin。可以改用 Tab，或在中文狀態用 Shift-Space。

### 4.13. 倉頡、行列的重複字鈴聲太大聲？

gcin 用 X 的 `XBell()`。`xset b 30 1000 100` 可以調整，但會影響整個系統。只想調 gcin 的話，
寫一個 -100 到 100 之間的值到 `~/.gcin/config/gcin-bell-volume`（預設 -97）：

```sh
$ echo 50 > ~/.gcin/config/gcin-bell-volume
```

### 4.14. 可以用一種輸入法查另一種輸入法的拆碼嗎？

可以。按 Ctrl-Alt-3 用注音打字選字，就會顯示 gcin-tools →「內定輸入法 & 開啟/關閉」→「第一次內定」
那個輸入法的所有拆碼；沒有指定時則用最近一次用過的 gtab 輸入法。所以也可以用 gtab 的拼音輸入法查倉頡。

- 忘了某部分怎麼拆，可以用 `*` 或 `?` 萬用字元。
- 在 gtab 中按 `` ` `` 會出現注音視窗，可以用注音查同音字。
- 大量查讀音可以用 gcin-tools 的「剪貼區 注音查詢」：選取一段文字後打開它，就會標上注音。

### 4.15. 倉頡按第二鍵後跑出一些字，選字視窗的數字還會跳？

這是引導初學者的功能。例如按「日日」後：

```
   1昌 2昍   5曝 6暻 7暘   0暍
```

「5曝」表示「曝」的下一碼在 5 那一行（TGB 廿土月）。不喜歡可以在 gcin-tools →「倉頡/行列…」→
「顯示部份符合的字」關掉。嘸蝦米的號碼要加一。

### 4.16. gtab 輸入法要怎麼加新詞？

用詞音加。在中文狀態把游標移到詞句開頭，按 Shift-Enter。

### 4.17. 想把自己的詞庫貢獻出來？

```sh
$ cd ~/.gcin
$ tsd2a32 -nousecount tsin32 > mine.src
$ diff mine.src /path/to/gcin/data/tsin.src > diff.txt
```

`-nousecount` 不輸出使用頻率，比較時比較乾淨。請先拿掉現代用不到的詞，它們只會增加詞音選錯的機率。

### 4.18. 想換掉 gcin 的圖示？

替換 `share/icons/gcin` 裡的檔案。

### 4.19. 桌面多出三個方格是什麼？

那是 gcb，管理剪貼區的小工具。X Window 會自動複製選取的內容，不小心再選取時就會被蓋掉，gcb 可以保留之前的內容：

- 在方格上按右鍵設定，每 5 秒從剪貼區更新。
- 按左鍵把方格的內容放回剪貼區。
- 按中鍵選擇之前的剪貼區內容。

不想用可以在 gcin-tools 裡關掉。

### 4.20. Ctrl-Space 叫不出 gcin？

1. `pgrep gcin` 看 gcin 有沒有在執行。沒有的話，在終端機直接執行 `gcin` 看錯誤訊息。
   若最後一行是 `IMOpenIM failed. Maybe another XIM server is running.`，代表還有別的 XIM server
   在執行，把它結束，並修改登入的 script。
2. 檢查 gcin 和應用程式的 `XMODIFIERS` 是否一致。環境變數可以設定的地方太多，直接看
   `/proc/<pid>/environ`（FreeBSD 用 `procstat -e <pid>`）最準。
3. GTK 程式：確認 `gtk-query-immodules-3.0`（或 2.0）的輸出裡有 `im-gcin.so`，並設定
   `GTK_IM_MODULE=gcin`。設成 `xim` 也能用，但輸入視窗不會跟著游標。
4. Qt 程式：確認設定了 `QT_IM_MODULE=gcin`，而且 Qt 的 `platforminputcontexts` 目錄裡有 gcin 的 plugin。

### 4.21. gcin 當掉了，要怎麼幫忙除錯？

用除錯資訊編譯，在 gdb 裡執行，當掉後下 `bt`，把輸出貼出來：

```sh
$ cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DGCIN_DEBUG=ON -DCMAKE_INSTALL_PREFIX=$HOME/gcin-debug
$ cmake --build build -j && cmake --install build
$ pkill gcin
$ gdb $HOME/gcin-debug/bin/gcin
(gdb) r
...在應用程式中打字，直到 gcin 當掉...
(gdb) bt
```

## 5. 注意事項

- 結束 XIM server 再重新啟動，可能讓 X 底下的程式運作不正常，最好登出再登入。
- `.gtab` 的格式在 0.9.8 改過。不是 gcin 內附的 `.gtab`，要用 `gcin2tab` 重新產生。
- su 成其他使用者時，「遠端 client 程式支援」必須打開，否則無法輸入中文。

## 6. 測試

```sh
$ tests/docker-run.sh
$ tests/wayland-sway-test.sh   # 原生 Wayland (headless Sway) 端到端測試
```

會在 Debian 13 容器裡建置 gcin，在 Xvfb 中實際打字測試。細節見 [tests/README.md](tests/README.md)。

## 7. 授權

gcin 以 GNU LGPL 2.1 釋出，見 [COPYING](COPYING) 與 [LICENSE](LICENSE)。原作者與各檔案原有的
著作權聲明都保留在原處；gcin-patchkit 對 gcin 2.9.4 做的修改都記錄在 git 歷史裡。

行列表格依行列科技的公開授權或 GPL 2 以後版本散布；`data/jyutping.cin` 的粵拼詞庫版權屬香港
語言學學會，檔頭的致謝聲明必須保留。小麥注音與好打注音模組
來自各自的專案，授權以原專案為準；好打注音的授權檔會安裝到文件目錄的 `guanyinma/` 底下。

原始碼：<https://github.com/vanillahsu/gcin>
