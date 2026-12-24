# Mina Room for FoloToy AI Passport

把 Mina 的房間帶到 FoloToy AI Passport。這個版本可離線顯示房間，播放短動畫，並提供可切換的背景音樂。本儲存庫提供已編譯韌體、部署說明與 AI Agent 提示詞，不包含參考專案的原始程式碼。

![Mina 房間動畫示意](docs/preview.gif)

上圖由原始房間動畫素材製作，展示畫面風格與動作，並非 Passport 螢幕實拍。裝置實際畫面會加上問候文字，顯示尺寸、畫質與動作流暢度也會有所不同。

## 功能與操作

- 內建 14 組房間，從參考專案前 50 組素材中選取動畫長度較短的 14 組。
- 開機隨機顯示房間，下方顯示隨機問候語，左上角顯示「您好，主人」。
- **上鍵**切換背景音樂開關。開機預設關閉。
- **下鍵**隨機切換至另一間房間，並立即播放該房間的動畫。
- **確定鍵**目前沒有功能。
- 動畫取樣自原影片整段，目標每秒 5 格，播放完成後停在最後一格。實際播放速度受硬體負載影響。
- 背景音樂依原網頁版的即時合成方式移植並簡化，音色可能與網頁版不同。
- 離線運作，不需要 Wi-Fi 或帳號。沒有收藏功能。

## 相容裝置

本韌體針對 **FoloToy AI Passport、ESP32-C3、8 MB Flash** 製作，使用裝置內建螢幕、按鍵與喇叭。已在一台上述規格的 Passport 上寫入並啟動，音樂開關與喇叭曾經過實機確認。其他硬體版本與修改過的分區配置尚未驗證。

## 下載

[下載 MinaRoom-Passport.zip](release/MinaRoom-Passport.zip)

ZIP 內包含以下檔案。

| 檔案 | 功能 | 寫入位址 |
| --- | --- | --- |
| `bootloader.bin` | ESP32-C3 開機程式 | `0x0` |
| `partition-table.bin` | 本韌體的分區表 | `0x8000` |
| `FoloToy-AI-Passport.bin` | 已包含房間素材的應用程式 | `0x20000` |
| `MINAROOM-LICENSE.txt` | 原素材授權 | 不需燒錄 |

壓縮檔 SHA-256

```text
31861a537278e6cbcca6f3748987d8cf7d4496c57dd48151a8d0be0dbf4755d3
```

應用程式 `FoloToy-AI-Passport.bin` SHA-256

```text
47a1311fd1443c129fa0a937322ca720301eb73bca720511847e063cd650e404
```

## 部署前請先確認

刷寫會**取代既有開機程式、分區表及應用程式**，舊版 OTA 應用程式也會被覆寫。若需要還原，請事先備份整個 Flash，並將備份保存在自己的電腦。

這份分區表沿用開發時裝置的 NVS、PHY、userdata 與 assets 位置。其他裝置若有不同的分區配置，資料不一定能保留或被新版韌體讀取。先讀取並比對原有分區表，確認後再寫入。不要執行整片 Flash 擦除，也不要將含填充區域的合併映像直接寫入 `0x0`。

本韌體預設的主要分區如下。

| 分區 | 起始位址 | 大小 |
| --- | --- | --- |
| NVS | `0x9000` | `0x4000` |
| PHY | `0xF000` | `0x1000` |
| userdata | `0x10000` | `0x10000` |
| factory app | `0x20000` | `0x5E0000` |
| assets | `0x600000` | `0x200000` |

## 請 AI Agent 協助安裝

先將 Passport 以 USB 接上電腦，接著把以下內容交給你電腦上的 AI Agent。Agent 可直接從此儲存庫取得 ZIP。

```text
請幫我部署 GitHub 儲存庫 donma/FolotoyPassportMinaRoom 的
release/MinaRoom-Passport.zip 到我電腦連接的 FoloToy AI Passport。
你可以自行檢查環境、安裝必要工具並完成部署，不必每一步都詢問我。

這個韌體針對 ESP32-C3、8 MB Flash。請先確認實際裝置、串列埠、
Flash 容量及原本的分區表，並備份整個 Flash 到本機。確認 ZIP 的
SHA-256 為 31861a537278e6cbcca6f3748987d8cf7d4496c57dd48151a8d0be0dbf4755d3。

將原分區表與 README 所列的 NVS、PHY、userdata、assets 位址與大小
比對。若硬體不符、備份失敗、分區不相容，或無法確定資料保留方式，
請停止並說明。不要執行整片擦除，也不要寫入合併映像。

確認相容後，以 esptool 使用 dio、80 MHz、8 MB 設定分段寫入：
bootloader.bin 在 0x0、partition-table.bin 在 0x8000、
FoloToy-AI-Passport.bin 在 0x20000。

完成後檢查燒錄驗證結果與重啟日誌，並清楚回報部署結果、備份位置，
以及需要我實際確認的螢幕、按鍵和音樂功能。
```

## 手動燒錄

以下範例使用 Windows PowerShell、Python 和 esptool。請先完成上方的裝置檢查、備份與分區比對。執行前將 `COM3` 換成實際裝置的串列埠，並在解壓縮後的目錄執行。

```powershell
python -m pip install esptool==4.14.0
python -m esptool --chip esp32c3 --port COM3 flash_id
```

確認晶片、Flash 容量與原分區後，再依下列位址分段寫入。以下使用 esptool 4.14 的命令名稱。

```powershell
python -m esptool --chip esp32c3 --port COM3 --baud 460800 write_flash `
  --flash_mode dio --flash_freq 80m --flash_size 8MB `
  0x0 bootloader.bin `
  0x8000 partition-table.bin `
  0x20000 FoloToy-AI-Passport.bin
```

esptool 5.x 的命令選項可能不同，請以本機 `--help` 為準。燒錄結束後確認工具的寫入驗證成功，裝置重啟後應顯示房間畫面。

## 常見問題

**沒有看到串列埠**

確認 USB 線支援資料傳輸，重新連接裝置，並檢查作業系統是否辨識到序列埠。若燒錄工具顯示連線失敗，先關閉可能占用該埠的序列監控程式。

**按上鍵沒有聲音**

開機預設靜音，按一次上鍵開啟音樂。再次按上鍵會關閉。音色會受喇叭與裝置狀態影響。

**播放音樂時動畫不夠順**

裝置需要同時處理音樂、圖片解碼和螢幕更新。此版本已降低音樂運算負擔，實際播放速度仍可能受硬體負載影響。

**如何回到原廠韌體？**

請使用事先備份的裝置映像或適用該硬體版本的官方韌體，並依其文件還原。本儲存庫不提供原廠還原映像。

## 授權與來源

房間素材與原始概念來自 [MinaRoomMuseSpace](https://github.com/minahsutw/MinaRoomMuseSpace)，Original concept by Donma Hsu。原專案授權條款請見 [LICENSE-MINAROOM.txt](LICENSE-MINAROOM.txt)，包含個人、非商業使用與再散布限制。第三方元件適用各自的授權。

本儲存庫的 GIF 是由原專案素材製作的示意，ZIP 內的韌體包含經處理的圖片與音樂合成程式。請依相關授權使用與分享。
