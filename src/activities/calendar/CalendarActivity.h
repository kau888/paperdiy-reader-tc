#pragma once

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

class CalendarActivity final : public Activity {
  enum class ViewMode { MONTH, DETAIL };

  ViewMode mode_ = ViewMode::MONTH;
  int year_ = 2026;
  int month_ = 12;
  int day_ = 28;
  int todayYear_ = 0;
  int todayMonth_ = 0;
  int todayDay_ = 0;
  bool clockSynced_ = false;
  ButtonNavigator buttonNavigator_;

 public:
  explicit CalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Calendar", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void shiftDay(int delta);
  void renderMonthView();
  void renderDetailView();
};
