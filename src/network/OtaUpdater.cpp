#include "OtaUpdater.h"

// clang-format off
// HttpDownloader.h pulls Arduino/SdFat, whose macros collide with lwip's
// ip4_addr.h unless seen first. Pin this order; clang-format would otherwise sort
// the local header last and break the build.
#include "HttpDownloader.h"
#include <Logging.h>
#include <Memory.h>
#include <ReleaseJsonParser.h>
#include <esp_ota_ops.h>
// clang-format on

#include <ArduinoJson.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <strings.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "FirmwareBoardTag.h"
#include "FirmwareFlasher.h"
#include "FirmwareVersion.h"
#include "platform/LauncherEnv.h"

namespace {
// Override in the fork's release environment so OTA checks our releases, not
// the official CrossPoint ones. The board tag still rejects a wrong asset.
#ifndef CROSSPOINT_OTA_RELEASES_URL
#define CROSSPOINT_OTA_RELEASES_URL "https://api.github.com/repos/crosspoint-reader/crosspoint-reader/releases/latest"
#endif
constexpr char latestReleaseUrl[] = CROSSPOINT_OTA_RELEASES_URL;

// Under M5Launcher, updates come from LauncherHub, the catalog Launcher's OTA
// menu installs from. It mirrors M5Burner, where the app is published under
// this name (matched ignoring case).
constexpr char launcherHubUrl[] = "https://api.launcherhub.net/firmwares";
constexpr char launcherHubCategory[] = "paper-diy";
constexpr char launcherHubAppName[] = "CrossPoint for PaperDIY (community port)";
// A 100-item category page is ~10 KB; each published version adds ~350 bytes
// to the fid response, so this holds ~180 versions. PSRAM only, so it never
// takes the internal RAM the TLS session needs.
constexpr size_t MAX_LAUNCHER_HUB_RESPONSE = 64 * 1024;
// Each page is a separate TLS fetch with a 60 s socket timeout; the paper-diy
// category fits in one page of 100.
constexpr int MAX_LAUNCHER_HUB_PAGES = 3;

// `body` must hold MAX_LAUNCHER_HUB_RESPONSE bytes; it is reused across fetches.
bool fetchLauncherHubJson(const std::string& url, char* body, JsonDocument& doc, const JsonDocument& filter) {
  size_t used = 0;
  bool tooLarge = false;
  const bool ok = HttpDownloader::fetchUrl(url, [&](const uint8_t* data, size_t len) {
    if (used + len > MAX_LAUNCHER_HUB_RESPONSE) {
      tooLarge = true;
      return false;
    }
    std::memcpy(body + used, data, len);
    used += len;
    return true;
  });
  if (tooLarge) {
    LOG_ERR("OTA", "LauncherHub response over %u bytes", static_cast<unsigned>(MAX_LAUNCHER_HUB_RESPONSE));
    return false;
  }
  if (!ok) {
    LOG_ERR("OTA", "LauncherHub fetch failed (status %d): %s", HttpDownloader::lastStatus(), url.c_str());
    return false;
  }
  const DeserializationError err = deserializeJson(doc, body, used, DeserializationOption::Filter(filter));
  if (err) {
    LOG_ERR("OTA", "LauncherHub JSON: %s", err.c_str());
    return false;
  }
  return true;
}

}  // namespace

