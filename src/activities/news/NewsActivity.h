#pragma once

#include <vector>

#include "activities/Activity.h"
#include "news/NewsStore.h"
#include "util/ButtonNavigator.h"

class NewsActivity final : public Activity {
  enum class ViewMode { MENU, LIST, READ, SOURCES, SELECT_ARCHIVE };

  ViewMode mode_ = ViewMode::MENU;
  NewsStore::Folder activeFolder_ = NewsStore::Folder::TODAY;
  int menuIndex_ = 0;
  int listIndex_ = 0;
  int sourceIndex_ = 0;
  int selectIndex_ = 0;
  std::vector<NewsArticle> articles_;
  std::vector<bool> selectedFlags_;
  std::string statusNote_;
  ButtonNavigator buttonNavigator_;

 public:
  explicit NewsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("News", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void openFolder(NewsStore::Folder folder);
  void openSelectArchive();
  void renderMenu();
  void renderList();
  void renderArticle();
  void renderSources();
  void renderSelectArchive();
};
