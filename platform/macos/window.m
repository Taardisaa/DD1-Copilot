#import <Cocoa/Cocoa.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
static void fail(NSString *message) {
    fprintf(stderr,"%s\n",message.UTF8String);
    exit(1);
}
static BOOL gameAtPoint(CGPoint point, CGWindowID target, pid_t gamePID) {
    AXUIElementRef system = AXUIElementCreateSystemWide(), hit = NULL;
    AXError result = AXUIElementCopyElementAtPosition(system, point.x, point.y, &hit);
    CFRelease(system);
    if (result == kAXErrorSuccess && hit) {
        pid_t owner = 0;
        AXUIElementGetPid(hit, &owner);
        CFRelease(hit);
        if (owner != gamePID) return NO;
    }

    NSArray *windows=CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID));
    for (NSDictionary *info in windows) {
        if (result == kAXErrorSuccess && [info[(id)kCGWindowOwnerPID] intValue] != gamePID) continue;
        CGRect bounds;
        if ([info[(id)kCGWindowAlpha] doubleValue] <= 0) continue;
        if (CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)info[(id)kCGWindowBounds], &bounds)
            && CGRectContainsPoint(bounds, point))
            return [info[(id)kCGWindowNumber] unsignedIntValue] == target;
    }
    return NO;
}
int main(int argc, const char **argv) {
 @autoreleasepool {
    [NSApplication sharedApplication]; [NSApplication.sharedApplication setActivationPolicy:NSApplicationActivationPolicyProhibited];
    NSRunningApplication *game=nil;
    for(NSRunningApplication *app in NSWorkspace.sharedWorkspace.runningApplications) {
        if ([app.executableURL.path.lowercaseString hasSuffix:@"/darkestdungeon/_osx/darkest.app/contents/macos/darkest"]) game=app;
    }
    if (!game) fail(@"Launch Darkest Dungeon 1 from Steam first");
    if(argc==2 && strcmp(argv[1],"focus")==0){[game activateWithOptions:0]; [NSThread sleepForTimeInterval:0.9];}
    if(argc==1) {
        printf("pid=%d active=%d capture=%d input=%d\n",game.processIdentifier, game.active, CGPreflightScreenCaptureAccess(), AXIsProcessTrusted());
        return 0;
    }
    if (!CGPreflightScreenCaptureAccess()) fail(@"Screen Recording permission required for MCP host");
    [SCShareableContent getShareableContentExcludingDesktopWindows:YES onScreenWindowsOnly:YES completionHandler:^(SCShareableContent *content,NSError *error){
        if(error) fail(error.localizedDescription);
        SCWindow *window=nil;
        for(SCWindow *w in content.windows) {
            if(w.owningApplication.processID==game.processIdentifier && w.frame.size.height>=300 && w.frame.size.width>=400 && (!window || w.frame.size.width>window.frame.size.width)) window=w;
        }
        if(!window) fail(@"Game window unavailable");
        CGRect r=window.frame;
        NSString *idString=[NSString stringWithFormat:@"%d-%u-%.0f-%.0f-%.0f-%.0f",game.processIdentifier,window.windowID,r.origin.x,r.origin.y,r.size.width,r.size.height];
        SCDisplay *display=nil;
        for(SCDisplay *screen in content.displays) if(CGRectContainsRect(screen.frame,r)) display=screen;
        // An oversized game window can extend beyond its display.
        if(argc==5) {
            if(![idString isEqualToString:@(argv[2])] || !game.active || !AXIsProcessTrusted()) fail(@"Window changed, inactive or Accessibility permission missing");
            double x=atof(argv[3]), y=atof(argv[4]);
            if(!(x>0 && x<1 && y>0 && y<1)) fail(@"Point outside window");
            CGPoint p=CGPointMake(r.origin.x+x*r.size.width,r.origin.y+y*r.size.height);
            if(!gameAtPoint(p, window.windowID, game.processIdentifier)) fail(@"Target obscured");
            CGWarpMouseCursorPosition(p);
            CGEventType types[]={kCGEventMouseMoved,kCGEventLeftMouseDown,kCGEventLeftMouseUp};
            int count=strcmp(argv[1],"click")==0?3:1;
            for(int i=0;i<count;i++){
                CGEventRef e=CGEventCreateMouseEvent(NULL,types[i],p,kCGMouseButtonLeft);
                if (i < 2 && (!game.active || !gameAtPoint(p, window.windowID, game.processIdentifier))) fail(@"Game obscured or inactive");
                CGEventPost(kCGHIDEventTap,e);
                CFRelease(e);
                [NSThread sleepForTimeInterval:0.06];
            }
            [NSThread sleepForTimeInterval:0.22];
        }
        SCContentFilter *filter=display ? [[SCContentFilter alloc]initWithDisplay:display includingWindows:@[window]] : [[SCContentFilter alloc]initWithDesktopIndependentWindow:window];
        SCStreamConfiguration *config=[SCStreamConfiguration new];
        if(display) config.sourceRect=CGRectOffset(r,-display.frame.origin.x,-display.frame.origin.y);
        config.width=1440;
        config.height=round(1440*r.size.height/r.size.width);
        config.scalesToFit=YES; config.preservesAspectRatio=NO;
        config.showsCursor=NO;
        config.ignoreShadowsSingleWindow=YES;
        [SCScreenshotManager captureImageWithFilter:filter configuration:config completionHandler:^(CGImageRef image,NSError *err){
            if(!image) fail(err.localizedDescription ?: @"Capture failed");
            NSBitmapImageRep *rep=[[NSBitmapImageRep alloc]initWithCGImage:image];
            NSData *data=[rep representationUsingType:NSBitmapImageFileTypeJPEG properties:@{NSImageCompressionFactor:@0.87}];
            if(!data.length) fail(@"Empty image");
            CGEventRef pointer=CGEventCreate(NULL);
            CGPoint pos=CGEventGetLocation(pointer);
            CFRelease(pointer);
            printf("%s\n%s\n",idString.UTF8String,[data base64EncodedStringWithOptions:0].UTF8String);
            if(CGRectContainsPoint(r,pos) && game.active)
                printf("%.0f,%.0f\n",(pos.x-r.origin.x)*config.width/r.size.width,
                       (pos.y-r.origin.y)*config.height/r.size.height);
            exit(0);
        }];
    }];
    [[NSRunLoop mainRunLoop] run];
 }
}
