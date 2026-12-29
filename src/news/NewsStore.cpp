#include "NewsStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

NewsStore NEWS_STORE;

namespace {

struct DefaultFeed {
  const char* name;
  const char* category;
  const char* url;
  bool enabled;
};

// 30 free public RSS/Atom feeds:
// Tech, IT, Science, Hong Kong, Taiwan in Traditional Chinese; USA and local NYC in English.
constexpr DefaultFeed kDefaultFeeds[] = {
    // Tech (5, Traditional Chinese)
    {"TechNews 科技新報", "Tech", "https://technews.tw/feed/", true},
    {"Inside 硬塞的", "Tech", "https://www.inside.com.tw/feed/rss", false},
    {"T客邦", "Tech", "https://www.techbang.com/rss.xml", false},
    {"Unwire.hk", "Tech", "https://unwire.hk/feed/", false},
    {"中央社 科技", "Tech", "https://feeds.feedburner.com/rsscna/technology", false},
    // IT (4, Traditional Chinese)
    {"iThome 新聞", "IT", "https://www.ithome.com.tw/rss.xml", true},
    {"iThome 資安", "IT", "https://www.ithome.com.tw/rss/security", false},
    {"數位時代", "IT", "https://www.bnext.com.tw/rss", false},
    {"癮科技 Cool3c", "IT", "https://www.cool3c.com/rss", false},
    // Science (4, Traditional Chinese)
    {"PanSci 泛科學", "Science", "https://pansci.asia/feed", true},
    {"科技大觀園", "Science", "https://scitechvista.nat.gov.tw/RSS/Article", false},
    {"科學人雜誌", "Science", "https://sa.ylib.com/rss/rss.xml", false},
    {"明日科學", "Science", "https://tomorrowsci.com/feed/", false},
    // Hong Kong (6, Traditional Chinese)
    {"RTHK 香港電台本地", "HK", "https://rthk.hk/rthk/news/rss/c_expressnews_clocal.xml", true},
    {"RTHK 香港電台國際", "HK", "https://rthk.hk/rthk/news/rss/c_expressnews_cinternational.xml", false},
    {"RTHK 香港電台財經", "HK", "https://rthk.hk/rthk/news/rss/c_expressnews_cfinance.xml", false},
    {"明報即時 兩岸", "HK", "https://news.mingpao.com/rss/ins/s00004.xml", false},
    {"明報即時 國際", "HK", "https://news.mingpao.com/rss/ins/s00005.xml", false},
    {"BBC News 中文", "HK", "https://feeds.bbci.co.uk/zhongwen/trad/rss.xml", true},
    // Taiwan (3, Traditional Chinese)
    {"中央社 財經", "TW", "https://feeds.feedburner.com/rsscna/finance", false},
    {"自由時報 即時", "TW", "https://news.ltn.com.tw/rss/all.xml", false},
    {"公視新聞 PTS", "TW", "https://about.pts.org.tw/rss/XML/newsfeed.xml", false},
    // USA (4, English)
    {"NPR News", "USA", "https://feeds.npr.org/1001/rss.xml", true},
    {"PBS NewsHour", "USA", "https://www.pbs.org/newshour/feeds/rss/headlines", false},
    {"AP Top News", "USA", "https://news.google.com/rss/search?q=source:Associated+Press&hl=en-US&gl=US&ceid=US:en", false},
    {"BBC US & Canada", "USA", "https://feeds.bbci.co.uk/news/world/us_and_canada/rss.xml", false},
    // Local NYC (4, English)
    {"Gothamist", "NYC", "https://gothamist.com/feed", true},
    {"NY Daily News", "NYC", "https://www.nydailynews.com/feed/", false},
    {"NBC New York", "NYC", "https://www.nbcnewyork.com/?rss=y", false},
    {"ABC7 New York", "NYC", "https://abc7ny.com/feed/", false},
};

}  // namespace

uint32_t NewsStore::fnv1a(const std::string& s) {
  uint32_t h = 2166136261u;
  for (unsigned char c : s) {
    h ^= c;
    h *= 16777619u;
  }
  return h;
}

std::string NewsStore::computeArticleHash(const NewsSource& src, const RssItem& item) {
  const std::string key = src.name + "|" + (item.link.empty() ? item.title : item.link);
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%08lx", static_cast<unsigned long>(fnv1a(key)));
  return std::string(buf);
}

