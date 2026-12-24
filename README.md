# Mina Room for FoloToy AI Passport

把 Mina 的房間帶到 FoloToy AI Passport。這個版本可顯示房間、播放短動畫與背景音樂，也能透過手機設定稱呼與家用 Wi-Fi。連網更新後，對話框會隨機顯示時間、明天天氣或問候語。本儲存庫提供 Passport 版客製程式、已編譯韌體、部署說明與 AI Agent 提示詞。

![Mina 房間動畫示意](docs/passport-ui-battery.gif)

上圖以房間動畫素材模擬 Passport 畫面，包含左上問候、右上電量與下方對話框，並非裝置螢幕實拍。示意圖中的電量為範例，實際色彩、畫質與動作流暢度可能不同。設定頁與時間、天氣訊息請參考下方說明。

## 功能與操作

- 內建 14 組房間。
- 開機隨機顯示房間，左上角預設顯示「您好，主人」，可改為自己的稱呼。
- 右上角顯示電池電量，正常運作時每 30 秒讀取一次。喚醒後會繼續定期更新，最久約 30 秒才重新讀取。暫時無法讀取時顯示 `--`。
- **上鍵**切換背景音樂開關。開機預設關閉。
- **下鍵**隨機切換至另一間房間，並立即播放該房間的動畫。
- **短按確定鍵**進入省電，再短按一次恢復。**長按確定鍵約半秒**進入連線設定模式。設定中短按確定鍵可離開，手機儲存成功也會自動離開。
- **3 分鐘沒有按鍵操作**會自動省電。省電時背光維持 1%、房間固定、音樂暫停並關閉 Wi-Fi。恢復時只會繼續原本已開啟的音樂，背光回到 68%。背光持續亮著會增加待機耗電。
- 動畫取樣自原影片整段，目標每秒 5 格，播放完成後停在最後一格。實際播放速度受硬體負載影響。
- 背景音樂依原網頁版的即時合成方式移植並簡化，音色可能與網頁版不同。
- 下方對話框會隨機顯示原本問候語、現在時間或明天天氣。無法連網更新時使用原本的問候詞庫。
- 基本房間功能可離線使用，不需要帳號。沒有收藏功能。

## 手機設定稱呼與網路

