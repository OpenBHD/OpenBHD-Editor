#pragma once
#include "platform.hpp"
struct Editor;
std::unique_ptr<AuxiliaryPane> makeCameraPane(Editor &, bool);
void openSceneWindow(Editor &, bool top);
