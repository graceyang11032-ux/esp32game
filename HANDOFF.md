# ESP32 遊戲機交接紀錄

## 專案概況

- 專案目錄為 `C:\Users\user\Desktop\esp32game`。
- 硬體是 ESP32 NodeMCU-32S、MSP4031／ST7796S TFT、搖桿、三個按鈕及無源蜂鳴器。OLED 的 I²C 腳位已預留。
- 主要程式為 `GameConsole/GameConsole.ino`，開機選單提供俄羅斯方塊、瑪利歐平台遊戲和撲克牌吹牛。
- 詳細接線、安裝、操作與燒錄方式請參考 [README.md](README.md)。

## 目前版本

截至 2026-12-19，整合版包含下列使用者要求的功能。

- 俄羅斯方塊的 B 鍵直降，落地後有短暫時間可以左右調整。A 鍵暫停，C 或搖桿 SW 旋轉。
- 瑪利歐有大小狀態、蘑菇、水管獎勵房、寶箱、敵人及關底大魔王。魔王需要從上方踩三次，再往右到出口。
- 藍色螺旋槳蘑菇可讓角色在空中再按 C 往上飛一次，按住 C 可減緩下降，落地後恢復飛行次數。特定問號磚固定提供，其餘問號磚有機率提供。
- 水管僅在靠近並按下搖桿 SW 時進出。等待或搖桿向下不會自動進入。
- 吹牛使用繁體中文，B 可直接出目前選中的一張，A 或搖桿 SW 可標記多張。

## 接線與控制

完整接線表與電源注意事項見 [README 接線章節](README.md#接線)，接線圖是 `esp32game_wiring_msp4031_v1.svg` 和 `esp32game_breadboard_msp4031_v1.svg`，另有 PNG 版本。

| 功能 | GPIO |
| --- | --- |
| TFT CS / RST / DC | 14 / 22 / 21 |
| TFT MOSI / SCK / MISO | 23 / 18 / 19，MISO 選用 |
| 搖桿 VRx / VRy / SW | 34 / 35 / 25 |
| 按鈕 A / B / C | 26 / 27 / 33 |
| 蜂鳴器 | 13 |
| 預留 OLED SDA / SCL | 32 / 17 |

## 主要檔案

- `GameConsole/GameConsole.ino` 是整合選單，三個 `*Module.h` 是遊戲模組。
- `PixelPlatformer/PixelPlatformer.ino` 是平台遊戲的獨立草圖，`GameConsole/MarioModule.h` 是同步後的整合版。修改平台遊戲時應同步兩份並測試。
- `TetrisGame/TetrisGame.ino`、`BluffPoker/BluffPoker.ino` 與 `DisplayTest/DisplayTest.ino` 是獨立草圖或測試程式。
- `MarioSprite.h` 是角色素材，`GameConsole/ChineseGlyphs.h` 是吹牛繁中字型資料。修改相關中文後，可使用 `tools/generate-bluff-font.ps1` 更新字型。
- `flash.bat` 用來編譯並燒錄整合版，`flash-platformer.bat` 燒錄獨立平台遊戲。工具缺少時，批次檔會嘗試下載 Arduino CLI 及安裝必要套件。
- `tests/` 包含吹牛、俄羅斯方塊、跳躍、水管、魔王與螺旋槳的電腦測試。

## 編譯、測試與燒錄狀態

- 整合版與平台遊戲獨立草圖曾以 Arduino CLI 1.6.1、ESP32 核心 4.0.0 編譯成功。板型為 `esp32:esp32:nodemcu-32s`，TFT 編譯設定見 `flash.bat` 和 `TFT_eSPI_User_Setup.h`。
- 近期通過 `mario_jump_test.cpp`、`mario_boss_test.cpp` 和 `mario_propeller_test.cpp` 的電腦測試。電腦測試使用 `tests/bluff_stubs`，無法取代實體按鍵與螢幕測試。
- 含螺旋槳蘑菇及新版水管操作的整合版已燒錄至當時的 COM3，寫入後通過雜湊驗證。COM 編號可能改變，燒錄前應重新確認裝置。
- 尚未目視驗證最新功能在實機上的畫面、手感及完整通關。特別留意水管 SW、飛行操作、魔王碰撞與吹牛出牌。

## GitHub 與備份

- 目標為公開儲存庫 [graceyang11032-ux/esp32game](https://github.com/graceyang11032-ux/esp32game)，預設分支為 `main`。
- 曾出現 GitHub 外掛 403 寫入失敗。2026-12-19 再次嘗試時，README 已成功寫入。其他檔案的實際上傳結果應以儲存庫內容為準。
- 本機 `output/esp32game_latest.zip` 是先前製作的程式備份，建立時間早於本交接檔。它不包含可重新下載的 Arduino CLI 執行檔、編譯產物和個人照片。
- 使用者提供的照片和學習歷程位於本機 `portfolio-assets/`、`portfolio.md` 及 `output/pdf/`，它們不是程式執行所需。公開前應注意照片中可能出現的桌面內容。

## 後續維護

1. 依 README 檢查接線，重新編譯並實機確認三款遊戲與上述待驗證項目。
2. 修改平台遊戲時同步獨立草圖和整合模組，執行相關測試後再燒錄。
3. 確認 GitHub 的程式、接線圖、批次檔及 README 均已上傳，避免將可再生的編譯暫存或本機工具執行檔誤當成必要原始碼。