OtaUpdater::OtaUpdaterError OtaUpdater::checkLauncherCatalog() {
  LOG_DBG("OTA", "Checking LauncherHub for update (current: %s)", CROSSPOINT_VERSION);
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    LOG_ERR("OTA", "Not enough heap for TLS: free %u, max block %u", static_cast<unsigned>(ESP.getFreeHeap()),
            static_cast<unsigned>(ESP.getMaxAllocHeap()));
    return OOM_ERROR;
  }
  HalMemory::PsramBuffer buffer = HalMemory::allocatePsram(MAX_LAUNCHER_HUB_RESPONSE);
  if (!buffer) {
    LOG_ERR("OTA", "OOM: LauncherHub PSRAM buffer (%u bytes)", static_cast<unsigned>(MAX_LAUNCHER_HUB_RESPONSE));
    return OOM_ERROR;
  }
  char* body = reinterpret_cast<char*>(buffer.get());

  // Walk the whole category and compare names here: the server's free-text
  // search is not documented, so it is not trusted to find the entry.
  JsonDocument listFilter;
  listFilter["total"] = true;
  listFilter["page_size"] = true;
  listFilter["items"][0]["fid"] = true;
  listFilter["items"][0]["name"] = true;
  std::string fid;
  for (int page = 1; page <= MAX_LAUNCHER_HUB_PAGES && fid.empty(); ++page) {
    const std::string url =
        std::string(launcherHubUrl) + "?category=" + launcherHubCategory + "&page=" + std::to_string(page);
    JsonDocument list;
    if (!fetchLauncherHubJson(url, body, list, listFilter)) return HTTP_ERROR;
    for (JsonObjectConst item : list["items"].as<JsonArrayConst>()) {
      const char* name = item["name"] | "";
      if (strcasecmp(name, launcherHubAppName) == 0) {
        fid = item["fid"] | "";
        break;
      }
    }
    const int total = list["total"] | 0;
    const int pageSize = list["page_size"] | 0;
    if (pageSize <= 0 || page * pageSize >= total) break;
  }
  if (fid.empty()) {
    LOG_INF("OTA", "\"%s\" is not in the LauncherHub %s catalog yet", launcherHubAppName, launcherHubCategory);
    return NO_UPDATE;
  }

  const std::string url = std::string(launcherHubUrl) + "?fid=" + fid;
  JsonDocument versionFilter;
  versionFilter["versions"][0]["version"] = true;
  JsonDocument versions;
  if (!fetchLauncherHubJson(url, body, versions, versionFilter)) return HTTP_ERROR;

  // Pick the highest version rather than trusting the response order.
  const char* best = nullptr;
  firmware_version::Version bestVersion;
  for (JsonObjectConst entry : versions["versions"].as<JsonArrayConst>()) {
    const char* version = entry["version"] | "";
    if (*version == '\0') continue;
    const firmware_version::Version parsed = firmware_version::parse(version);
    if (best == nullptr || firmware_version::isNewer(parsed, bestVersion)) {
      best = version;
      bestVersion = parsed;
    }
  }
  if (best == nullptr) {
    LOG_ERR("OTA", "LauncherHub entry %s lists no versions", fid.c_str());
    return JSON_PARSE_ERROR;
  }

  latestVersion = best;
  releaseNotes = "Check LauncherHub or the upstream repository for release notes.";
  otaUrl.clear();
  otaSize = 0;
  totalSize = 0;
  updateAvailable = true;
  if (isUpdateNewer()) {
    noteSaved = saveUpdateNote(latestVersion, releaseNotes);
  }
  LOG_DBG("OTA", "LauncherHub latest: %s (fid %s)", latestVersion.c_str(), fid.c_str());
  return OK;
}

