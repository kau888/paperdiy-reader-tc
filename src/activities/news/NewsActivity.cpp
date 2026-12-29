#include "NewsActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr const char* kMenuItems[7] = {
    "Today's News",
    "Saved Articles",
    "Archive (2 days)",
    "Archive Read",
    "Archive All",
    "Archive Selected",
    "Sources (Check / Uncheck)",
};
constexpr int kMenuCount = 7;
constexpr int kSelectActionCount = 4;
}  // namespace

void NewsActivity::onEnter() {
  Activity::onEnter();
  NEWS_STORE.loadConfig();
  mode_ = ViewMode::MENU;
  menuIndex_ = 0;
  listIndex_ = 0;
  sourceIndex_ = 0;
  selectIndex_ = 0;
  selectedFlags_.clear();
  statusNote_.clear();
  requestUpdate();
}

void NewsActivity::openFolder(NewsStore::Folder folder) {
  activeFolder_ = folder;
  articles_ = NEWS_STORE.listArticles(folder);
  listIndex_ = 0;
  statusNote_.clear();
  mode_ = ViewMode::LIST;
  requestUpdate();
}

void NewsActivity::openSelectArchive() {
  articles_ = NEWS_STORE.listArticles(NewsStore::Folder::TODAY);
  selectedFlags_.assign(articles_.size(), false);
  selectIndex_ = 0;
  statusNote_.clear();
  mode_ = ViewMode::SELECT_ARCHIVE;
  requestUpdate();
}

