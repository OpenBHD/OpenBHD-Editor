#include "live.hpp"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <poll.h>
#include <unistd.h>
#endif
struct LivePipe::State {
  Reply reply;
  std::function<void()> disconnected;
  SDL_Thread *worker = nullptr;
  Uint32 event = 0;
  std::mutex lock;
  std::condition_variable ready;
  bool pending = false, done = false;
  std::atomic<bool> closing{false};
  std::string line, response;
#ifdef _WIN32
  HANDLE thread = nullptr;
  bool transfer(bool output, char *buffer, size_t &size) {
    DWORD count = 0;
    BOOL ok = output ? WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), buffer, DWORD(size),
                                 &count, nullptr)
                     : ReadFile(GetStdHandle(STD_INPUT_HANDLE), buffer, DWORD(size),
                                &count, nullptr);
    size = count;
    return ok && count;
  }
#else
  int wake[2] = {-1, -1};
  bool transfer(bool output, char *buffer, size_t &size) {
    pollfd fds[] = {
        {wake[0], POLLIN, 0},
        {output ? STDOUT_FILENO : STDIN_FILENO, short(output ? POLLOUT : POLLIN), 0}};
    for (;;) {
      int n = poll(fds, 2, -1);
      if (n < 0 && errno == EINTR)
        continue;
      if (n < 1 || fds[0].revents || closing)
        return false;
      // Limit pipe writes to PIPE_BUF so shutdown can interrupt a stalled
      // client.
      auto count = output ? write(STDOUT_FILENO, buffer, std::min<size_t>(size, 4096))
                          : read(STDIN_FILENO, buffer, size);
      if (count < 0 && (errno == EINTR || errno == EAGAIN))
        continue;
      if (count <= 0)
        return false;
      size = size_t(count);
      return true;
    }
  }
#endif
  bool post(int code) {
    SDL_Event request{};
    request.type = event;
    request.user.code = code;
    return SDL_PushEvent(&request);
  }
  bool transact() {
    {
      std::lock_guard<std::mutex> guard(lock);
      pending = true;
    }
    if (!post(0))
      return false;
    std::unique_lock<std::mutex> guard(lock);
    ready.wait(guard, [this] { return done || closing; });
    if (closing)
      return false;
    done = false;
    guard.unlock();
    if (!response.empty()) {
      response += '\n';
      for (size_t offset = 0; offset < response.size();) {
        size_t n = response.size() - offset;
        if (closing || !transfer(true, response.data() + offset, n))
          return false;
        offset += n;
      }
    }
    line.clear();
    return true;
  }
  void readLoop() {
#ifndef _WIN32
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &mask, nullptr);
#endif
    char data[4096];
    while (!closing) {
      size_t count = sizeof data;
      if (!transfer(false, data, count))
        break;
      for (size_t i = 0; i < count; ++i) {
        if (data[i] == '\n') {
          if (!transact())
            return;
        } else if (line.size() >= 65536 || data[i] == '\0')
          return;
        else
          line += data[i];
      }
    }
  }
  static int SDLCALL run(void *data) {
    auto &s = *static_cast<State *>(data);
#ifdef _WIN32
    HANDLE handle = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                         &handle, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
      s.post(1);
      return 1;
    }
    {
      std::lock_guard<std::mutex> guard(s.lock);
      s.thread = handle;
    }
#endif
    try {
      s.readLoop();
    } catch (...) {
    }
    if (!s.closing)
      s.post(1);
    return 0;
  }
};
LivePipe::LivePipe(Reply reply, std::function<void()> disconnect) : state(new State) {
  state->reply = std::move(reply);
  state->disconnected = std::move(disconnect);
}
LivePipe::~LivePipe() { stop(); }
void LivePipe::start() {
  auto &s = *state;
  if (s.worker || s.closing)
    throw std::runtime_error("This live session was already started or closed");
  s.event = SDL_RegisterEvents(1);
  if (!s.event)
    throw std::runtime_error("No available editor event");
#ifndef _WIN32
  if (pipe(s.wake))
    throw std::runtime_error("Cannot create editor signal pipe");
#endif
  s.worker = SDL_CreateThread(State::run, "Editor MCP", &s);
  if (!s.worker)
    throw std::runtime_error("Cannot start editor MCP");
}
bool LivePipe::handle(const SDL_Event &e, const Canvas &frame, bool busy) {
  auto &s = *state;
  if (e.type != s.event)
    return false;
  if (s.closing)
    return true;
  if (e.user.code) {
    s.disconnected();
    return true;
  }
  std::lock_guard<std::mutex> guard(s.lock);
  if (!s.pending || s.closing)
    return true;
  s.pending = false;
  try {
    s.response = s.reply(s.line, frame, busy);
  } catch (...) {
    s.response =
        R"({"jsonrpc":"2.0","id":null,"error":{"code":-32603,"message":"Editor request failed"}})";
  }
  s.done = true;
  s.ready.notify_one();
  return true;
}
void LivePipe::stop() {
  auto &s = *state;
  if (s.closing.exchange(true))
    return;
  {
    std::lock_guard<std::mutex> guard(s.lock);
    s.ready.notify_one();
  }
#ifdef _WIN32
  for (;;) {
    HANDLE handle;
    {
      std::lock_guard<std::mutex> guard(s.lock);
      handle = s.thread;
    }
    if (!handle || WaitForSingleObject(handle, 5) == WAIT_OBJECT_0)
      break;
    CancelSynchronousIo(handle);
  }
#else
  if (s.wake[1] >= 0)
    close(s.wake[1]);
#endif
  if (s.worker)
    SDL_WaitThread(s.worker, nullptr);
#ifdef _WIN32
  if (s.thread)
    CloseHandle(s.thread);
#else
  if (s.wake[0] >= 0)
    close(s.wake[0]);
#endif
}
