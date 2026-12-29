#pragma once

#include "activities/Activity.h"
#include "cards/CardStore.h"
#include "util/ButtonNavigator.h"

class CardsActivity final : public Activity {
  enum class ViewMode { LIST, DETAIL };

  ViewMode mode_ = ViewMode::LIST;
  int selectorIndex_ = 0;
  ButtonNavigator buttonNavigator_;

 public:
  explicit CardsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Cards", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void renderList();
  void renderDetail();
};
