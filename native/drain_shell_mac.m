// Menu bar icon, single instance and position of the panel on macOS. Same contract as
// `drain_shell.c`: only system calls, it decides nothing.
#import <AppKit/AppKit.h>
#import <UserNotifications/UserNotifications.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <malloc/malloc.h>
#include <stdatomic.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

enum {
    EV_LEFT = 1, EV_RIGHT = 2, EV_SHOW = 4, EV_WAKE = 8,
    EV_THEME = 16, EV_NOTICE = 32, EV_END = 64, EV_SCREEN = 128,
};

static _Atomic uint32_t g_events;
static NSStatusItem *g_item;
static id g_target;
static int g_lock = -1;
static uint64_t g_click;

static NSString *string(const uint8_t *text, size_t len) {
    NSString *s = [[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding];
    return s ?: @"";
}

static void raise_event(uint32_t e) {
    atomic_fetch_or(&g_events, e);
    dispatch_async(dispatch_get_main_queue(), ^{
        NSEvent *poke = [NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0
                                       windowNumber:0 context:nil subtype:0 data1:0 data2:0];
        [NSApp postEvent:poke atStart:NO];
    });
}

// The window library makes every program a regular one, with a Dock icon. Drain lives in the menu bar.
@interface DrainApp : NSApplication
@end
@implementation DrainApp
- (BOOL)setActivationPolicy:(NSApplicationActivationPolicy)policy {
    (void)policy;
    return [super setActivationPolicy:NSApplicationActivationPolicyAccessory];
}
@end

@interface DrainTarget : NSObject <UNUserNotificationCenterDelegate>
@end
@implementation DrainTarget
- (void)pressed:(id)sender {
    (void)sender;
    NSEvent *e = NSApp.currentEvent;
    BOOL second = e.type == NSEventTypeRightMouseUp || (e.modifierFlags & NSEventModifierFlagControl);
    g_click = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    raise_event(second ? EV_RIGHT : EV_LEFT);
}
- (void)show:(NSNotification *)n { (void)n; raise_event(EV_SHOW); }
- (void)screen:(NSNotification *)n { (void)n; raise_event(EV_SCREEN); }
- (void)userNotificationCenter:(UNUserNotificationCenter *)c didReceiveNotificationResponse:(UNNotificationResponse *)r withCompletionHandler:(void (^)(void))done {
    (void)c; (void)r;
    raise_event(EV_NOTICE);
    done();
}
- (void)userNotificationCenter:(UNUserNotificationCenter *)c willPresentNotification:(UNNotification *)n withCompletionHandler:(void (^)(UNNotificationPresentationOptions))done {
    (void)c; (void)n;
    done(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList);
}
@end

static NSString *g_channel;

// 0 = open, 1 = there was one already and it was told, -1 = error. `key` tells data folders apart.
int32_t drain_shell_open(const uint8_t *key, size_t key_len) {
    @autoreleasepool {
        NSString *k = string(key, key_len);
        g_channel = [@"io.github.devmodee.drain.show." stringByAppendingString:k];
        NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"drain-%@.lock", k]];
        g_lock = open(path.fileSystemRepresentation, O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (g_lock < 0) return -1;
        if (flock(g_lock, LOCK_EX | LOCK_NB)) {
            close(g_lock);
            g_lock = -1;
            [NSDistributedNotificationCenter.defaultCenter postNotificationName:g_channel object:nil userInfo:nil deliverImmediately:YES];
            return 1;
        }
        // A program started from Finder may only open 256 files.
        struct rlimit files;
        if (!getrlimit(RLIMIT_NOFILE, &files) && files.rlim_cur < 4096) { files.rlim_cur = MIN((rlim_t)4096, files.rlim_max); (void)setrlimit(RLIMIT_NOFILE, &files); }
        [DrainApp sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        [NSApp finishLaunching];
        DrainTarget *t = [DrainTarget new];
        g_target = t;
        [NSDistributedNotificationCenter.defaultCenter addObserver:t selector:@selector(show:) name:g_channel object:nil suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
        [NSNotificationCenter.defaultCenter addObserver:t selector:@selector(screen:) name:NSApplicationDidChangeScreenParametersNotification object:nil];
        if (NSBundle.mainBundle.bundleIdentifier) UNUserNotificationCenter.currentNotificationCenter.delegate = t;
        return 0;
    }
}

void drain_shell_close(void) {
    @autoreleasepool {
        if (g_item) [NSStatusBar.systemStatusBar removeStatusItem:g_item];
        if (g_target) {
            [NSDistributedNotificationCenter.defaultCenter removeObserver:g_target];
            [NSNotificationCenter.defaultCenter removeObserver:g_target];
        }
        g_item = nil;
        g_target = nil;
        if (g_lock >= 0) close(g_lock);
        g_lock = -1;
    }
}

uint32_t drain_shell_events(void) { return atomic_exchange(&g_events, 0); }

// The worker thread calls it when it leaves something to show.
void drain_shell_wake(void) { raise_event(EV_WAKE); }

// Waits with no window open. Sleeps until an event arrives or the time runs out.
void drain_shell_wait(uint32_t ms) {
    @autoreleasepool {
        NSDate *until = atomic_load(&g_events) ? NSDate.distantPast : ms ? [NSDate dateWithTimeIntervalSinceNow:ms / 1000.0] : NSDate.distantFuture;
        NSEvent *e;
        while ((e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES])) {
            [NSApp sendEvent:e];
            until = NSDate.distantPast;
        }
        [NSApp updateWindows];
    }
}

// Twice the 18 points of the menu bar, for screens that draw two pixels per point.
int32_t drain_shell_icon_size(void) { return 36; }

// Straight-alpha `rgba`, `size` by `size`. The system paints it to match the menu bar.
int32_t drain_shell_icon(const uint8_t *rgba, size_t len, int32_t size, const uint8_t *tip, size_t tip_len) {
    if (size < 8 || size > 256 || len != (size_t)size * (size_t)size * 4) return 0;
    @autoreleasepool {
        NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:size pixelsHigh:size bitsPerSample:8 samplesPerPixel:4
            hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bitmapFormat:NSBitmapFormatAlphaNonpremultiplied bytesPerRow:size * 4 bitsPerPixel:32];
        if (!rep) return 0;
        memcpy(rep.bitmapData, rgba, len);
        NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(size / 2.0, size / 2.0)];
        [image addRepresentation:rep];
        image.template = YES;
        if (!g_item) {
            g_item = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
            g_item.button.target = g_target;
            g_item.button.action = @selector(pressed:);
            [g_item.button sendActionOn:NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp];
        }
        g_item.button.image = image;
        g_item.button.toolTip = string(tip, tip_len);
        [g_item.button setAccessibilityLabel:string(tip, tip_len)];
        return g_item != nil;
    }
}

