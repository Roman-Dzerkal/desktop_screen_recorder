#include "src/main_context_dispatcher.h"

#include <gtest/gtest.h>

#include <memory>
#include <thread>
#include <vector>

namespace desktop_screen_recorder {
namespace test {

namespace {

class MainContextDispatcherTest : public ::testing::Test {
 protected:
  ~MainContextDispatcherTest() override {
    dispatcher_.reset();
    g_main_context_unref(context_);
  }

  void RunPending() {
    while (g_main_context_iteration(context_, FALSE)) {
    }
  }

  GMainContext* context_ = g_main_context_new();
  std::unique_ptr<MainContextDispatcher> dispatcher_ =
      std::make_unique<MainContextDispatcher>(context_);
};

}  // namespace

TEST_F(MainContextDispatcherTest, RunsTasksOnTheContextThread) {
  std::thread::id ran;
  std::thread([&] { dispatcher_->Post([&] { ran = std::this_thread::get_id(); }); }).join();
  EXPECT_EQ(ran, std::thread::id()) << "Not on the posting thread";
  RunPending();
  EXPECT_EQ(ran, std::this_thread::get_id());
}

TEST_F(MainContextDispatcherTest, KeepsTheOrderAcrossThreads) {
  std::vector<int> order;
  std::thread([&] {
    for (int i = 0; i < 100; ++i) dispatcher_->Post([&order, i] { order.push_back(i); });
  }).join();
  // From the UI thread itself: still behind the queued ones.
  dispatcher_->Post([&order] { order.push_back(100); });
  EXPECT_TRUE(order.empty());
  RunPending();
  ASSERT_EQ(order.size(), 101u);
  for (int i = 0; i <= 100; ++i) EXPECT_EQ(order[i], i);
}

TEST_F(MainContextDispatcherTest, DropsQueuedTasksWhenDestroyed) {
  bool ran = false;
  auto captured = std::make_shared<int>(1);
  dispatcher_->Post([&ran, captured] { ran = true; });
  dispatcher_.reset();
  RunPending();
  EXPECT_FALSE(ran);
  EXPECT_EQ(captured.use_count(), 1) << "The dropped task must be freed";
}

TEST_F(MainContextDispatcherTest, ATaskMayDestroyTheDispatcher) {
  bool second = false;
  dispatcher_->Post([this] { dispatcher_.reset(); });
  dispatcher_->Post([&second] { second = true; });
  RunPending();
  EXPECT_FALSE(second);
}

}  // namespace test
}  // namespace desktop_screen_recorder
