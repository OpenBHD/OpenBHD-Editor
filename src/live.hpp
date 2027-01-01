#pragma once
#include "platform.hpp"
#include <functional>
#include <memory>

// One request in flight. Only the SDL thread touches the editor or the frame.
class LivePipe final : public EventPump {
public:
  using Reply =
      std::function<std::string(const std::string &, const Canvas &, bool)>;
  LivePipe(Reply, std::function<void()>);
  ~LivePipe() override;
  void start() override;
  bool handle(const SDL_Event &, const Canvas &, bool busy) override;
  void stop() override;

private:
  struct State;
  std::unique_ptr<State> state;
};
