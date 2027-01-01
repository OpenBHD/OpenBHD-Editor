// Numeric entry belongs to the model panel, never to the mission inspector.
bool ModelViewer::numberEvent(const SDL_Event &e) {
  if (field < 0)
    return false;
  if (e.type == SDL_EVENT_TEXT_INPUT) {
    if (e.text.text)
      for (char c : std::string_view(e.text.text))
        if (number.size() < 8 && ((c >= '0' && c <= '9') || c == '.' || c == '-'))
          number += c;
    return true;
  }
  if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
      (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE)) {
    field = -1;
    status.clear();
    return e.type == SDL_EVENT_KEY_DOWN;
  }
  if (e.type != SDL_EVENT_KEY_DOWN)
    return false;
  if (e.key.key == SDLK_BACKSPACE && !number.empty())
    number.pop_back();
  if (e.key.key != SDLK_RETURN && e.key.key != SDLK_KP_ENTER)
    return true;
  double n = 0;
  auto result = std::from_chars(number.data(), number.data() + number.size(), n);
  if (result.ec != std::errc{} || result.ptr != number.data() + number.size() ||
      !std::isfinite(n) || std::abs(n) > 100000) {
    status = "Enter a number between -100000 and 100000.";
    return true;
  }
  if (field >= 14) {
    if (!editPart(field - 14, n))
      return true;
  } else if (field == 7 || field == 8) {
    int max = field == 7 ? 3600 : 60;
    if (n != std::floor(n) || n < 1 || n > max) {
      status = "Enter a whole number from 1 to " + to_string(max) + ".";
      return true;
    }
    if (field == 7 && !edit.keys.empty() && edit.keys.rbegin()->first > n) {
      status = "Move or delete keys past the new end first.";
      return true;
    }
    remember();
    (field == 7 ? edit.end : edit.fps) = int(n);
    seek(frame);
  } else if (field >= 9) {
    if (n < 0 || n > 100) {
      status = "Enter a percentage from 0 to 100.";
      return true;
    }
    remember();
    edit.material.at(field - 9) = n * .01;
  } else {
    if (field == 4 && (n < .05 || n > 20)) {
      status = "Enter a scale from 0.05 to 20.";
      return true;
    }
    if (edit.keys.size() >= 2048 && !edit.keys.count(frame)) {
      status = "Remove a key first.";
      return true;
    }
    auto pose = model::sample(edit, frame);
    pose.at(field) = n;
    remember();
    edit.keys[frame] = pose;
  }
  field = -1;
  status.clear();
  return true;
}
