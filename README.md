# cs2dma_c

輕量級純 C 語言 DMA 遊戲數據讀取後端與網頁視覺化服務，基於 MemProcFS / LeechCore 與 FTDI FT601 驅動實作。

## 原理簡介

1. **硬體記憶體讀取**：透過 PCIe FPGA DMA 卡經 FT601 USB 3.0 橋接（`FTD3XXWU.dll` / `FTD3XX.dll` → `leechcore.dll` → `vmm.dll`），以硬體層直接讀取目標主機的實體記憶體（不注入目標進程）。
2. **進程與結構體解析**：定位目標進程與 `client.dll` 模組基址後，依據 `offsets.json` 中的偏移量走訪實體列表（`EntityList` → Controller → 32-bit `m_hPlayerPawn` Handle → Pawn）並取得地圖名稱。
3. **Scatter Read 批次採集**：使用 MemProcFS 5 輪 **Scatter Read**（`VMMDLL_Scatter_*` 搭配 `VMMDLL_FLAG_NOCACHE`）批次收集玩家座標、視角、血量、陣營與高度差，減少 PCIe 往返延遲。
4. **即時推送介面**：內建單檔 HTTP 靜態服務與 RFC 6455 WebSocket + STOMP（`/radar` → `/topic/radar`）推送 JSON 影格至瀏覽器前端渲染。

## 雷達與前端功能

- **25 張擴展地圖池**：支援經典爆破、人質、軍備競賽／搭檔／社群等 25 張地圖（含 `web/assets/radars/` 精確校準邊界），並支援 `de_nuke`、`de_vertigo`、`de_train` 與 `ar_baggage` 上下層自動切換。
- **HiDPI Canvas 2D 向量渲染**：玩家與敵人採用即時 HTML5 Canvas 2D 向量繪製——實心圓點搭配深色外描邊、Yaw 朝向三角箭頭與徑向漸層 FOV 視野扇形、115 遊戲單位高低差標記（上方 `T`／下方倒 `⊥`），以及陣亡後保留最後座標的灰色粗叉號（`×`）。
- **解包複雜物件原圖**：於 `web/assets/icons/` 內建 CS2 解包高解析物件圖示（C4 炸彈、拆彈包、人質與煙霧／閃光／燃燒／高爆／誘餌投擲物）。
- **C4 炸彈與拆彈包即時追蹤**：後端讀取 `dwWeaponC4`、`dwPlantedC4`、`dwGameRules` 與 `m_bPawnHasDefuser`，即時標示攜帶 C4 的玩家（琥珀金外環 + C4 圖示）、掉落／已安裝炸彈位置（含拆彈中提示）及 CT 拆彈包持有者。

## 隨附驅動與執行依賴

- `vmm.dll`（MemProcFS v5.19.5）
- `leechcore.dll`（LeechCore v2.23.5）
- `FTD3XXWU.dll`（v1.4.0.1，對應 Windows FTDI D3XX WinUSB 驅動）
- `FTD3XX.dll`（v1.3.0.10，相容舊版 WDF 驅動）
- `vmmdll.h` / `leechcore.h`（編譯標頭檔）

> **注意**：Windows 主機需預先安裝 **FTDI D3XX（FT600/FT601）WinUSB 驅動 v1.4.x**，並將 `offsets.json` 更新為對應遊戲版本的偏移量。

## 編譯與執行

編譯（MinGW-w64）：
```bash
gcc -O2 -Wall -Wextra -o cs2dma_c.exe src/main.c -lws2_32 -lwinmm
```

啟動：
```bash
cs2dma_c.exe --port 8080 --hz 60
```

啟動後於瀏覽器開啟 `http://localhost:8080/`。