// Needs the app bundle: a loose executable cannot send notifications.
void drain_shell_notice(const uint8_t *title, size_t title_len, const uint8_t *body, size_t body_len) {
    @autoreleasepool {
        if (!NSBundle.mainBundle.bundleIdentifier) return;
        UNMutableNotificationContent *c = [UNMutableNotificationContent new];
        c.title = string(title, title_len);
        c.body = string(body, body_len);
        UNNotificationRequest *r = [UNNotificationRequest requestWithIdentifier:@"drain" content:c trigger:nil];
        UNUserNotificationCenter *center = UNUserNotificationCenter.currentNotificationCenter;
        [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert completionHandler:^(BOOL ok, NSError *e) {
            (void)e;
            if (ok) [center addNotificationRequest:r withCompletionHandler:nil];
        }];
    }
}

// The icon is a template: the system picks the ink.
int32_t drain_shell_light(void) { return 0; }

int32_t drain_shell_reduced(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion ? 1 : 0; }

@interface DrainMenu : NSObject
@property int32_t chosen;
@end
@implementation DrainMenu
- (void)pick:(NSMenuItem *)item { self.chosen = (int32_t)item.tag; }
@end

// `items` are "id\ttext" lines. An empty line is a separator. Returns the chosen id or 0.
int32_t drain_shell_menu(const uint8_t *items, size_t len) {
    @autoreleasepool {
        if (!g_item) return 0;
        DrainMenu *target = [DrainMenu new];
        NSMenu *menu = [NSMenu new];
        for (NSString *line in [string(items, len) componentsSeparatedByString:@"\n"]) {
            NSRange tab = [line rangeOfString:@"\t"];
            if (tab.location == NSNotFound) { [menu addItem:NSMenuItem.separatorItem]; continue; }
            NSMenuItem *i = [[NSMenuItem alloc] initWithTitle:[line substringFromIndex:tab.location + 1] action:@selector(pick:) keyEquivalent:@""];
            i.target = target;
            i.tag = [line substringToIndex:tab.location].intValue;
            [menu addItem:i];
        }
        // With a menu set, the click opens it right under the icon and returns when it closes.
        g_item.menu = menu;
        [g_item.button performClick:nil];
        g_item.menu = nil;
        return target.chosen;
    }
}