void NewsActivity::loop() {
  if (mode_ == ViewMode::MENU) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      onGoHome();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      if (menuIndex_ == 0) {
        openFolder(NewsStore::Folder::TODAY);
      } else if (menuIndex_ == 1) {
        openFolder(NewsStore::Folder::SAVED);
      } else if (menuIndex_ == 2) {
        openFolder(NewsStore::Folder::ARCHIVE);
      } else if (menuIndex_ == 3) {
        const int moved = NEWS_STORE.archiveReadArticles();
        char buf[48];
        std::snprintf(buf, sizeof(buf), "Archived %d read", moved);
        statusNote_ = buf;
        requestUpdate();
      } else if (menuIndex_ == 4) {
        const int moved = NEWS_STORE.archiveAllArticles();
        char buf[48];
        std::snprintf(buf, sizeof(buf), "Archived %d items", moved);
        statusNote_ = buf;
        requestUpdate();
      } else if (menuIndex_ == 5) {
        openSelectArchive();
      } else {
        mode_ = ViewMode::SOURCES;
        sourceIndex_ = 0;
        statusNote_.clear();
        requestUpdate();
      }
      return;
    }
    buttonNavigator_.onNext([this] {
      menuIndex_ = (menuIndex_ + 1) % kMenuCount;
      statusNote_.clear();
      requestUpdate();
    });
    buttonNavigator_.onPrevious([this] {
      menuIndex_ = (menuIndex_ + kMenuCount - 1) % kMenuCount;
      statusNote_.clear();
      requestUpdate();
    });
    return;
  }

  if (mode_ == ViewMode::SELECT_ARCHIVE) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      mode_ = ViewMode::MENU;
      statusNote_.clear();
      requestUpdate();
      return;
    }
    const int articleCount = static_cast<int>(articles_.size());
    const int totalRows = kSelectActionCount + articleCount;
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      if (selectIndex_ == 0) {
        std::vector<std::string> toArchive;
        for (int i = 0; i < articleCount && i < static_cast<int>(selectedFlags_.size()); ++i) {
          if (selectedFlags_[i]) {
            toArchive.push_back(articles_[i].filename);
          }
        }
        const int moved = NEWS_STORE.archiveArticles(toArchive);
        char buf[48];
        std::snprintf(buf, sizeof(buf), "Archived %d items", moved);
        statusNote_ = buf;
        mode_ = ViewMode::MENU;
        requestUpdate();
      } else if (selectIndex_ == 1) {
        selectedFlags_.assign(articles_.size(), true);
        requestUpdate();
      } else if (selectIndex_ == 2) {
        for (size_t i = 0; i < selectedFlags_.size(); ++i) {
          selectedFlags_[i] = !selectedFlags_[i];
        }
        requestUpdate();
      } else if (selectIndex_ == 3) {
        selectedFlags_.assign(articles_.size(), false);
        requestUpdate();
      } else {
        const int idx = selectIndex_ - kSelectActionCount;
        if (idx >= 0 && idx < static_cast<int>(selectedFlags_.size())) {
          selectedFlags_[idx] = !selectedFlags_[idx];
          requestUpdate();
        }
      }
      return;
    }
    buttonNavigator_.onNext([this, totalRows] {
      selectIndex_ = (selectIndex_ + 1) % totalRows;
      requestUpdate();
    });
    buttonNavigator_.onPrevious([this, totalRows] {
      selectIndex_ = (selectIndex_ - 1 + totalRows) % totalRows;
      requestUpdate();
    });
    return;
  }

  if (mode_ == ViewMode::SOURCES) {
    auto& srcs = NEWS_STORE.sources();
    const int count = static_cast<int>(srcs.size());
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      NEWS_STORE.saveConfig();
      mode_ = ViewMode::MENU;
      requestUpdate();
      return;
    }
    if (count > 0 && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      srcs[sourceIndex_].enabled = !srcs[sourceIndex_].enabled;
      NEWS_STORE.saveConfig();
      requestUpdate();
      return;
    }
    if (count > 0) {
      buttonNavigator_.onNext([this, count] {
        sourceIndex_ = (sourceIndex_ + 1) % count;
        requestUpdate();
      });
      buttonNavigator_.onPrevious([this, count] {
        sourceIndex_ = (sourceIndex_ - 1 + count) % count;
        requestUpdate();
      });
    }
    return;
  }

  if (mode_ == ViewMode::LIST) {
    const int count = static_cast<int>(articles_.size());
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      mode_ = ViewMode::MENU;
      statusNote_.clear();
      requestUpdate();
      return;
    }
    if (count > 0 && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      // Opening the article marks it as read so sync auto-archives only read items.
      NEWS_STORE.markArticleRead(articles_[listIndex_].filename);
      articles_[listIndex_].read = true;
      statusNote_.clear();
      mode_ = ViewMode::READ;
      requestUpdate();
      return;
    }
    if (count > 0) {
      buttonNavigator_.onNext([this, count] {
        listIndex_ = (listIndex_ + 1) % count;
        requestUpdate();
      });
      buttonNavigator_.onPrevious([this, count] {
        listIndex_ = (listIndex_ - 1 + count) % count;
        requestUpdate();
      });
    }
    return;
  }

  // ViewMode::READ
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (activeFolder_ == NewsStore::Folder::SAVED || activeFolder_ == NewsStore::Folder::ARCHIVE) {
      articles_ = NEWS_STORE.listArticles(activeFolder_);
      if (listIndex_ >= static_cast<int>(articles_.size())) {
        listIndex_ = std::max(0, static_cast<int>(articles_.size()) - 1);
      }
    }
    mode_ = ViewMode::LIST;
    statusNote_.clear();
    requestUpdate();
    return;
  }
  if (listIndex_ >= 0 && listIndex_ < static_cast<int>(articles_.size())) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      const auto& art = articles_[listIndex_];
      if (activeFolder_ == NewsStore::Folder::ARCHIVE) {
        if (NEWS_STORE.moveArchiveToSaved(art)) {
          articles_.erase(articles_.begin() + listIndex_);
          if (articles_.empty()) {
            listIndex_ = 0;
            mode_ = ViewMode::LIST;
          } else if (listIndex_ >= static_cast<int>(articles_.size())) {
            listIndex_ = static_cast<int>(articles_.size()) - 1;
          }
          statusNote_ = "Moved to Saved";
        } else {
          statusNote_ = "Save failed";
        }
      } else if (NEWS_STORE.isArticleSaved(art.filename)) {
        NEWS_STORE.removeSavedArticle(art.filename);
        statusNote_ = "Removed from Saved";
      } else {
        NEWS_STORE.saveArticle(art);
        statusNote_ = "Saved permanently";
      }
      requestUpdate();
      return;
    }
    const int count = static_cast<int>(articles_.size());
    buttonNavigator_.onNext([this, count] {
      listIndex_ = (listIndex_ + 1) % count;
      NEWS_STORE.markArticleRead(articles_[listIndex_].filename);
      articles_[listIndex_].read = true;
      statusNote_.clear();
      requestUpdate();
    });
    buttonNavigator_.onPrevious([this, count] {
      listIndex_ = (listIndex_ - 1 + count) % count;
      NEWS_STORE.markArticleRead(articles_[listIndex_].filename);
      articles_[listIndex_].read = true;
      statusNote_.clear();
      requestUpdate();
    });
  }
}

void NewsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  switch (mode_) {
    case ViewMode::MENU:
      renderMenu();
      break;
    case ViewMode::LIST:
      renderList();
      break;
    case ViewMode::READ:
      renderArticle();
      break;
    case ViewMode::SOURCES:
      renderSources();
      break;
    case ViewMode::SELECT_ARCHIVE:
      renderSelectArchive();
      break;
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void NewsActivity::renderMenu() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, "News (Offline)");

  int enabledCount = 0;
  for (const auto& s : NEWS_STORE.sources()) {
    if (s.enabled) ++enabledCount;
  }

  const int pad = 18;
  const int rowH = 60;
  int y = metrics.topPadding + metrics.headerHeight + 20;
  for (int i = 0; i < kMenuCount; ++i) {
    const bool selected = (i == menuIndex_);
    if (selected) {
      renderer.fillRect(pad, y, pageW - pad * 2, rowH - 8, true);
    } else {
      renderer.drawRect(pad, y, pageW - pad * 2, rowH - 8, true);
    }
    const bool ink = !selected;
    std::string label = kMenuItems[i];
    if (i == 6) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), " (%d/%zu on)", enabledCount, NEWS_STORE.sources().size());
      label += buf;
    }
    const int textY = y + (rowH - 8 - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
    renderer.drawText(UI_12_FONT_ID, pad + 16, textY, label.c_str(), ink, EpdFontFamily::BOLD);
    y += rowH;
  }

  if (!statusNote_.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, pageH - metrics.buttonHintsHeight - 62, statusNote_.c_str(), true,
                              EpdFontFamily::BOLD);
  }

  char noteBuf[96];
  std::snprintf(noteBuf, sizeof(noteBuf), "Auto-sync on USB: %s (%02d:%02d)  ·  Archive: %d days",
                NEWS_STORE.autoSyncOnUsb() ? "ON" : "OFF", NEWS_STORE.autoSyncHour(), NEWS_STORE.autoSyncMinute(),
                NEWS_STORE.archiveDays());
  renderer.drawCenteredText(SMALL_FONT_ID, pageH - metrics.buttonHintsHeight - 32, noteBuf, true);

  const auto labels = mappedInput.mapLabels("Home", "Select", "Up", "Down");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void NewsActivity::renderList() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  const char* title = (activeFolder_ == NewsStore::Folder::TODAY)
                          ? "Today's News"
                          : (activeFolder_ == NewsStore::Folder::SAVED ? "Saved Articles" : "Archive (2 days)");
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, title);

  if (articles_.empty()) {
    renderer.drawCenteredText(UI_12_FONT_ID, pageH / 2 - 20, "No articles yet", true, EpdFontFamily::BOLD);
    const char* hint = (activeFolder_ == NewsStore::Folder::TODAY)
                           ? "Run Sync Now from the Launcher"
                           : "Empty folder";
    renderer.drawCenteredText(UI_10_FONT_ID, pageH / 2 + 16, hint, true);
    const auto labels = mappedInput.mapLabels("Back", "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    return;
  }

  const int pad = 12;
  const int contentTop = metrics.topPadding + metrics.headerHeight + 12;
  const int contentH = pageH - contentTop - metrics.buttonHintsHeight - 8;
  const int rowH = 74;
  const int maxVis = std::max(1, contentH / rowH);
  int startIdx = (listIndex_ >= maxVis) ? (listIndex_ - maxVis + 1) : 0;

  for (int row = 0; row < maxVis && (startIdx + row) < static_cast<int>(articles_.size()); ++row) {
    const int idx = startIdx + row;
    const auto& art = articles_[idx];
    const int y = contentTop + row * rowH;
    const bool selected = (idx == listIndex_);
    const bool saved = NEWS_STORE.isArticleSaved(art.filename);

    if (selected) {
      renderer.fillRect(pad, y, pageW - pad * 2, rowH - 6, true);
    } else {
      renderer.drawRect(pad, y, pageW - pad * 2, rowH - 6, true);
    }
    const bool ink = !selected;
    const std::string heading = (saved ? "★ " : "") + art.title;
    const Rect titleBounds{pad + 10, y + 6, pageW - pad * 2 - 20, renderer.getLineHeight(UI_10_FONT_ID) + 4};
    UITheme::drawCenteredWrappedText(renderer, titleBounds, UI_10_FONT_ID, heading.c_str(), 1, ink,
                                     art.read ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD,
                                     UITheme::TextVerticalAlignment::TOP);

    const std::string meta = art.source + " · " + art.category;
    renderer.drawText(SMALL_FONT_ID, pad + 10, y + rowH - 30, meta.c_str(), ink);
  }

  const auto labels = mappedInput.mapLabels("Back", "Read", "Up", "Down");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void NewsActivity::renderArticle() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  if (listIndex_ < 0 || listIndex_ >= static_cast<int>(articles_.size())) {
    mode_ = ViewMode::LIST;
    renderList();
    return;
  }

  const auto& art = articles_[listIndex_];
  const bool saved = NEWS_STORE.isArticleSaved(art.filename);

  char headerBuf[64];
  std::snprintf(headerBuf, sizeof(headerBuf), "%s  (%d/%zu)", art.source.c_str(), listIndex_ + 1, articles_.size());
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, headerBuf);

  const int pad = 18;
  const int contentW = pageW - pad * 2;
  const int line10 = renderer.getLineHeight(UI_10_FONT_ID);
  const int line12 = renderer.getLineHeight(UI_12_FONT_ID);
  int y = metrics.topPadding + metrics.headerHeight + 18;

  const Rect titleBounds{pad, y, contentW, line12 * 3 + 6};
  UITheme::drawCenteredWrappedText(renderer, titleBounds, UI_12_FONT_ID, art.title.c_str(), 3, true,
                                   EpdFontFamily::BOLD, UITheme::TextVerticalAlignment::TOP);
  y += line12 * 3 + 10;

  std::string meta = art.category;
  if (!art.pubDate.empty()) meta += " · " + art.pubDate;
  if (saved) meta += "  [SAVED]";
  renderer.drawText(SMALL_FONT_ID, pad, y, meta.c_str(), true);
  y += renderer.getLineHeight(SMALL_FONT_ID) + 12;

  renderer.drawLine(pad, y, pageW - pad, y, true);
  y += 14;

  const int bodyMaxY = pageH - metrics.buttonHintsHeight - 40;
  const int maxLines = std::max(4, (bodyMaxY - y) / line10);
  const Rect bodyBounds{pad, y, contentW, bodyMaxY - y};
  UITheme::drawCenteredWrappedText(renderer, bodyBounds, UI_10_FONT_ID, art.summary.c_str(), maxLines, true,
                                   EpdFontFamily::REGULAR, UITheme::TextVerticalAlignment::TOP);

  if (!statusNote_.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, pageH - metrics.buttonHintsHeight - 30, statusNote_.c_str(), true,
                              EpdFontFamily::BOLD);
  }

  const auto labels = mappedInput.mapLabels("List", saved ? "Unsave" : "Save", "Prev", "Next");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void NewsActivity::renderSources() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  const auto& srcs = NEWS_STORE.sources();
  char headerBuf[48];
  std::snprintf(headerBuf, sizeof(headerBuf), "News Sources (%zu)", srcs.size());
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, headerBuf);
  const int pad = 12;
  const int contentTop = metrics.topPadding + metrics.headerHeight + 10;
  const int contentH = pageH - contentTop - metrics.buttonHintsHeight - 8;
  const int rowH = 54;
  const int maxVis = std::max(1, contentH / rowH);
  int startIdx = (sourceIndex_ >= maxVis) ? (sourceIndex_ - maxVis + 1) : 0;

  for (int row = 0; row < maxVis && (startIdx + row) < static_cast<int>(srcs.size()); ++row) {
    const int idx = startIdx + row;
    const auto& s = srcs[idx];
    const int y = contentTop + row * rowH;
    const bool selected = (idx == sourceIndex_);

    if (selected) {
      renderer.fillRect(pad, y, pageW - pad * 2, rowH - 5, true);
    } else {
      renderer.drawRect(pad, y, pageW - pad * 2, rowH - 5, true);
    }
    const bool ink = !selected;
    const std::string line = std::string(s.enabled ? "[x] " : "[ ] ") + s.name;
    const int textY = y + (rowH - 5 - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
    renderer.drawText(UI_10_FONT_ID, pad + 10, textY, line.c_str(), ink,
                      s.enabled ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);

    const int cw = renderer.getTextWidth(SMALL_FONT_ID, s.category.c_str());
    renderer.drawText(SMALL_FONT_ID, pageW - pad - 10 - cw, textY + 2, s.category.c_str(), ink);
  }

  const auto labels = mappedInput.mapLabels("Done", "Toggle", "Up", "Down");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void NewsActivity::renderSelectArchive() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  int markedCount = 0;
  for (bool flag : selectedFlags_) {
    if (flag) ++markedCount;
  }

  char headerBuf[64];
  std::snprintf(headerBuf, sizeof(headerBuf), "Archive Selected (%d/%zu)", markedCount, articles_.size());
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, headerBuf);

  const int articleCount = static_cast<int>(articles_.size());
  const int totalRows = kSelectActionCount + articleCount;

  const int pad = 12;
  const int contentTop = metrics.topPadding + metrics.headerHeight + 10;
  const int contentH = pageH - contentTop - metrics.buttonHintsHeight - 8;
  const int rowH = 54;
  const int maxVis = std::max(1, contentH / rowH);
  int startIdx = (selectIndex_ >= maxVis) ? (selectIndex_ - maxVis + 1) : 0;

  char archiveLabel[48];
  std::snprintf(archiveLabel, sizeof(archiveLabel), "Archive Marked (%d)", markedCount);
  const char* actionLabels[kSelectActionCount] = {
      archiveLabel,
      "Mark All",
      "Invert Selection",
      "Unmark All",
  };

  for (int row = 0; row < maxVis && (startIdx + row) < totalRows; ++row) {
    const int idx = startIdx + row;
    const int y = contentTop + row * rowH;
    const bool selected = (idx == selectIndex_);

    if (selected) {
      renderer.fillRect(pad, y, pageW - pad * 2, rowH - 5, true);
    } else {
      renderer.drawRect(pad, y, pageW - pad * 2, rowH - 5, true);
    }
    const bool ink = !selected;

    if (idx < kSelectActionCount) {
      const int textY = y + (rowH - 5 - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
      renderer.drawText(UI_10_FONT_ID, pad + 12, textY, actionLabels[idx], ink, EpdFontFamily::BOLD);
    } else {
      const int aIdx = idx - kSelectActionCount;
      const auto& art = articles_[aIdx];
      const bool checked = (aIdx < static_cast<int>(selectedFlags_.size())) && selectedFlags_[aIdx];
      const std::string line = std::string(checked ? "[x] " : "[ ] ") + art.title;
      const Rect titleBounds{pad + 10, y + 4, pageW - pad * 2 - 20, renderer.getLineHeight(UI_10_FONT_ID) + 2};
      UITheme::drawCenteredWrappedText(renderer, titleBounds, UI_10_FONT_ID, line.c_str(), 1, ink,
                                       checked ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR,
                                       UITheme::TextVerticalAlignment::TOP);
      renderer.drawText(SMALL_FONT_ID, pad + 10, y + rowH - 24, art.source.c_str(), ink);
    }
  }

  if (articles_.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, contentTop + kSelectActionCount * rowH + 36, "No articles in Today's News",
                              true);
  }

  const auto labels = mappedInput.mapLabels("Back", selectIndex_ < kSelectActionCount ? "Run" : "Toggle", "Up", "Down");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
