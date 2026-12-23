#pragma once

#include <string>

class OtaUpdater {
  bool updateAvailable = false;
  bool noteSaved = false;
  bool staleNoteCleared = false;
  std::string latestVersion;
  std::string releaseNotes;
  std::string otaUrl;
  size_t otaSize = 0;
  size_t processedSize = 0;
  size_t totalSize = 0;

 public:
  using ProgressCallback = void (*)(void* ctx);
  static constexpr const char* UPDATE_NOTE_PATH = "/stock_update_notes.txt";

  enum OtaUpdaterError {
    OK = 0,
    NO_UPDATE,
    HTTP_ERROR,
    JSON_PARSE_ERROR,
    UPDATE_OLDER_ERROR,
    INTERNAL_UPDATE_ERROR,
    OOM_ERROR,
    WRONG_DEVICE_ERROR,
    LAUNCHER_MANAGED,
    CUSTOM_BUILD_PROTECTED,
  };

 private:
  // Under M5Launcher: reads the latest version from LauncherHub. Sets no
  // download URL; custom builds never auto-flash stock firmware.
  OtaUpdaterError checkLauncherCatalog();

 public:
  size_t getOtaSize() const { return otaSize; }

  size_t getProcessedSize() const { return processedSize; }

  size_t getTotalSize() const { return totalSize; }

  bool wasNoteSaved() const { return noteSaved; }
  bool wasStaleNoteCleared() const { return staleNoteCleared; }

  OtaUpdater() = default;
  bool isUpdateNewer() const;
  const std::string& getLatestVersion() const;
  const std::string& getReleaseNotes() const;
  OtaUpdaterError checkForUpdate();
  OtaUpdaterError installUpdate(ProgressCallback onProgress = nullptr, void* ctx = nullptr);

  // Extracts the version string from a saved note's "Version: <ver>" line.
  static std::string extractNoteVersion(const std::string& content);
  // Removes UPDATE_NOTE_PATH if its recorded version is older than or equal to CROSSPOINT_VERSION.
  static bool pruneStaleUpdateNote();
  // Saves the newer stock firmware version and "What's New" notes to UPDATE_NOTE_PATH.
  static bool saveUpdateNote(const std::string& newVersion, const std::string& whatsNew);
  // Reads UPDATE_NOTE_PATH if present on the SD card.
  static bool loadUpdateNote(std::string& outVersion, std::string& outNotes);
};
