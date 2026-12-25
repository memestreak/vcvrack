// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "DragOutMac.hpp"
#include "DragOut.hpp"

/** Without reference counting by the compiler, as Rack's build flags have it. */
static NSEvent* makeMouseEvent(NSEventType type, NSWindow* window) {
	return [NSEvent mouseEventWithType:type location:[window mouseLocationOutsideOfEventStream] modifierFlags:0
		timestamp:[[NSProcessInfo processInfo] systemUptime] windowNumber:[window windowNumber] context:nil eventNumber:0 clickCount:1 pressure:0];
}

@implementation MagpieUtilitiesDragSource

- (void)setView:(NSView*)newView {
	[newView retain];
	[view release];
	view = newView;
}

- (void)dealloc {
	[view release];
	[super dealloc];
}

- (NSDragOperation)draggingSession:(NSDraggingSession*)session sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
	// Never a move, which would take the file out of the library. A generic drop is
	// what programs that use the file where it is ask for.
	return NSDragOperationCopy | NSDragOperationLink | NSDragOperationGeneric;
}

- (BOOL)ignoreModifierKeysForDraggingSession:(NSDraggingSession*)session {
	return YES; // Shift may still be down, and means something else here
}

- (void)draggingSession:(NSDraggingSession*)session endedAtPoint:(NSPoint)point operation:(NSDragOperation)operation {
	// The drag took the release of the button, so Rack would think that it's still
	// down. A window that has closed meanwhile has no use for it.
	NSView* pressed = [view autorelease];
	view = nil;
	if ([pressed window]) [pressed mouseUp:makeMouseEvent(NSEventTypeLeftMouseUp, [pressed window])];
}

@end

NSArray* dragout::makeItems(const std::vector<std::string>& paths, NSPoint position) {
	const CGFloat SIZE = 32, STEP = 6;
	NSMutableArray* items = [NSMutableArray array];
	for (const std::string& path : paths) {
		NSString* name = [NSString stringWithUTF8String:path.c_str()];
		if (!name) continue;
		NSDraggingItem* item = [[[NSDraggingItem alloc] initWithPasteboardWriter:[NSURL fileURLWithPath:name isDirectory:NO]] autorelease];
		CGFloat offset = STEP * [items count];
		[item setDraggingFrame:NSMakeRect(position.x - SIZE / 2 + offset, position.y - SIZE / 2 - offset, SIZE, SIZE)
			contents:[[NSWorkspace sharedWorkspace] iconForFile:name]];
		[items addObject:item];
	}
	return items;
}

bool dragout::isSupported() { return true; }

bool dragout::start(const std::vector<std::string>& paths) {
	@autoreleasepool {
		// The event names the window, also when Rack is a plugin in another program.
		NSEvent* event = [NSApp currentEvent];
		NSWindow* window = [event window];
		if (!window) window = [NSApp windowWithWindowNumber:[NSWindow windowNumberAtPoint:[NSEvent mouseLocation] belowWindowWithWindowNumber:0]];
		if (!window || !([NSEvent pressedMouseButtons] & 1)) return false;
		if ([event window] != window || ([event type] != NSEventTypeLeftMouseDragged && [event type] != NSEventTypeLeftMouseDown))
			event = makeMouseEvent(NSEventTypeLeftMouseDragged, window);

		NSView* content = [window contentView];
		NSView* view = [content hitTest:[[content superview] convertPoint:[event locationInWindow] fromView:nil]];
		if (!view) view = content;
		NSArray* items = makeItems(paths, [view convertPoint:[event locationInWindow] fromView:nil]);
		if (![items count]) return false;

		// There is only one mouse, so one source is enough. It stays for good.
		static MagpieUtilitiesDragSource* source = [[MagpieUtilitiesDragSource alloc] init];
		[source setView:view];
		NSDraggingSession* session = [view beginDraggingSessionWithItems:items event:event source:source];
		[session setAnimatesToStartingPositionsOnCancelOrFail:YES];
		return session != nil;
	}
}