OtaUpdater::OtaUpdaterError OtaUpdater::checkForUpdate() {
  noteSaved = false;
  releaseNotes.clear();
  // Remove any offline note whose recorded version is older than or equal to the
  // current custom build reference firmware.
  staleNoteCleared = pruneStaleUpdateNote();

  if (launcher_env::isUnderLauncher()) return checkLauncherCatalog();
  LOG_DBG("OTA", "Checking for stock update (current custom build: %s)", CROSSPOINT_VERSION);

  // Stream the ~32KB release JSON straight into the parser as it arrives.
  // Buffering the whole body in a std::string would add a growing allocation
  // on top of the TLS session's heap during the fetch; with -fno-exceptions an
  // OOM there aborts. fetchUrl handles the verified-https GET, redirects, and
  // User-Agent (see HttpDownloader).
  // Heap-allocated: the parser embeds a 2 KB JSON token buffer.
  auto releaseParserPtr = makeUniqueNoThrow<ReleaseJsonParser>();
  if (!releaseParserPtr) {
    LOG_ERR("OTA", "OOM: release parser");
    return OOM_ERROR;
  }
  ReleaseJsonParser& releaseParser = *releaseParserPtr;
  releaseParser.setFirmwareAssetName("");
  // Each board updates from crosspoint-<version>-<device>.bin. The combined
  // C3 image uses x3-x4; other asset suffixes match their firmware board tag.
  // A fork can instead set CROSSPOINT_OTA_ASSET_FORMAT, a printf format whose
  // %s is the release version (tag without the leading "v").
  const bool isX4 = board_tag::boardNameLen() == 2 && memcmp(board_tag::boardName(), "x4", 2) == 0;
  char assetSuffix[20] = "-x3-x4";
  if (!isX4) {
    snprintf(assetSuffix, sizeof(assetSuffix), "-%.*s", static_cast<int>(board_tag::boardNameLen()),
             board_tag::boardName());
  }
  char assetName[64] = {};
  bool assetNameSet = false;
  const bool ok = HttpDownloader::fetchUrl(latestReleaseUrl, [&](const uint8_t* data, size_t len) {
    size_t offset = 0;
    while (!assetNameSet && offset < len) {
      releaseParser.feed(reinterpret_cast<const char*>(data + offset), 1);
      offset++;
      if (releaseParser.foundTag()) {
#ifdef CROSSPOINT_OTA_ASSET_FORMAT
        const char* version = releaseParser.getTagName();
        if (*version == 'v' || *version == 'V') ++version;
        snprintf(assetName, sizeof(assetName), CROSSPOINT_OTA_ASSET_FORMAT, version);
#else
        snprintf(assetName, sizeof(assetName), "crosspoint-%s%s.bin", releaseParser.getTagName(), assetSuffix);
#endif
        releaseParser.setFirmwareAssetName(assetName);
        assetNameSet = true;
      }
    }
    if (offset < len) releaseParser.feed(reinterpret_cast<const char*>(data + offset), len - offset);
    return true;
  });
  if (!ok) {
    LOG_ERR("OTA", "Release check fetch failed");
    return HTTP_ERROR;
  }

  LOG_DBG("OTA", "Parser results: tag=%s body=%s firmware=%s", releaseParser.foundTag() ? "yes" : "no",
          releaseParser.foundBody() ? "yes" : "no", releaseParser.foundFirmware() ? "yes" : "no");

  if (!releaseParser.foundTag()) {
    LOG_ERR("OTA", "No tag_name in release JSON");
    return JSON_PARSE_ERROR;
  }

  latestVersion = releaseParser.getTagName();
  releaseNotes = releaseParser.foundBody() ? releaseParser.getBody() : "";
  otaUrl.clear();
  otaSize = 0;
  totalSize = 0;
  updateAvailable = true;

  if (isUpdateNewer()) {
    noteSaved = saveUpdateNote(latestVersion, releaseNotes);
    LOG_INF("OTA", "Newer stock firmware found: %s (custom build: %s, note saved: %s)", latestVersion.c_str(),
            CROSSPOINT_VERSION, noteSaved ? "yes" : "no");
  } else {
    LOG_DBG("OTA", "No newer stock firmware (%s <= %s)", latestVersion.c_str(), CROSSPOINT_VERSION);
  }
  return OK;
}

bool OtaUpdater::isUpdateNewer() const {
  if (!updateAvailable || latestVersion.empty() || latestVersion == CROSSPOINT_VERSION) {
    return false;
  }

  // Orders by CrossPoint version, port revision, then release candidates
  // before their release (FirmwareVersion.h).
  return firmware_version::isNewer(latestVersion.c_str(), CROSSPOINT_VERSION);
}

const std::string& OtaUpdater::getLatestVersion() const { return latestVersion; }

const std::string& OtaUpdater::getReleaseNotes() const { return releaseNotes; }

std::string OtaUpdater::extractNoteVersion(const std::string& content) {
  static constexpr const char* PREFIX = "Version:";
  const size_t prefixLen = strlen(PREFIX);
  size_t lineStart = 0;
  while (lineStart < content.size()) {
    size_t lineEnd = content.find('\n', lineStart);
    if (lineEnd == std::string::npos) lineEnd = content.size();
    std::string line = content.substr(lineStart, lineEnd - lineStart);
    if (line.size() >= prefixLen && line.compare(0, prefixLen, PREFIX) == 0) {
      size_t start = prefixLen;
      while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
      size_t end = line.size();
      while (end > start && (line[end - 1] == '\r' || line[end - 1] == ' ' || line[end - 1] == '\t')) --end;
      return line.substr(start, end - start);
    }
    lineStart = lineEnd + 1;
  }
  return "";
}

