// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// What other programs get from a drag, and what Rack gets at its end. No window
// shows, and no drag starts.
#include "DragOut.hpp"
#include "DragOutMac.hpp"
#include "check.hpp"

@interface TestView : NSView {
@public
	int releases;
}
@end
@implementation TestView
- (void)mouseUp:(NSEvent*)event {
	CHECK([event type] == NSEventTypeLeftMouseUp && [event window] == [self window]);
	releases++;
}
@end

int main() {
	@autoreleasepool {
		[NSApplication sharedApplication];
		CHECK(dragout::isSupported() && !dragout::start({"/tmp/a.wav"})); // no button is down

		std::vector<std::string> paths = {"/tmp/größe-1-1.wav", "/tmp/low tom-1-v-2.wav"};
		NSArray* items = dragout::makeItems(paths, NSMakePoint(50, 60));
		CHECK([items count] == 2);
		NSMutableArray* writers = [NSMutableArray array];
		for (NSDraggingItem* item in items) [writers addObject:[item item]];

		// Both ways of asking for files: the one of today, and the one that older
		// programs use.
		NSPasteboard* board = [NSPasteboard pasteboardWithUniqueName];
		[board clearContents];
		CHECK([board writeObjects:writers]);
		NSArray* urls = [board readObjectsForClasses:@[[NSURL class]] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
		CHECK([urls count] == 2);
		// The system may write an umlaut as two characters, so these compare as text.
		for (size_t i = 0; i < paths.size(); i++) CHECK([[[urls objectAtIndex:i] path] compare:[NSString stringWithUTF8String:paths[i].c_str()]] == NSOrderedSame);
		NSArray* names = [board propertyListForType:@"NSFilenamesPboardType"];
		CHECK([names count] >= 1 && [[names objectAtIndex:0] compare:@"/tmp/größe-1-1.wav"] == NSOrderedSame);
		printf("  the older type has %d of 2 files\n", (int) [names count]);
		[board releaseGlobally];

		// The end of a drag is one release, for the view that had the button pressed.
		NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 100, 100) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
		TestView* view = [[[TestView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)] autorelease];
		[window setContentView:view];
		MagpieUtilitiesDragSource* source = [[[MagpieUtilitiesDragSource alloc] init] autorelease];
		NSDraggingSession* none = nil;
		CHECK(!([source draggingSession:none sourceOperationMaskForDraggingContext:NSDraggingContextOutsideApplication] & (NSDragOperationMove | NSDragOperationDelete)));
		[source setView:view];
		for (int i = 0; i < 2; i++) [source draggingSession:none endedAtPoint:NSZeroPoint operation:NSDragOperationCopy];
		CHECK(view->releases == 1);
		// Its window has closed.
		[source setView:view];
		[[view retain] autorelease];
		[window setContentView:nil];
		[source draggingSession:none endedAtPoint:NSZeroPoint operation:NSDragOperationNone];
		CHECK(view->releases == 1);
	}
	printf("drag out: %d checks passed\n", checks);
}
