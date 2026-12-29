#pragma once

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

class LauncherActivity final : public Activity {
  int selectorIndex_ = 0;
  ButtonNavigator buttonNavigator_;
  std::string statusBanner_;

 public:
  explicit LauncherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                            HomeMenuItem initialItem = HomeMenuItem::NONE);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }

 private:
  void activateSelected();
};
