#pragma once

#include <functional>
#include <string>

struct SyncReport {
  bool wifiOk = false;
  bool timeOk = false;
  bool weatherOk = false;
  int newsFeedsOk = 0;
  int newsFeedsTotal = 0;
  int articlesSaved = 0;
  int articlesSkipped = 0;
  std::string message;

  bool allOk() const {
    return wifiOk && timeOk && weatherOk && newsFeedsOk == newsFeedsTotal;
  }
};

struct LastSyncState {
  std::string ymd;        // YYYY-MM-DD
  std::string timestamp;  // MM-DD HH:MM
  bool hasStatus = false;
  bool ok = false;
};

namespace paperdiy_sync {

using ProgressCallback = std::function<void(const std::string& status)>;

// Connect using saved credentials in /.crosspoint/wifi.json.
bool connectSavedWifi(unsigned long timeoutMs, std::string& outSsid);

// Disconnect and turn Wi-Fi radio completely off.
void disconnectWifi();

// Quick boot-time NTP sync on PaperDIY when clock is unset (< 1700000000).
// Short timeout so offline boots stay fast; turns Wi-Fi off immediately afterwards.
bool syncDateOnBootIfNeeded();

// Run a complete combined sync (NTP + Weather + News archive rotation & fetch),
// then turn Wi-Fi off immediately.
SyncReport runFullSync(const ProgressCallback& onProgress = nullptr);

// Returns true when plugged into USB power, clock is synced, local time >= autoSyncHour:autoSyncMinute
// (default 07:30), and we have not already auto-synced today.
bool shouldAutoSyncNow();

// Read/write last sync state on SD card.
LastSyncState loadLastSyncState();
void saveLastSyncState(const std::string& ymd, const std::string& timestamp, bool ok);
std::string loadLastSyncDate();
void saveLastSyncDate(const std::string& ymd);

}  // namespace paperdiy_sync
