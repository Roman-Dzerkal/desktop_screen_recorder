#include "system_picker.h"

#include <gtest/gtest.h>

#include "fake_system_picker.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

struct Picker {
  std::shared_ptr<FakePickerControl> control = std::make_shared<FakePickerControl>();
  bool capturable = true;
  RememberingPicker picker{std::make_unique<FakeSystemPicker>(control),
                           [this](SCContentFilter*) { return capturable; }};
};

TEST(RememberingPickerTest, ShowsTheDialogWithoutReuse) {
  Picker p;
  p.control->choice = FakeFilter();
  EXPECT_EQ(p.picker.Pick(false), p.control->choice);
  EXPECT_EQ(p.picker.Pick(false), p.control->choice);
  EXPECT_EQ(p.control->shown, 2);
}

TEST(RememberingPickerTest, ReusesTheRememberedChoice) {
  Picker p;
  SCContentFilter* first = FakeFilter();
  p.control->choice = first;
  EXPECT_EQ(p.picker.Pick(true), first);
  p.control->choice = FakeFilter();
  EXPECT_EQ(p.picker.Pick(true), first);
  EXPECT_EQ(p.control->shown, 1);
}

TEST(RememberingPickerTest, AChoiceWithoutReuseIsNotRemembered) {
  Picker p;
  p.control->choice = FakeFilter();
  p.picker.Pick(false);
  SCContentFilter* second = FakeFilter();
  p.control->choice = second;
  EXPECT_EQ(p.picker.Pick(true), second);
  EXPECT_EQ(p.control->shown, 2);
}

TEST(RememberingPickerTest, AsksAgainWhenTheChoiceIsGone) {
  Picker p;
  p.control->choice = FakeFilter();
  p.picker.Pick(true);
  p.capturable = false;
  SCContentFilter* second = FakeFilter();
  p.control->choice = second;
  EXPECT_EQ(p.picker.Pick(true), second);
  EXPECT_EQ(p.control->shown, 2);
}

TEST(RememberingPickerTest, ClosingTheDialogFailsAndKeepsTheChoice) {
  Picker p;
  SCContentFilter* first = FakeFilter();
  p.control->choice = first;
  p.picker.Pick(true);
  p.control->choice = nil;
  try {
    p.picker.Pick(false);
    FAIL() << "no error";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kSelectionCancelled);
  }
  EXPECT_EQ(p.picker.Pick(true), first);
}

TEST(RememberingPickerTest, CancelReachesThePicker) {
  Picker p;
  p.picker.Cancel();
  EXPECT_TRUE(p.control->cancelled);
}

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
