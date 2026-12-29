#pragma once

#include <string>

#include "activities/Activity.h"
#include "sync/PaperDiySync.h"

class SyncActivity final : public Activity {
  enum class State { RUNNING, DONE };

  State state_ = State::RUNNING;
  std::string statusLine_ = "Starting sync...";
  SyncReport report_;
  bool started_ = false;
  unsigned long doneAtMs_ = 0;

 public:
  explicit SyncActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Sync", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state_ == State::RUNNING; }
};