// Icon l,t,r,b, work area l,t,r,b, 96 and the height of the main screen, all in points from its top.
int32_t drain_shell_place(int32_t *out, size_t n) {
    if (n < 10) return 0;
    @autoreleasepool {
        NSScreen *main = NSScreen.screens.firstObject;
        NSWindow *w = g_item.button.window;
        NSRect icon = w ? w.frame : NSZeroRect;
        bool found = w && icon.size.width > 0;
        NSScreen *screen = found && w.screen ? w.screen : NSScreen.mainScreen ?: main;
        NSRect work = screen.visibleFrame;
        CGFloat h = main.frame.size.height;
        int32_t v[10] = { (int32_t)NSMinX(icon), (int32_t)(h - NSMaxY(icon)), (int32_t)NSMaxX(icon), (int32_t)(h - NSMinY(icon)),
            (int32_t)NSMinX(work), (int32_t)(h - NSMaxY(work)), (int32_t)NSMaxX(work), (int32_t)(h - NSMinY(work)), 96, (int32_t)h };
        memcpy(out, v, sizeof v);
        return found ? 1 : 0;
    }
}

// Drain draws its own corners, so the window behind them has to be clear. Returns 1 if the panel
// ended up in front.
int32_t drain_shell_dress(void) {
    @autoreleasepool {
        for (NSWindow *w in NSApp.windows) {
            if (!w.isVisible || ![w.title isEqualToString:@"Drain"]) continue;
            if (w.isOpaque) {
                w.opaque = NO;
                w.backgroundColor = NSColor.clearColor;
                NSView *frame = w.contentView.superview ?: w.contentView;
                frame.wantsLayer = YES;
                frame.layer.cornerRadius = 18;
                frame.layer.masksToBounds = YES;
            }
            [w invalidateShadow];
            if (!w.isKeyWindow) { [NSApp activateIgnoringOtherApps:YES]; [w makeKeyAndOrderFront:nil]; }
            return w.isKeyWindow ? 1 : 0;
        }
        return 0;
    }
}

void drain_shell_cores(int32_t few) { (void)few; }

int64_t drain_shell_since_click(void) { return g_click ? (int64_t)((clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - g_click) / 1000) : -1; }

void drain_shell_trim(void) { malloc_zone_pressure_relief(NULL, 0); }

// Start at sign in: a launch agent of its own. mode 0 = ask, 1 = set, 2 = remove.
int32_t drain_shell_autostart(int32_t mode) {
    @autoreleasepool {
        NSString *dir = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/LaunchAgents"];
        NSString *path = [dir stringByAppendingPathComponent:@"io.github.devmodee.drain.plist"];
        NSString *exe = NSBundle.mainBundle.executablePath;
        NSFileManager *files = NSFileManager.defaultManager;
        if (!exe) return -1;
        if (mode == 2) return ![files fileExistsAtPath:path] || [files removeItemAtPath:path error:nil] ? 0 : -1;
        NSDictionary *want = @{ @"Label": @"io.github.devmodee.drain", @"ProgramArguments": @[exe, @"--tray"], @"RunAtLoad": @YES, @"ProcessType": @"Interactive" };
        if (mode == 0) return [[NSDictionary dictionaryWithContentsOfFile:path] isEqualToDictionary:want] ? 1 : 0;
        [files createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
        NSData *data = [NSPropertyListSerialization dataWithPropertyList:want format:NSPropertyListXMLFormat_v1_0 options:0 error:nil];
        return [data writeToFile:path atomically:YES] ? 1 : -1;
    }
}

// Only for Linux: here the window hears everything and `ui.desktop` opens files and folders.
int32_t drain_shell_fd(void) { return -1; }
void drain_shell_offer(const uint8_t *items, size_t len) { (void)items; (void)len; }
int32_t drain_shell_browse(const uint8_t *target, size_t len, int32_t folder) { (void)target; (void)len; (void)folder; return 0; }
int32_t drain_shell_pick(const uint8_t *title, size_t title_len, const uint8_t *ok, size_t ok_len) { (void)title; (void)title_len; (void)ok; (void)ok_len; return 0; }
int32_t drain_shell_picked(uint8_t *out, size_t cap, uint64_t *used) { (void)out; (void)cap; *used = 0; return 0; }
