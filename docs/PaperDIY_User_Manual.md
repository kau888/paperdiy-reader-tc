# M5Stack PaperDIY Reader (Traditional Chinese Edition) — User Manual

A custom firmware fork of **CrossPoint Reader** / **paperdiy-reader** for the **M5Stack PaperDIY** (`ESP32-S3-WROOM-1-N16R8`, 4.7" `ED047TC1` 540×960 grayscale e-paper, microSD, no touchscreen, no hardware RTC).

---

## 1. Quick Start & Hardware Buttons

The PaperDIY has three physical buttons: **Power**, **A**, and **B**.

| Button / Action | Behavior |
|---|---|
| **Power (short press)** | Wake / enter sleep mode |
| **Power (double-tap)** | Hardware power off (via M5PM1 PMIC) |
| **Power (long press ~3–6s)** | Enter USB download mode (for flashing) |
| **A / B (short press)** | Navigate menus (`Up`/`Down` or `Prev`/`Next`), turn pages, confirm/back depending on screen hints |
| **Long press B (in an open book)** | Open **Quick Reader Menu** (`Toggle Bookmark` at top, `Bookmarks`, font size, font weight, text flow, orientation, etc.) |
| **Long press A** | Return / back / home shortcut where shown |

> **Battery note:** The PaperDIY has a compact **140 mAh** battery. Wi-Fi is turned **off** automatically after every sync and after saving Wi-Fi credentials to maximize battery life. Cold temperatures (near 40°F / 5°C) can temporarily lower battery voltage and trigger early cutoff.

---

## 2. Top-Level Launcher

After booting, the home **Launcher** shows:
- **Sync Now** (full-width top banner) — shows the last sync timestamp and result (`OK` or `ERR`).
- **2×3 tile grid:**
  1. **Books** (電子書) — E-reader, Library, File Browser, **File Transfer**
  2. **News** (新聞) — Offline RSS news reader
  3. **Cards** (條碼 / QR) — Loyalty & membership barcode/QR presenter
  4. **Calendar** (日曆 / 通勝) — Solar + Chinese Lunar calendar & traditional almanac
  5. **Weather** (天氣) — Current conditions, 7-day daily & 72-hour hourly forecast
  6. **Settings** (設定) — Wi-Fi, Timezone, Fonts, Display, Update Notice

---

## 3. Books & E-Reader (Traditional Chinese)

Open **Books** from the Launcher to access **Browse Files**, **Library**, and **File Transfer**.

### Key Reading Features
- **Traditional Chinese (繁體中文) & Japanese Kanji support** via SD card fonts in `/fonts/`.
- **Text Flow modes:** Horizontal (left-to-right, top-to-bottom) and **Vertical RTL** (top-to-bottom, right-to-left).
- **Font Weight:** Adjustable weight for sharper Light Mode readability.
- **Quick Reader Menu:** While reading a book, **long press B** to adjust:
  1. **Toggle Bookmark** (top)
  2. **Bookmarks**
  3. Font size, font weight, text flow, page orientation, and display options.
- **Display mode:** Optimized for **Light Mode** (crisp black text on white background).

### Uploading Books & Config Files Over Wi-Fi (**File Transfer**)
1. Go to **Launcher → Books → File Transfer** (檔案傳輸).
2. Choose **Join a Network** (connects to your saved Wi-Fi) or **Create Hotspot** (direct Wi-Fi AP).
3. Open the IP address shown on the e-paper screen in a browser on your computer or phone.
4. Upload `.epub` books, fonts, or edit files inside the visible **`config/`** folder.

---

## 4. Wi-Fi & Sync Now

### Saving Wi-Fi Credentials
- Go to **Launcher → Settings → Connectivity → Wi-Fi Networks**.
- Select your network and enter the password. When prompted, choose **Yes** to save it.
- **Note:** After connecting and saving, the device intentionally **disconnects Wi-Fi and returns to Settings** to free RAM and save battery. This is normal.
- Features that need Wi-Fi (**Sync Now**, **File Transfer**, **Check for Updates**, etc.) connect automatically using the saved credentials.

### Sync Now
- Select the **Sync Now** banner at the top of the Launcher.
- Syncs **Time (SNTP)**, **Weather (Open-Meteo)**, and **News (RSS feeds)**, then turns Wi-Fi off to save battery.
- If everything succeeds with no errors, it automatically returns to the Launcher after ~1.5 seconds.
- **No hardware RTC:** Because PaperDIY has no built-in RTC chip, the clock resets on full power loss and automatically re-syncs over Wi-Fi via SNTP during **Sync Now**.
- **USB Auto-Sync:** When enabled in `/config/news.json` (`"autoSyncOnUsb": true`), the device checks once per minute to auto-sync once daily at or after the configured time (`07:30` default) when plugged into USB power.

---

## 5. Offline News Reader

Open **Launcher → News** to read downloaded RSS articles offline.

### Menu Items
| Item | Purpose |
|---|---|
| **Today's News** | Current downloaded articles (**bold** = unread, regular = read) |
| **Saved Articles** | Articles you starred/saved permanently (never auto-deleted) |
| **Archive (2 days)** | Archived articles; pruned after `archiveDays` (default 2) on sync |
| **Archive Read** | Moves only read articles from Today to Archive |
| **Archive All** | Moves all articles from Today to Archive |
| **Archive Selected** | Checklist screen with **Archive Marked (N)**, **Mark All**, **Invert Selection**, **Unmark All**, and per-article `[x]`/`[ ]` toggle |
| **Sources (Check / Uncheck)** | Enable or disable any of the 30 pre-configured HK/TW (Traditional Chinese) and US/NYC (English) sources |

### Reading & Saving
- Opening an article marks it **read** (`read_ids.txt`). On the next **Sync Now**, only **read** articles are auto-archived — unread articles stay in **Today's News**.
- While reading an article, press Confirm to **Save** / **Unsave**. Saving an article from **Archive** moves it into **Saved Articles**.
- Deduplication prevents re-downloading articles that already exist in `today/`, `saved/`, or `archive/`.

---

## 6. Cards (QR Code / Barcode Presenter)

Open **Launcher → Cards** to display membership and loyalty cards directly on the e-paper screen.

- **Supported types:** `code128`, `qr`, `upca`, `ean13`, `code39`
- **Tip:** A 12-digit numeric barcode with a valid UPC-A check digit (e.g., `470059387160`) uses `"type": "upca"`. If a store scanner expects Code 128, `"type": "code128"` also encodes the same digits.

---

## 7. Calendar & 通勝 (Chinese Lunar Almanac)

Open **Launcher → Calendar**.

### Month View
- Shows solar dates, Traditional Chinese lunar dates, festivals, and 24 solar terms (節氣).
- Dates with events in `/config/calendar.json` display a **bold dot in the top-right corner** (white when selected, black when unselected).
- Below the grid: selected date, full lunar date, compact **通勝** summary (`干支 · 建除 · 沖煞`), **宜 / 忌**, and any **events** from `/config/calendar.json` (`• <title>`).
- If `/config/calendar.json` has a syntax error, an error message is shown directly at the bottom (e.g., `calendar.json error: InvalidInput`).

### Detail View (通勝)
Press Confirm on any date to open the full **通勝** view:
- Year/Month/Day **干支** pillars, **建除十二神**, **納音五行**, **沖煞**
- **宜** (auspicious) and **忌** (avoid)
- **All 12 double-hour slots (十二時辰)** in a 2×6 grid with time range, `吉` (黃道) / `凶` (黑道), and deity
- **日程:** events from `/config/calendar.json` matching the selected date

---

## 8. Weather (Daily & 72h Hourly)

Open **Launcher → Weather** after running **Sync Now**.

- **Daily View (default):**
  - **Now** summary box with current temperature, condition text, humidity, wind, last updated time, and a **54×54** graphical weather icon.
  - **7-Day Forecast** list with **30×30** weather icons, high/low temps, and precipitation probability.
- **Hourly View (press Confirm):**
  - **72-hour** (3-day) hourly forecast, 12 hours per page, with **24×24** weather icons.
  - Navigate pages with **Prev 12h** / **Next 12h**.
- Weather icons cover: Clear/Sunny, Partly Cloudy, Overcast, Fog, Drizzle, Rain/Showers, Freezing Rain, Snow/Snow Showers, and Thunderstorm.

---

## 9. Editing Config Files (No Need to Remove SD Card!)

All 4 user-editable configuration files live in the visible **`/config/`** folder on the microSD card:

| File | Feature |
|---|---|
| `/config/news.json` | RSS news sources, auto-sync schedule, retention days |
| `/config/cards.json` | Barcode / QR loyalty cards |
| `/config/calendar.json` | Solar and lunar calendar events |
| `/config/weather.json` | City name, latitude, longitude, °F / °C |

> **Automatic setup & safety:**
> - On every boot, if any of the 4 files is missing from `/config/`, the firmware first copies your existing file from `/.crosspoint/` (if present), or generates a placeholder template if neither exists.
> - **Existing files in `/config/` are never overwritten** (exception: keep `"schemaVersion": 2` in `news.json` so it isn't auto-migrated to defaults).
> - Sensitive credentials (`wifi.json`, `opds.json`, `koreader.json`) remain protected inside `/.crosspoint/` and are never exposed over Wi-Fi File Transfer.

### How to Edit via Wi-Fi
1. Open **Launcher → Books → File Transfer**.
2. Choose **Join a Network** (or **Create Hotspot**) and open the shown URL in a browser.
3. Open the **`config`** folder.
4. Download the `.json` file you want to edit (e.g., `calendar.json`).
5. Edit it in a plain-text editor (**VS Code** or **Notepad**), save as **UTF-8**.
6. Upload the updated `.json` file back into **`config/`** (replacing the old file).
7. Reopen that app on PaperDIY (or run **Sync Now** for Weather/News).

### Important JSON Rules
- The file **must start with `{`** (no stray text like `json` on line 1!).
- Use straight double quotes `"..."` (not curly quotes `“...”`).
- Put commas `,` between items, and **no trailing comma** after the last item before `]` or `}`.
- Save as **UTF-8** (a leading UTF-8 BOM in `calendar.json` is safely stripped automatically).

---

## 10. Configuration File Examples

### `/config/calendar.json`
```json
{
  "events": [
    { "title": "New Year's Day", "date": "01-01", "calendar": "solar", "repeat": "yearly" },
    { "title": "Independence Day", "date": "07-04", "calendar": "solar", "repeat": "yearly" },
    { "title": "Christmas", "date": "12-25", "calendar": "solar", "repeat": "yearly" },
    { "title": "農曆春節", "date": "01-01", "calendar": "lunar", "repeat": "yearly" },
    { "title": "中秋節", "date": "08-15", "calendar": "lunar", "repeat": "yearly" },
    { "title": "冬至", "date": "2026-12-22", "calendar": "solar" }
  ]
}
```
- `date`: `"MM-DD"` (repeating) or `"YYYY-MM-DD"` (specific year)
- `calendar`: `"solar"` (default) or `"lunar"`
- `repeat`: `"yearly"` or `"none"` (default)
- `leap`: `true` or `false` (default `false`, lunar leap months only)

### `/config/cards.json`
```json
{
  "cards": [
    { "name": "Sample Library", "code": "1234567890123", "type": "code128" },
    { "name": "Sample QR", "code": "https://example.com", "type": "qr" },
    { "name": "Sample UPC-A", "code": "470059387160", "type": "upca" },
    { "name": "Sample EAN-13", "code": "4006381333931", "type": "ean13" },
    { "name": "Sample Code 39", "code": "MEMBER-101", "type": "code39" }
  ]
}
```

### `/config/weather.json`
```json
{
  "city": "New York, NY",
  "lat": 40.7128,
  "lon": -74.0060,
  "unit": "F"
}
```
- Change `lat` / `lon` to your city's coordinates and `unit` to `"F"` or `"C"`, then run **Sync Now**.

### `/config/news.json` (abbreviated example)
```json
{
  "schemaVersion": 2,
  "autoSyncOnUsb": true,
  "autoSyncHour": 7,
  "autoSyncMinute": 30,
  "maxItemsPerFeed": 10,
  "archiveDays": 2,
  "sources": [
    {
      "name": "RTHK 香港電台",
      "category": "HK",
      "url": "https://rthk9.rthk.hk/rthk/news/rss/c_expressnews_clocal.xml",
      "enabled": true
    }
  ]
}
```
- Keep `"schemaVersion": 2` so your customized source list is preserved.
- Toggle sources directly on-device under **News → Sources (Check / Uncheck)**.

---

## 11. Firmware Update Notice & Building from Source

- **Check for Updates** does **not** overwrite this custom firmware with stock firmware. Instead, it displays a notice when a newer stock release is available and saves its version number and release notes offline. Notes for older/matching versions are cleaned up automatically.
- To build and flash from source using PlatformIO:
  ```bash
  git clone --recursive https://github.com/kau888/paperdiy-reader-tc.git
  cd paperdiy-reader-tc
  git checkout paperdiy
  pio run -e paperdiy -t upload
  ```

---

## 12. Credits, Licenses & References

- **CrossPoint Reader** (upstream base, MIT): https://github.com/crosspoint-reader/crosspoint-reader
- **PaperDIY port baseline** (`dcarnicer/paperdiy-reader`, MIT): https://github.com/dcarnicer/paperdiy-reader
- **FreeInk SDK** (MIT): https://github.com/Free-Ink/freeink-sdk
- **M5Stack PaperDIY Hardware / M5GFX** (MIT): https://github.com/m5stack/M5_Hardware
- **Weather Data:** [Open-Meteo](https://open-meteo.com/) (CC BY 4.0)
- **News Feeds:** Public RSS feeds fetched directly by the device from Hong Kong, Taiwan, and US/NYC publishers (no article content redistributed).
- **Combined Firmware License:** **GPLv3** (due to inclusion of wolfSSL); original CrossPoint/PaperDIY code is **MIT**. See `LICENSE`, `NOTICE`, and `licenses/README.md`.
