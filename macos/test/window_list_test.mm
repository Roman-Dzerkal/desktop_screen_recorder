#include "window_list.h"

#include <gtest/gtest.h>

namespace desktop_screen_recorder {
namespace test {
namespace {

WindowCandidate Window(CGWindowID id, std::string title, bool on_screen = true,
                       int64_t layer = 0, CGRect frame = CGRectMake(10, 20, 300, 200)) {
  return {id, layer, std::move(title), "app", frame, on_screen};
}

double One(CGPoint) { return 1; }

TEST(SelectWindowsTest, LeavesOutHelperWindows) {
  const auto windows = SelectWindows(
      {Window(1, "Editor"), Window(2, ""), Window(3, "Menu", true, 25),
       Window(4, "Tiny", true, 0, CGRectMake(0, 0, 1, 1)), Window(5, "Hidden", false)},
      {1, 2, 3, 4}, One);
  ASSERT_EQ(windows.size(), 2u);
  EXPECT_EQ(windows[0].handle, 1u);
  EXPECT_EQ(windows[1].handle, 5u);
}

TEST(SelectWindowsTest, OnScreenWindowsComeFrontToBackThenTheOthers) {
  const auto windows =
      SelectWindows({Window(1, "a"), Window(2, "b", false), Window(3, "c"), Window(4, "d")},
                    {3, 1}, One);
  ASSERT_EQ(windows.size(), 4u);
  EXPECT_EQ(windows[0].handle, 3u);
  EXPECT_EQ(windows[1].handle, 1u);
  EXPECT_EQ(windows[2].handle, 4u);  // On screen but not in the order list.
  EXPECT_EQ(windows[3].handle, 2u);
  EXPECT_FALSE(windows[0].is_minimized);
  EXPECT_TRUE(windows[3].is_minimized);
}

TEST(SelectWindowsTest, ConvertsPointsToPixelsOfTheDisplayAtTheCenter) {
  CGPoint asked{};
  const auto windows = SelectWindows({Window(1, "Retina", true, 0, CGRectMake(10, 20, 300, 201))},
                                     {1}, [&](CGPoint center) {
                                       asked = center;
                                       return 2.0;
                                     });
  ASSERT_EQ(windows.size(), 1u);
  EXPECT_EQ(asked.x, 160);
  EXPECT_EQ(asked.y, 120.5);
  EXPECT_EQ(windows[0].x, 20);
  EXPECT_EQ(windows[0].y, 40);
  EXPECT_EQ(windows[0].width, 600u);
  EXPECT_EQ(windows[0].height, 402u);
  EXPECT_EQ(windows[0].title, "Retina");
  EXPECT_EQ(windows[0].process_name, "app");
}

TEST(WindowListTest, TheFrontWindowsAreListed) {
  const auto order = OnScreenWindowOrder();
  ASSERT_FALSE(order.empty());
  EXPECT_TRUE(IsWindowListed(order.front()));
  EXPECT_FALSE(IsWindowListed(0xFFFFFFF0u));
}

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
