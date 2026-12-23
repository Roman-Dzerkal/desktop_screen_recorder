#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_TEMP_DIR_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_TEMP_DIR_H_

#import <Foundation/Foundation.h>

#include <string>

namespace desktop_screen_recorder {
namespace test {

// A new directory under the system's temporary directory, removed with
// everything in it.
class TempDir {
 public:
  TempDir() {
    NSString* path = [NSTemporaryDirectory()
        stringByAppendingPathComponent:[NSString stringWithFormat:@"dsr_test_%@",
                                                                  NSUUID.UUID.UUIDString]];
    [[NSFileManager defaultManager] createDirectoryAtPath:path
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];
    path_ = path.UTF8String;
  }
  ~TempDir() {
    [[NSFileManager defaultManager] removeItemAtPath:@(path_.c_str()) error:nil];
  }

  std::string File(const std::string& name) const { return path_ + "/" + name; }
  const std::string& path() const { return path_; }

 private:
  std::string path_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_TEMP_DIR_H_
