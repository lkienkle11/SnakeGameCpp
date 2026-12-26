#import <Cocoa/Cocoa.h>

extern "C" void snakeMacBringAppWindowsToFront() {
    @autoreleasepool {
        NSApplication* app = [NSApplication sharedApplication];
        [app unhide:nil];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        [app activateIgnoringOtherApps:YES];
#pragma clang diagnostic pop
        for (NSWindow* win in [app windows]) {
            if ([win isMiniaturized]) {
                [win deminiaturize:nil];
            }
            [win makeKeyAndOrderFront:nil];
            [win orderFrontRegardless];
        }
    }
}
