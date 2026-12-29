#pragma once

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include "news/RssParser.h"

struct NewsSource {
  std::string name;
  std::string category;
  std::string url;
  bool enabled = false;
};

struct NewsArticle {
  std::string filename;  // e.g. "1798500000_a1b2c3d4.txt"
  std::string source;
  std::string category;
  std::string title;
  std::string pubDate;
  std::string link;
  std::string summary;
  int64_t savedEpoch = 0;
};

class NewsStore {
 public:
  static constexpr const char* CONFIG_PATH = "/.crosspoint/news.json";
  static constexpr const char* ROOT_DIR = "/.crosspoint/news";
  static constexpr const char* TODAY_DIR = "/.crosspoint/news/today";
  static constexpr const char* ARCHIVE_DIR = "/.crosspoint/news/archive";
  static constexpr const char* SAVED_DIR = "/.crosspoint/news/saved";
  static constexpr int CURRENT_SCHEMA_VERSION = 2;

  enum class Folder { TODAY, SAVED, ARCHIVE };

  bool loadConfig();
  bool saveConfig() const;

  void ensureDirs();

  // Move all articles from today/ into archive/, then delete archive/ files older than archiveDays_.
  void rotateAndPruneArchive(int64_t nowEpoch);

  // Compute stable 8-hex-char article hash (independent of list order or fetch timestamp).
  static std::string computeArticleHash(const NewsSource& src, const RssItem& item);

  // Extract 8-hex-char hash from "<epoch>_<hash>.txt", or empty if format doesn't match.
  static std::string extractHashFromFilename(const std::string& filename);

  // Collect all article hashes currently present in today/, saved/, and archive/.
  std::unordered_set<std::string> collectExistingHashes() const;

  // Save a fetched article into today/ unless its hash is already in `knownHashes`.
  // When written, inserts the hash into `knownHashes` so duplicates in the same sync are skipped.
  // Sets *skippedDuplicate = true (if non-null) when skipped because a copy already exists.
  bool writeTodayArticle(const NewsSource& src, const RssItem& item, int64_t nowEpoch,
                         std::unordered_set<std::string>& knownHashes, bool* skippedDuplicate = nullptr);

  // List articles in a folder (newest first).
  std::vector<NewsArticle> listArticles(Folder folder) const;

  // Toggle saved state: copies today/archive article to saved/, or removes from saved/.
  bool saveArticle(const NewsArticle& article) const;
  bool removeSavedArticle(const std::string& filename) const;
  bool isArticleSaved(const std::string& filename) const;

  std::vector<NewsSource>& sources() { return sources_; }
  const std::vector<NewsSource>& sources() const { return sources_; }

  bool autoSyncOnUsb() const { return autoSyncOnUsb_; }
  int autoSyncHour() const { return autoSyncHour_; }
  int autoSyncMinute() const { return autoSyncMinute_; }
  int maxItemsPerFeed() const { return maxItemsPerFeed_; }
  int archiveDays() const { return archiveDays_; }

 private:
  void populateDefaultSources();
  void collectHashesInDir(const char* dirPath, std::unordered_set<std::string>& out) const;
  static const char* folderPath(Folder folder);
  static bool readArticleFile(const std::string& fullPath, const std::string& filename, NewsArticle& out);
  static uint32_t fnv1a(const std::string& s);

  std::vector<NewsSource> sources_;
  bool autoSyncOnUsb_ = true;
  int autoSyncHour_ = 7;
  int autoSyncMinute_ = 30;
  int maxItemsPerFeed_ = 10;
  int archiveDays_ = 2;
};

extern NewsStore NEWS_STORE;
