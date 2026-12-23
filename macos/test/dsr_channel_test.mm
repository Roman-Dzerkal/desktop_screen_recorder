#import "desktop_screen_recorder_core/DSRChannel.h"

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <gtest/gtest.h>

// Compares Objective-C objects with isEqual:.
#define EXPECT_NSEQ(actual, expected) \
  EXPECT_TRUE([(expected) isEqual:(actual)]) << [[(actual) description] UTF8String]

namespace desktop_screen_recorder {
namespace test {
namespace {

// The reply to |method| through the real backend.
id Call(DSRChannel* channel, NSString* method, id arguments = nil) {
  __block id reply = nil;
  __block bool replied = false;
  [channel handleMethodCall:method
                  arguments:arguments
                      reply:^(id result) {
                        EXPECT_TRUE([NSThread isMainThread]);
                        reply = result;
                        replied = true;
                      }];
  for (int i = 0; i < 5000 && !replied; ++i) {
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, true);
  }
  EXPECT_TRUE(replied) << method.UTF8String << " got no reply";
  return reply;
}

NSString* ErrorCode(id reply) {
  return [reply isKindOfClass:[DSRChannelError class]] ? static_cast<DSRChannelError*>(reply).code
                                                        : @"<no error>";
}

// Nothing is implemented yet: every capability is off and the rest fails
// with unsupportedPlatform.
TEST(DSRChannelTest, CapabilitiesAreOffUntilImplemented) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  NSDictionary* capabilities = Call(channel, @"getCapabilities");
  ASSERT_TRUE([capabilities isKindOfClass:[NSDictionary class]]);
  EXPECT_EQ(capabilities.count, 7u);
  for (NSString* key in capabilities) EXPECT_FALSE([capabilities[key] boolValue]) << key.UTF8String;

  for (NSString* method in @[ @"getMonitors", @"getWindows", @"getAudioDevices" ]) {
    EXPECT_NSEQ(ErrorCode(Call(channel, method)), @"unsupportedPlatform") << method.UTF8String;
  }
  NSDictionary* start = @{@"outputPath" : @"/tmp/a.mp4", @"fps" : @30};
  EXPECT_NSEQ(ErrorCode(Call(channel, @"startRecording", start)), @"unsupportedPlatform");
  EXPECT_NSEQ(Call(channel, @"getState"), @"error");
  EXPECT_EQ(Call(channel, @"getPlatformVersion"), DSRMethodNotImplemented);
}

TEST(DSRChannelTest, SendsEventsToTheCurrentSink) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  NSMutableArray* events = [NSMutableArray array];
  channel.eventSink = ^(id event) {
    [events addObject:event];
  };
  NSDictionary* start = @{@"outputPath" : @"/tmp/a.mp4", @"fps" : @30};
  Call(channel, @"startRecording", start);
  for (int i = 0; i < 5000 && events.count < 2; ++i) {
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, true);
  }
  EXPECT_EQ(events.count, 2u);
  EXPECT_NSEQ(events.firstObject, @"starting");
  EXPECT_NSEQ(events.lastObject, @"error");
}

TEST(DSRChannelTest, CallsAfterCloseAreNotAnswered) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  [channel close];
  __block bool replied = false;
  [channel handleMethodCall:@"getState"
                  arguments:nil
                      reply:^(id) {
                        replied = true;
                      }];
  CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
  EXPECT_FALSE(replied);
}

TEST(DSRChannelTest, PermissionCheckAnswersABool) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  id granted = Call(channel, @"hasScreenRecordingPermission");
  ASSERT_TRUE([granted isKindOfClass:[NSNumber class]]);
  EXPECT_EQ(CFGetTypeID((__bridge CFTypeRef)granted), CFBooleanGetTypeID());
  // Whether it is true depends on the app that started the test.
  printf("Screen Recording permission: %s\n", [granted boolValue] ? "granted" : "not granted");
}

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
