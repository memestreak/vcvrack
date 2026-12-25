// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// For the systems without a DragOut of their own. macOS has DragOutMac.mm.
#ifndef __APPLE__
#include "DragOut.hpp"

bool dragout::isSupported() { return false; }
bool dragout::start(const std::vector<std::string>& paths) { return false; }
#endif
