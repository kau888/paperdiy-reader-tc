#include "CardStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <cstring>

CardStore CARD_STORE;

namespace {
constexpr const char* kSampleCardsJson =
    "{\n"
    "  \"cards\": [\n"
    "    { \"name\": \"Sample Library\", \"code\": \"1234567890123\", \"type\": \"code128\" },\n"
    "    { \"name\": \"Sample QR\", \"code\": \"https://example.com\", \"type\": \"qr\" },\n"
    "    { \"name\": \"Sample UPC-A\", \"code\": \"012345678905\", \"type\": \"upca\" },\n"
    "    { \"name\": \"Sample EAN-13\", \"code\": \"4006381333931\", \"type\": \"ean13\" },\n"
    "    { \"name\": \"Sample Code 39\", \"code\": \"MEMBER-101\", \"type\": \"code39\" }\n"
    "  ]\n"
    "}\n";
bool migrateLegacyFile(const char* srcPath, const char* dstPath) {
  if (Storage.exists(dstPath) || !Storage.exists(srcPath)) return false;
  Storage.mkdir("/config");
  HalFile src = Storage.open(srcPath, O_RDONLY);
  if (!src) return false;
  const size_t size = src.fileSize();
  if (size == 0 || size > 64 * 1024) {
    src.close();
    return false;
  }
  std::string content(size, '\0');
  const int n = src.read(content.data(), size);
  src.close();
  if (n <= 0) return false;
  content.resize(static_cast<size_t>(n));
  HalFile dst = Storage.open(dstPath, O_WRONLY | O_CREAT | O_TRUNC);
  if (!dst) return false;
  const bool ok = dst.write(content.data(), content.size()) == content.size();
  dst.close();
  return ok;
}
}  // namespace

bool CardStore::writeSampleFile() {
  Storage.mkdir("/config");
  HalFile file = Storage.open(CARDS_PATH, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) {
    LOG_ERR("CARD", "Failed to create sample %s", CARDS_PATH);
    return false;
  }
  const size_t len = std::strlen(kSampleCardsJson);
  const bool ok = file.write(kSampleCardsJson, len) == len;
  file.close();
  return ok;
}

bool CardStore::ensureConfigFile() {
  Storage.mkdir("/config");
  if (Storage.exists(CARDS_PATH)) return true;
  if (migrateLegacyFile(LEGACY_CARDS_PATH, CARDS_PATH)) return true;
  return writeSampleFile();
}

bool CardStore::load() {
  cards_.clear();
  lastError_.clear();
  loaded_ = false;

  ensureConfigFile();

  HalFile file = Storage.open(CARDS_PATH, O_RDONLY);
  if (!file) {
    lastError_ = "Cannot open /config/cards.json";
    return false;
  }

  const size_t size = file.fileSize();
  if (size == 0 || size > 64 * 1024) {
    file.close();
    lastError_ = "cards.json is empty or too large";
    return false;
  }

  std::string content;
  content.resize(size);
  const int bytesRead = file.read(content.data(), size);
  file.close();
  if (bytesRead <= 0) {
    lastError_ = "Failed to read cards.json";
    return false;
  }
  content.resize(static_cast<size_t>(bytesRead));

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, content);
  if (err) {
    lastError_ = std::string("JSON error: ") + err.c_str();
    LOG_ERR("CARD", "Failed to parse %s: %s", CARDS_PATH, err.c_str());
    return false;
  }

  JsonArray arr = doc["cards"].as<JsonArray>();
  if (arr.isNull()) {
    lastError_ = "Missing \"cards\" array in cards.json";
    return false;
  }

  for (JsonVariant v : arr) {
    const char* name = v["name"] | "";
    const char* code = v["code"] | "";
    const char* type = v["type"] | "code128";
    if (name[0] == '\0' || code[0] == '\0') continue;

    LoyaltyCard card;
    card.name = name;
    card.code = code;
    card.type = barcode::parseFormat(type);
    cards_.push_back(std::move(card));
  }

  loaded_ = true;
  LOG_INF("CARD", "Loaded %zu cards from %s", cards_.size(), CARDS_PATH);
  return true;
}
