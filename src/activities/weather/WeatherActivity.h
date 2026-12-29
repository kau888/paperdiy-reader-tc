#pragma once

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

class WeatherActivity final : public Activity {
  enum class ViewMode { DAILY, HOURLY };

  ViewMode mode_ = ViewMode::DAILY;
  int hourOffset_ = 0;
  ButtonNavigator buttonNavigator_;

 public:
  explicit WeatherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Weather", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void renderDaily();
  void renderHourly();
};
