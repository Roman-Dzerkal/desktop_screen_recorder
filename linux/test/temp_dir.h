#ifndef DESKTOP_SCREEN_RECORDER_TEST_TEMP_DIR_H_
#define DESKTOP_SCREEN_RECORDER_TEST_TEMP_DIR_H_

#include <stdlib.h>

#include <filesystem>
#include <string>

namespace desktop_screen_recorder {
namespace test {

// A directory that is deleted with its content at the end of the test.
class TempDir {
 public:
  TempDir() {
    std::string pattern = std::filesystem::temp_directory_path() / "dsr_test_XXXXXX";
    path_ = mkdtemp(pattern.data());
  }
  ~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;

  std::string File(const std::string& name) const { return path_ / name; }

 private:
  std::filesystem::path path_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_TEMP_DIR_H_
