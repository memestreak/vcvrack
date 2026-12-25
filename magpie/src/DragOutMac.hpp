// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// The parts of DragOutMac.mm that its test needs. Only for Objective-C++.

#import <AppKit/AppKit.h>
#include <string>
#include <vector>

/** What the system asks about a drag, and tells when it ends. The name is long
because all programs and plugins in a process share their class names. */
@interface MagpieUtilitiesDragSource : NSObject <NSDraggingSource> {
	NSView* view;
}
/** The view that had the mouse button pressed. */
- (void)setView:(NSView*)newView;
@end

namespace dragout {

/** One item for each file, side by side from `position` in the view. */
NSArray* makeItems(const std::vector<std::string>& paths, NSPoint position);

} // namespace dragout
