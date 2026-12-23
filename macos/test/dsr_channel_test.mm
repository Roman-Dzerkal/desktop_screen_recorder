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

// What is implemented switches its capability on; the rest fails with
// unsupportedPlatform.
TEST(DSRChannelTest, CapabilitiesTellWhatIsImplemented) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  NSDictionary* capabilities = Call(channel, @"getCapabilities");
  ASSERT_TRUE([capabilities isKindOfClass:[NSDictionary class]]);
  NSDictionary* expected = @{
    @"monitors" : @YES,
    @"windows" : @YES,
    @"regions" : @YES,
    @"systemPicker" : @YES,
    @"audio" : @YES,
    @"screenshots" : @YES,
    @"hardwareEncoder" : @YES,
  };
  EXPECT_NSEQ(capabilities, expected);

  NSDictionary* start = @{
    @"outputPath" : @"/tmp/a.mp4",
    @"fps" : @30,
    @"source" : @{@"type" : @"window", @"windowId" : @1},
  };
  EXPECT_NSEQ(ErrorCode(Call(channel, @"startRecording", start)), @"windowNotFound");
  EXPECT_NSEQ(Call(channel, @"getState"), @"error");
  EXPECT_EQ(Call(channel, @"getPlatformVersion"), DSRMethodNotImplemented);
}

TEST(DSRChannelTest, ListsTheMonitors) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  NSArray* monitors = Call(channel, @"getMonitors");
  ASSERT_TRUE([monitors isKindOfClass:[NSArray class]]);
  ASSERT_GT(monitors.count, 0u);
  NSDictionary* primary = monitors.firstObject;
  EXPECT_NSEQ(primary[@"isPrimary"], @YES);
  EXPECT_GT([primary[@"width"] intValue], 0);
  EXPECT_GT([primary[@"id"] length], 0u);
}

TEST(DSRChannelTest, TakesAScreenshotToAFile) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  NSString* path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"dsr channel shot.png"];
  NSDictionary* shot = Call(channel, @"takeScreenshot", @{
    @"source" : @{@"type" : @"monitor"},
    @"destination" : @{@"type" : @"file", @"path" : path},
    @"format" : @"png",
    @"quality" : @90,
    @"showCursor" : @NO,
    @"resolution" : @"p720",
  });
  ASSERT_TRUE([shot isKindOfClass:[NSDictionary class]]) << ErrorCode(shot).UTF8String;
  EXPECT_NSEQ(shot[@"path"], path);
  EXPECT_LE([shot[@"height"] intValue], 720);
  EXPECT_GT([shot[@"width"] intValue], 0);
  EXPECT_TRUE([NSFileManager.defaultManager fileExistsAtPath:path]);
  [NSFileManager.defaultManager removeItemAtPath:path error:nil];
}

// The default microphone first; a Mac mini without one has an empty list.
TEST(DSRChannelTest, ListsTheMicrophones) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  NSArray* devices = Call(channel, @"getAudioDevices");
  ASSERT_TRUE([devices isKindOfClass:[NSArray class]]) << ErrorCode(devices).UTF8String;
  for (NSDictionary* device in devices) {
    EXPECT_GT([device[@"id"] length], 0u);
    EXPECT_GT([device[@"name"] length], 0u);
    EXPECT_NSEQ(device[@"isDefault"], device == devices.firstObject ? @YES : @NO);
  }
  for (NSDictionary* device in devices) {
    printf("  microphone: %s (%s)\n", [device[@"name"] UTF8String], [device[@"id"] UTF8String]);
  }
}

TEST(DSRChannelTest, ListsTheWindows) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  NSArray* windows = Call(channel, @"getWindows");
  ASSERT_TRUE([windows isKindOfClass:[NSArray class]]) << ErrorCode(windows).UTF8String;
  for (NSDictionary* window in windows) {
    EXPECT_GT([window[@"title"] length], 0u);
    EXPECT_TRUE([window[@"id"] isKindOfClass:[NSNumber class]]);
  }
}

TEST(DSRChannelTest, SendsEventsToTheCurrentSink) {
  DSRChannel* channel = [[DSRChannel alloc] init];
  NSMutableArray* events = [NSMutableArray array];
  channel.eventSink = ^(id event) {
    [events addObject:event];
  };
  NSDictionary* start = @{
    @"outputPath" : @"/tmp/a.mp4",
    @"fps" : @30,
    @"source" : @{@"type" : @"window", @"windowId" : @1},
  };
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