bool OtaUpdater::pruneStaleUpdateNote() {
  if (!Storage.exists(UPDATE_NOTE_PATH)) return false;
  HalFile file;
  if (!Storage.openFileForRead("OTA", UPDATE_NOTE_PATH, file)) return false;
  char buf[256];
  const int n = file.read(reinterpret_cast<uint8_t*>(buf), sizeof(buf) - 1);
  file.close();
  if (n <= 0) {
    Storage.remove(UPDATE_NOTE_PATH);
    return true;
  }
  buf[n] = '\0';
  const std::string savedVersion = extractNoteVersion(std::string(buf, static_cast<size_t>(n)));
  if (savedVersion.empty() || !firmware_version::isNewer(savedVersion.c_str(), CROSSPOINT_VERSION)) {
    LOG_INF("OTA", "Removing stale stock update note (note: %s, current: %s)", savedVersion.c_str(),
            CROSSPOINT_VERSION);
    Storage.remove(UPDATE_NOTE_PATH);
    return true;
  }
  return false;
}

bool OtaUpdater::saveUpdateNote(const std::string& newVersion, const std::string& whatsNew) {
  HalFile file;
  if (!Storage.openFileForWrite("OTA", UPDATE_NOTE_PATH, file)) {
    LOG_ERR("OTA", "Failed to open %s for writing", UPDATE_NOTE_PATH);
    return false;
  }
  std::string content;
  content.reserve(128 + newVersion.size() + whatsNew.size());
  content += "Version: ";
  content += newVersion;
  content += "\nCurrent Custom Build: ";
  content += CROSSPOINT_VERSION;
  content += "\n\nWhat's New:\n";
  content += whatsNew.empty() ? "(No release notes provided.)" : whatsNew;
  content += "\n";

  const size_t written = file.write(reinterpret_cast<const uint8_t*>(content.data()), content.size());
  file.close();
  return written == content.size();
}

bool OtaUpdater::loadUpdateNote(std::string& outVersion, std::string& outNotes) {
  outVersion.clear();
  outNotes.clear();
  if (!Storage.exists(UPDATE_NOTE_PATH)) return false;
  HalFile file;
  if (!Storage.openFileForRead("OTA", UPDATE_NOTE_PATH, file)) return false;
  char buf[2048];
  const int n = file.read(reinterpret_cast<uint8_t*>(buf), sizeof(buf) - 1);
  file.close();
  if (n <= 0) return false;
  buf[n] = '\0';
  std::string content(buf, static_cast<size_t>(n));
  outVersion = extractNoteVersion(content);
  static constexpr const char* MARKER = "What's New:\n";
  const size_t markerPos = content.find(MARKER);
  if (markerPos != std::string::npos) {
    outNotes = content.substr(markerPos + strlen(MARKER));
  } else {
    outNotes = content;
  }
  return !outVersion.empty();
}

OtaUpdater::OtaUpdaterError OtaUpdater::installUpdate(ProgressCallback onProgress, void* ctx) {
  // Custom builds do not flash stock firmware over OTA, so Traditional Chinese
  // and Vertical RTL features are never accidentally overwritten.
  (void)onProgress;
  (void)ctx;
  LOG_INF("OTA", "Refusing to flash stock firmware over custom build");
  return CUSTOM_BUILD_PROTECTED;
}