std::string NewsStore::extractHashFromFilename(const std::string& filename) {
  const size_t under = filename.find('_');
  if (under == std::string::npos) return "";
  const size_t dot = filename.find('.', under + 1);
  if (dot == std::string::npos || dot <= under + 1) return "";
  return filename.substr(under + 1, dot - under - 1);
}

void NewsStore::collectHashesInDir(const char* dirPath, std::unordered_set<std::string>& out) const {
  HalFile dir = Storage.open(dirPath, O_RDONLY);
  if (!dir || !dir.isDirectory()) return;
  while (true) {
    HalFile entry = dir.openNextFile();
    if (!entry) break;
    if (!entry.isDirectory()) {
      char nameBuf[128] = {};
      entry.getName(nameBuf, sizeof(nameBuf));
      if (nameBuf[0] != '\0') {
        const std::string hash = extractHashFromFilename(nameBuf);
        if (!hash.empty()) out.insert(hash);
      }
    }
    entry.close();
  }
  dir.close();
}

std::unordered_set<std::string> NewsStore::collectExistingHashes() const {
  std::unordered_set<std::string> hashes;
  collectHashesInDir(TODAY_DIR, hashes);
  collectHashesInDir(SAVED_DIR, hashes);
  collectHashesInDir(ARCHIVE_DIR, hashes);
  return hashes;
}

const char* NewsStore::folderPath(Folder folder) {
  switch (folder) {
    case Folder::TODAY:
      return TODAY_DIR;
    case Folder::SAVED:
      return SAVED_DIR;
    case Folder::ARCHIVE:
      return ARCHIVE_DIR;
  }
  return TODAY_DIR;
}

void NewsStore::ensureDirs() {
  Storage.mkdir("/.crosspoint");
  Storage.mkdir(ROOT_DIR);
  Storage.mkdir(TODAY_DIR);
  Storage.mkdir(ARCHIVE_DIR);
  Storage.mkdir(SAVED_DIR);
}

void NewsStore::populateDefaultSources() {
  sources_.clear();
  sources_.reserve(sizeof(kDefaultFeeds) / sizeof(kDefaultFeeds[0]));
  for (const auto& f : kDefaultFeeds) {
    NewsSource s;
    s.name = f.name;
    s.category = f.category;
    s.url = f.url;
    s.enabled = f.enabled;
    sources_.push_back(std::move(s));
  }
}

