// The plugin without Flutter: the plugin class only passes calls, replies and
// events between Flutter's channels and DSRChannel. Values are those of
// Flutter's standard message codec: NSNull, NSNumber, NSString, NSArray,
// NSDictionary.

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

// An error reply or event; the plugin sends it as a FlutterError.
@interface DSRChannelError : NSObject
@property(nonatomic, readonly, copy) NSString* code;  // A RecorderErrorCode name.
@property(nonatomic, readonly, copy) NSString* message;
@property(nonatomic, readonly, nullable) id details;

- (instancetype)initWithCode:(NSString*)code
                     message:(NSString*)message
                     details:(nullable id)details NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
@end

// The reply to a method this side does not know; the plugin sends
// FlutterMethodNotImplemented.
FOUNDATION_EXPORT NSObject* const DSRMethodNotImplemented;

// Gets a value (nil for none), a DSRChannelError or DSRMethodNotImplemented.
typedef void (^DSRReply)(id _Nullable result);
// Gets a state name, a result map or a DSRChannelError.
typedef void (^DSREventSink)(id event);

// Handles the method channel `desktop_screen_recorder` and feeds the event
// channel `desktop_screen_recorder/states`. Used on the main thread only.
@interface DSRChannel : NSObject

// Events while it is nil are dropped.
@property(nonatomic, copy, nullable) DSREventSink eventSink;

// The reply comes once, on the main thread.
- (void)handleMethodCall:(NSString*)method
               arguments:(nullable id)arguments
                   reply:(DSRReply)reply;

// Stops an active recording and waits until its file is finalized. Calls
// after it are not answered.
- (void)close;

@end

NS_ASSUME_NONNULL_END