#if 0  // Original stock OTA flash path intentionally disabled for custom build.
OtaUpdater::OtaUpdaterError OtaUpdater::installUpdateStockDisabled(ProgressCallback onProgress, void* ctx) {
  if (launcher_env::isUnderLauncher()) {
    LOG_INF("OTA", "Managed by M5Launcher; refusing to write another app slot");
    return LAUNCHER_MANAGED;
  }
  if (!isUpdateNewer()) {
    return UPDATE_OLDER_ERROR;
  }

  // esp_https_ota is hardwired to esp-tls/mbedTLS, whose precompiled build on this
  // package can't negotiate TLS 1.3 (see SecureClient.h). Drive the OTA partition
  // ourselves and stream the firmware through HttpDownloader, which runs over
  // wolfSSL when FREEINK_NET_WOLFSSL is set, reusing its redirect handling for the
  // GitHub -> CDN hop.
  const esp_partition_t* updatePartition = esp_ota_get_next_update_partition(nullptr);
  if (!updatePartition) {
    LOG_ERR("OTA", "No OTA partition available");
    return INTERNAL_UPDATE_ERROR;
  }

  esp_ota_handle_t otaHandle = 0;
  esp_err_t esp_err = esp_ota_begin(updatePartition, OTA_SIZE_UNKNOWN, &otaHandle);
  if (esp_err != ESP_OK) {
    LOG_ERR("OTA", "esp_ota_begin failed: %s", esp_err_to_name(esp_err));
    return INTERNAL_UPDATE_ERROR;
  }

  processedSize = 0;
  int lastReportedPct = -1;
  bool flashOk = true;
  // The image streams in chunks; only the first bytes carry the header. Buffer
  // the first 14 bytes so we can read chip_id (esp_image_header_t offset 12)
  // and reject a wrong-MCU image before it overwrites the OTA partition.
  uint8_t hdr[14];
  size_t hdrLen = 0;
  bool wrongChip = false;
  // All S3 boards share a chip_id, so also scan the stream for the embedded
  // board tag (FirmwareBoardTag.h). An untagged image passes; a tag naming a
  // different board aborts the download. The wrong image may partially land in
  // the inactive OTA slot, but esp_ota_abort() below means it never becomes
  // the boot target.
  board_tag::Scanner tagScanner;
  const bool fetchOk = HttpDownloader::fetchUrl(otaUrl, [&](const uint8_t* data, size_t len) {
    if (hdrLen < sizeof(hdr)) {
      const size_t take = std::min(len, sizeof(hdr) - hdrLen);
      std::memcpy(hdr + hdrLen, data, take);
      hdrLen += take;
      if (hdrLen == sizeof(hdr)) {
        uint16_t imageChip;
        std::memcpy(&imageChip, hdr + 12, sizeof(imageChip));
        const uint16_t deviceChip = firmware_flash::runningPartitionChipId();
        if (deviceChip != 0xFFFF && imageChip != deviceChip) {
          LOG_ERR("OTA", "wrong chip: image=0x%04X device=0x%04X", imageChip, deviceChip);
          wrongChip = true;
          return false;  // abort the transfer
        }
      }
    }
    tagScanner.feed(data, len);
    if (tagScanner.mismatch()) {
      LOG_ERR("OTA", "wrong board: image=%s device=%.*s", tagScanner.foundName(),
              static_cast<int>(board_tag::boardNameLen()), board_tag::boardName());
      return false;  // abort the transfer
    }
    if (esp_ota_write(otaHandle, data, len) != ESP_OK) {
      flashOk = false;
      return false;  // abort the transfer
    }
    processedSize += len;
    // Fire the callback only on whole-percent change. Per-chunk updates wake the
    // render task, whose framebuffer work contends with TLS on the internal arena,
    // and e-ink can't repaint faster than a percent tick anyway.
    if (onProgress && totalSize > 0) {
      const int pct = static_cast<int>(static_cast<uint64_t>(processedSize) * 100 / totalSize);
      if (pct != lastReportedPct) {
        lastReportedPct = pct;
        onProgress(ctx);
      }
    }
    return true;
  });

  if (wrongChip || tagScanner.mismatch()) {
    LOG_ERR("OTA", "Firmware install aborted: wrong device");
    esp_ota_abort(otaHandle);
    return WRONG_DEVICE_ERROR;
  }

  if (!fetchOk || !flashOk) {
    LOG_ERR("OTA", "Firmware install failed (%s)", flashOk ? "download" : "flash write");
    esp_ota_abort(otaHandle);
    return flashOk ? HTTP_ERROR : INTERNAL_UPDATE_ERROR;
  }

  esp_err = esp_ota_end(otaHandle);  // verifies the written image
  if (esp_err != ESP_OK) {
    LOG_ERR("OTA", "esp_ota_end failed: %s", esp_err_to_name(esp_err));
    return INTERNAL_UPDATE_ERROR;
  }

  esp_err = esp_ota_set_boot_partition(updatePartition);
  if (esp_err != ESP_OK) {
    LOG_ERR("OTA", "esp_ota_set_boot_partition failed: %s", esp_err_to_name(esp_err));
    return INTERNAL_UPDATE_ERROR;
  }

  LOG_INF("OTA", "Update completed");
  return OK;
}
#endif
