// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Drags files out of Rack's window into other programs. Rack has no such thing, so
// this asks the system. So far only macOS can do it.

#include <string>
#include <vector>

namespace dragout {

bool isSupported();
/** Starts dragging the files, which have to exist and to stay. Call it from
onDragMove(), with the left mouse button down. The system has the mouse from then
on, and Rack is told of the release when the files are dropped. */
bool start(const std::vector<std::string>& paths);

} // namespace dragout
