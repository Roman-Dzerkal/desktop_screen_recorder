#include "src/main_queue_dispatcher.h"

#import <Foundation/Foundation.h>
#include <gtest/gtest.h>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace desktop_screen_recorder {
namespace test {
namespace {

// Waits until the blocks queued on |queue| so far have run.
void Drain(dispatch_queue_t queue) { dispatch_sync(queue, ^{}); }

TEST(MainQueueDispatcherTest, RunsTasksInOrderOnTheQueue) {
  dispatch_queue_t queue = dispatch_queue_create("dsr.test", DISPATCH_QUEUE_SERIAL);
  static const char key = 0;
  dispatch_queue_set_specific(queue, &key, const_cast<char*>(&key), nullptr);
  MainQueueDispatcher dispatcher(queue);

  std::vector<int> order;
  std::atomic<bool> wrong_queue{false};
  std::thread poster([&] {
    for (int i = 0; i < 100; ++i) {
      dispatcher.Post([&, i] {
        wrong_queue = wrong_queue || dispatch_get_specific(&key) != &key;
        order.push_back(i);
      });
    }
  });
  poster.join();
  Drain(queue);
  ASSERT_EQ(order.size(), 100u);
  for (int i = 0; i < 100; ++i) EXPECT_EQ(order[i], i);
  EXPECT_FALSE(wrong_queue);
}

TEST(MainQueueDispatcherTest, DropsTasksQueuedBeforeItsDestruction) {
  dispatch_queue_t queue = dispatch_queue_create("dsr.test", DISPATCH_QUEUE_SERIAL);
  dispatch_suspend(queue);
  bool ran = false;
  {
    MainQueueDispatcher dispatcher(queue);
    dispatcher.Post([&] { ran = true; });
  }
  dispatch_resume(queue);
  Drain(queue);
  EXPECT_FALSE(ran);
}

TEST(MainQueueDispatcherTest, DefaultsToTheMainQueue) {
  ASSERT_TRUE([NSThread isMainThread]);
  MainQueueDispatcher dispatcher;
  bool on_main = false;
  bool ran = false;
  std::thread([&] {
    dispatcher.Post([&] {
      on_main = [NSThread isMainThread];
      ran = true;
    });
  }).join();
  for (int i = 0; i < 5000 && !ran; ++i) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, true);
  EXPECT_TRUE(ran);
  EXPECT_TRUE(on_main);
}

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