static bool migrateLegacyNewsConfig(const char* srcPath, const char* dstPath) {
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

bool NewsStore::ensureConfigFile() {
  Storage.mkdir("/config");
  if (Storage.exists(CONFIG_PATH)) return true;
  if (migrateLegacyNewsConfig(LEGACY_CONFIG_PATH, CONFIG_PATH)) return true;
  populateDefaultSources();
  return saveConfig();
}

bool NewsStore::loadConfig() {
  ensureDirs();
  if (!Storage.exists(CONFIG_PATH)) {
    if (ensureConfigFile() && !sources_.empty()) {
      return true;
    }
  }

  HalFile file = Storage.open(CONFIG_PATH, O_RDONLY);
  if (!file) {
    populateDefaultSources();
    return false;
  }
  const size_t size = file.fileSize();
  if (size == 0 || size > 64 * 1024) {
    file.close();
    populateDefaultSources();
    return false;
  }
  std::string content(size, '\0');
  const int n = file.read(content.data(), size);
  file.close();
  if (n <= 0) {
    populateDefaultSources();
    return false;
  }
  content.resize(static_cast<size_t>(n));

  JsonDocument doc;
  if (deserializeJson(doc, content)) {
    populateDefaultSources();
    return false;
  }

  autoSyncOnUsb_ = doc["autoSyncOnUsb"] | true;
  autoSyncHour_ = doc["autoSyncHour"] | 7;
  autoSyncMinute_ = doc["autoSyncMinute"] | 30;
  maxItemsPerFeed_ = std::clamp(doc["maxItemsPerFeed"] | 10, 1, 25);
  archiveDays_ = std::clamp(doc["archiveDays"] | 2, 1, 14);

  const int schemaVersion = doc["schemaVersion"] | 1;
  if (schemaVersion < CURRENT_SCHEMA_VERSION) {
    // Auto-migrate older news.json to the new 30-source TC (HK/TW) + EN (US/NYC) defaults.
    LOG_INF("NEWS", "Migrating news.json from schema v%d to v%d", schemaVersion, CURRENT_SCHEMA_VERSION);
    populateDefaultSources();
    saveConfig();
    return true;
  }

  sources_.clear();
  JsonArray arr = doc["sources"].as<JsonArray>();
  if (!arr.isNull()) {
    for (JsonVariant v : arr) {
      const char* name = v["name"] | "";
      const char* url = v["url"] | "";
      if (name[0] == '\0' || url[0] == '\0') continue;
      NewsSource s;
      s.name = name;
      s.category = v["category"] | "General";
      s.url = url;
      s.enabled = v["enabled"] | false;
      sources_.push_back(std::move(s));
    }
  }
  if (sources_.empty()) {
    populateDefaultSources();
    saveConfig();
  }
  return true;
}

bool NewsStore::saveConfig() const {
  Storage.mkdir("/config");
  Storage.mkdir("/.crosspoint");
  JsonDocument doc;
  doc["schemaVersion"] = CURRENT_SCHEMA_VERSION;
  doc["autoSyncOnUsb"] = autoSyncOnUsb_;
  doc["autoSyncHour"] = autoSyncHour_;
  doc["autoSyncMinute"] = autoSyncMinute_;
  doc["maxItemsPerFeed"] = maxItemsPerFeed_;
  doc["archiveDays"] = archiveDays_;

  JsonArray arr = doc["sources"].to<JsonArray>();
  for (const auto& s : sources_) {
    JsonObject obj = arr.add<JsonObject>();
    obj["name"] = s.name.c_str();
    obj["category"] = s.category.c_str();
    obj["url"] = s.url.c_str();
    obj["enabled"] = s.enabled;
  }

  std::string out;
  serializeJsonPretty(doc, out);
  HalFile file = Storage.open(CONFIG_PATH, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const size_t written = file.write(out.data(), out.size());
  file.close();
  return written == out.size();
}

void NewsStore::ensureReadHashesLoaded() const {
  if (readHashesLoaded_) return;
  readHashesLoaded_ = true;
  readHashes_.clear();
  HalFile file = Storage.open(READ_IDS_PATH, O_RDONLY);
  if (!file) return;
  const size_t sz = file.fileSize();
  if (sz == 0 || sz > 64 * 1024) {
    file.close();
    return;
  }
  std::string content(sz, '\0');
  const int n = file.read(content.data(), sz);
  file.close();
  if (n <= 0) return;
  content.resize(static_cast<size_t>(n));
  size_t pos = 0;
  while (pos < content.size()) {
    const size_t nl = content.find('\n', pos);
    std::string line = (nl == std::string::npos) ? content.substr(pos) : content.substr(pos, nl - pos);
    pos = (nl == std::string::npos) ? content.size() : nl + 1;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (!line.empty()) readHashes_.insert(line);
  }
}

void NewsStore::saveReadHashes() const {
  Storage.mkdir(ROOT_DIR);
  std::string out;
  out.reserve(readHashes_.size() * 10);
  for (const auto& h : readHashes_) {
    out += h;
    out.push_back('\n');
  }
  HalFile file = Storage.open(READ_IDS_PATH, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return;
  file.write(out.data(), out.size());
  file.close();
}

void NewsStore::markArticleRead(const std::string& filename) {
  ensureReadHashesLoaded();
  const std::string hash = extractHashFromFilename(filename);
  if (hash.empty()) return;
  if (readHashes_.insert(hash).second) {
    saveReadHashes();
  }
}

bool NewsStore::isArticleRead(const std::string& filename) const {
  ensureReadHashesLoaded();
  const std::string hash = extractHashFromFilename(filename);
  if (hash.empty()) return false;
  return readHashes_.count(hash) > 0;
}

int NewsStore::moveTodayToArchive(bool onlyRead) {
  ensureDirs();
  if (onlyRead) ensureReadHashesLoaded();

  std::vector<std::string> toMove;
  {
    HalFile dir = Storage.open(TODAY_DIR, O_RDONLY);
    if (dir && dir.isDirectory()) {
      while (true) {
        HalFile entry = dir.openNextFile();
        if (!entry) break;
        if (!entry.isDirectory()) {
          char nameBuf[128] = {};
          entry.getName(nameBuf, sizeof(nameBuf));
          if (nameBuf[0] != '\0') {
            if (!onlyRead || isArticleRead(nameBuf)) {
              toMove.emplace_back(nameBuf);
            }
          }
        }
        entry.close();
      }
      dir.close();
    }
  }

  return archiveArticles(toMove);
}

bool NewsStore::moveSingleTodayToArchive(const std::string& name) {
  const std::string src = std::string(TODAY_DIR) + "/" + name;
  const std::string dst = std::string(ARCHIVE_DIR) + "/" + name;
  // Copy then remove (works reliably across SdFat/HalStorage implementations).
  HalFile in = Storage.open(src.c_str(), O_RDONLY);
  bool copied = false;
  if (in) {
    const size_t sz = in.fileSize();
    std::string buf(sz, '\0');
    const int rd = (sz > 0) ? in.read(buf.data(), sz) : 0;
    in.close();
    if (rd > 0) {
      HalFile out = Storage.open(dst.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
      if (out) {
        copied = out.write(buf.data(), static_cast<size_t>(rd)) == static_cast<size_t>(rd);
        out.close();
      }
    }
  }
  return copied && Storage.remove(src.c_str());
}

int NewsStore::archiveArticles(const std::vector<std::string>& filenames) {
  ensureDirs();
  int moved = 0;
  for (const auto& name : filenames) {
    if (!name.empty() && moveSingleTodayToArchive(name)) {
      ++moved;
    }
  }
  return moved;
}

int NewsStore::archiveReadArticles() { return moveTodayToArchive(true); }

int NewsStore::archiveAllArticles() { return moveTodayToArchive(false); }

void NewsStore::rotateAndPruneArchive(int64_t nowEpoch) {
  ensureDirs();

  // 1. Auto-archive only articles that were read (opened in detail view).
  moveTodayToArchive(true);

  // 2. Delete archived articles older than archiveDays_ days
  if (nowEpoch < 1700000000) return;
  const int64_t maxAgeSec = static_cast<int64_t>(archiveDays_) * 86400;
  std::vector<std::string> toDelete;
  {
    HalFile dir = Storage.open(ARCHIVE_DIR, O_RDONLY);
    if (dir && dir.isDirectory()) {
      while (true) {
        HalFile entry = dir.openNextFile();
        if (!entry) break;
        if (!entry.isDirectory()) {
          char nameBuf[128] = {};
          entry.getName(nameBuf, sizeof(nameBuf));
          if (nameBuf[0] != '\0') {
            const int64_t fileEpoch = std::strtoll(nameBuf, nullptr, 10);
            if (fileEpoch >= 1700000000 && (nowEpoch - fileEpoch) >= maxAgeSec) {
              toDelete.emplace_back(nameBuf);
            }
          }
        }
        entry.close();
      }
      dir.close();
    }
  }
  for (const auto& name : toDelete) {
    const std::string path = std::string(ARCHIVE_DIR) + "/" + name;
    Storage.remove(path.c_str());
  }
}

bool NewsStore::writeTodayArticle(const NewsSource& src, const RssItem& item, int64_t nowEpoch,
                                  std::unordered_set<std::string>& knownHashes, bool* skippedDuplicate) {
  if (skippedDuplicate) *skippedDuplicate = false;
  ensureDirs();

  const std::string hash = computeArticleHash(src, item);
  if (knownHashes.count(hash) > 0) {
    if (skippedDuplicate) *skippedDuplicate = true;
    return false;
  }

  char nameBuf[96];
  std::snprintf(nameBuf, sizeof(nameBuf), "%lld_%s.txt", static_cast<long long>(nowEpoch), hash.c_str());
  const std::string fullPath = std::string(TODAY_DIR) + "/" + nameBuf;

  std::string body;
  body += "SOURCE: " + src.name + "\n";
  body += "CATEGORY: " + src.category + "\n";
  body += "TITLE: " + item.title + "\n";
  body += "DATE: " + item.pubDate + "\n";
  body += "LINK: " + item.link + "\n\n";
  body += item.summary.empty() ? "(No summary provided.)" : item.summary;
  body += "\n";

  HalFile file = Storage.open(fullPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const size_t written = file.write(body.data(), body.size());
  file.close();
  if (written == body.size()) {
    knownHashes.insert(hash);
    return true;
  }
  return false;
}

bool NewsStore::readArticleFile(const std::string& fullPath, const std::string& filename, NewsArticle& out) {
  HalFile file = Storage.open(fullPath.c_str(), O_RDONLY);
  if (!file) return false;
  const size_t sz = file.fileSize();
  if (sz == 0 || sz > 16 * 1024) {
    file.close();
    return false;
  }
  std::string content(sz, '\0');
  const int rd = file.read(content.data(), sz);
  file.close();
  if (rd <= 0) return false;
  content.resize(static_cast<size_t>(rd));

  out = NewsArticle{};
  out.filename = filename;
  out.savedEpoch = std::strtoll(filename.c_str(), nullptr, 10);

  size_t pos = 0;
  while (pos < content.size()) {
    const size_t nl = content.find('\n', pos);
    const std::string line = (nl == std::string::npos) ? content.substr(pos) : content.substr(pos, nl - pos);
    pos = (nl == std::string::npos) ? content.size() : nl + 1;
    if (line.empty()) break;
    if (line.rfind("SOURCE: ", 0) == 0) {
      out.source = line.substr(8);
    } else if (line.rfind("CATEGORY: ", 0) == 0) {
      out.category = line.substr(10);
    } else if (line.rfind("TITLE: ", 0) == 0) {
      out.title = line.substr(7);
    } else if (line.rfind("DATE: ", 0) == 0) {
      out.pubDate = line.substr(6);
    } else if (line.rfind("LINK: ", 0) == 0) {
      out.link = line.substr(6);
    }
  }
  if (pos < content.size()) {
    out.summary = content.substr(pos);
  }
  return !out.title.empty();
}

std::vector<NewsArticle> NewsStore::listArticles(Folder folder) const {
  std::vector<NewsArticle> articles;
  const std::string dirPath = folderPath(folder);
  HalFile dir = Storage.open(dirPath.c_str(), O_RDONLY);
  if (!dir || !dir.isDirectory()) return articles;

  std::vector<std::string> names;
  while (true) {
    HalFile entry = dir.openNextFile();
    if (!entry) break;
    if (!entry.isDirectory()) {
      char nameBuf[128] = {};
      entry.getName(nameBuf, sizeof(nameBuf));
      if (nameBuf[0] != '\0') names.emplace_back(nameBuf);
    }
    entry.close();
  }
  dir.close();

  std::sort(names.begin(), names.end(), std::greater<std::string>());
  for (const auto& name : names) {
    NewsArticle art;
    if (readArticleFile(dirPath + "/" + name, name, art)) {
      art.read = isArticleRead(art.filename);
      articles.push_back(std::move(art));
    }
    if (articles.size() >= 150) break;
  }
  return articles;
}

bool NewsStore::isArticleSaved(const std::string& filename) const {
  const std::string path = std::string(SAVED_DIR) + "/" + filename;
  return Storage.exists(path.c_str());
}

bool NewsStore::saveArticle(const NewsArticle& article) const {
  const std::string path = std::string(SAVED_DIR) + "/" + article.filename;
  std::string body;
  body += "SOURCE: " + article.source + "\n";
  body += "CATEGORY: " + article.category + "\n";
  body += "TITLE: " + article.title + "\n";
  body += "DATE: " + article.pubDate + "\n";
  body += "LINK: " + article.link + "\n\n";
  body += article.summary;
  if (body.empty() || body.back() != '\n') body.push_back('\n');

  HalFile file = Storage.open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const size_t written = file.write(body.data(), body.size());
  file.close();
  return written == body.size();
}

bool NewsStore::moveArchiveToSaved(const NewsArticle& article) const {
  if (!saveArticle(article)) return false;
  const std::string archivePath = std::string(ARCHIVE_DIR) + "/" + article.filename;
  Storage.remove(archivePath.c_str());
  return true;
}

bool NewsStore::removeSavedArticle(const std::string& filename) const {
  const std::string path = std::string(SAVED_DIR) + "/" + filename;
  return Storage.remove(path.c_str());
}