1. 在正常畫面**長按 Passport 的確定鍵約半秒**。畫面會顯示免密碼熱點 `MINA_ROOM_WIFI`、網址及底部的 GitHub 署名。
2. 手機連上該熱點，使用瀏覽器開啟 [http://192.168.4.1](http://192.168.4.1)。手機提示此 Wi-Fi 無網際網路時，請保持連線。
3. 輸入最多 6 個字元的名字、家用 2.4 GHz Wi-Fi 名稱及密碼，並選擇天氣縣市。天氣預設台北市。
4. 按「儲存並離開」會保存設定並同步手機時間。也可以在儲存前再按確定鍵退出。

裝置會在開機或儲存後嘗試網路校時與取得明天天氣，通常每 3 小時更新。連線或校時失敗時使用原本的問候詞庫。天氣取得失敗時不顯示天氣，仍可顯示已校時的時間。失敗後約 15 分鐘重試。更新完成或逾時後會關閉 Wi-Fi，以減少耗電。完全斷電時無法持續計時，重新連網後才會校正。

設定熱點沒有密碼，網頁使用未加密的區域網路 HTTP。請在可信任的環境設定並儘快退出。家用 Wi-Fi 密碼存於裝置 NVS。天氣資料來自 [Open-Meteo](https://open-meteo.com/)，天氣請求也使用未加密 HTTP，資料可能在傳輸中被修改。使用條款見 [Open-Meteo Terms](https://open-meteo.com/en/terms)。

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
d96a3145a5dfbc15fbd0546c0b44bbccacaa6b1f029965e413c06d60df244f46
```

應用程式 `FoloToy-AI-Passport.bin` SHA-256

```text
b076fa9660648bfc311e08c28ae5a0a7fe670d20ef6706dc64f833f8f31d59b3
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
SHA-256 為 d96a3145a5dfbc15fbd0546c0b44bbccacaa6b1f029965e413c06d60df244f46。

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

## 原始碼與自行建置

[`firmware/`](firmware/) 包含本專案的 Passport 應用程式、音樂與畫面處理、分區設定、素材打包工具和素材測試。原本的 MinaRoomMuseSpace 網頁原始碼和素材，以及 FoloToy 的 BSP 和第三方 JPEG 解碼器，沒有放入此目錄。若只想安裝，使用上方 ZIP 即可。

從原始碼建置需要另行取得下列專案與工具。

- [FoloToy/ai-passport](https://github.com/FoloToy/ai-passport)，本次使用 commit `b2c65ce162dfe18803af60040a038ff136132af3` 的硬體支援程式。
- [Shinku-Chen/ai-passport](https://github.com/Shinku-Chen/ai-passport/tree/feature/port-nianniang-landscape) 的 `main/nn_jpeg`，本次使用 commit `ecc001e8246380cbf3f8a0e3d2253c7f6122f284`。
- [MinaRoomMuseSpace](https://github.com/minahsutw/MinaRoomMuseSpace) 的素材及目錄資料。素材授權請參考該專案。
- ESP-IDF 5.5.3、Python 與 Pillow、FFmpeg，以及支援繁體中文的字型。

以下示範在全新的 Windows PowerShell 工作目錄準備專案。請先切換到已啟用 ESP-IDF 5.5.3 的環境，並確保 `git`、`python`、`ffmpeg` 和 `idf.py` 可執行。`<本儲存庫路徑>` 請改成本儲存庫的實際路徑。

```powershell
git clone https://github.com/FoloToy/ai-passport.git passport-build
git -C passport-build checkout b2c65ce162dfe18803af60040a038ff136132af3
git clone --branch feature/port-nianniang-landscape https://github.com/Shinku-Chen/ai-passport.git jpeg-reference
git -C jpeg-reference checkout ecc001e8246380cbf3f8a0e3d2253c7f6122f284
git clone https://github.com/minahsutw/MinaRoomMuseSpace.git mina-assets
python -m pip install Pillow

Copy-Item '<本儲存庫路徑>\firmware\*' passport-build -Recurse -Force
git -C passport-build apply "<本儲存庫路徑>\firmware\patches\passport-standby-bsp.patch"
Copy-Item jpeg-reference\main\nn_jpeg passport-build\main\mina_jpeg -Recurse
Set-Location passport-build

python tools\pack_mina.py --source ..\mina-assets --ffmpeg ffmpeg `
  --font C:\Windows\Fonts\msjh.ttc --quality 35
idf.py set-target esp32c3
idf.py build
```

BSP 修補檔會加入省電喚醒與背光維持功能，請對上述指定版本套用一次。

打包工具會依素材目錄產生 `main/mina.pack`、`main/mina_records.h` 和 `main/mina_greetings.h`。字型或 FFmpeg 版本不同時，產生的檔案可能與發布版不同；若素材超出容量，打包工具會報錯。完成建置後，依 `build/flash_args` 確認位址，並遵守上方備份與分段燒錄說明。不要把原始素材或下載的參考專案直接提交到本儲存庫。

## 授權與來源

房間素材與原始概念來自 [MinaRoomMuseSpace](https://github.com/minahsutw/MinaRoomMuseSpace)，Original concept by Donma Hsu。原專案授權條款請見 [LICENSE-MINAROOM.txt](LICENSE-MINAROOM.txt)，包含個人、非商業使用與再散布限制。第三方元件適用各自的授權。

本儲存庫的 GIF 是由原專案素材製作的示意，ZIP 內的韌體包含經處理的圖片與音樂合成程式。請依相關授權使用與分享。
