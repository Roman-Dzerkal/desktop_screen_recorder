#include "src/restore_token_store.h"

#include <gtest/gtest.h>
#include <sys/stat.h>

#include <filesystem>
#include <fstream>

#include "test/temp_dir.h"

namespace desktop_screen_recorder {
namespace test {

TEST(RestoreTokenStoreTest, RemembersAndForgets) {
  const TempDir dir;
  const std::string path = dir.File("app/plugin/token");
  EXPECT_EQ(FileRestoreTokenStore(path).Load(), "");
  FileRestoreTokenStore(path).Save("first");
  FileRestoreTokenStore(path).Save("second");
  EXPECT_EQ(FileRestoreTokenStore(path).Load(), "second");

  struct stat info {};
  ASSERT_EQ(stat(path.c_str(), &info), 0);
  EXPECT_EQ(info.st_mode & 0777, 0600u) << "Only the user may read it";

  FileRestoreTokenStore(path).Save("");
  EXPECT_FALSE(std::filesystem::exists(path));
  FileRestoreTokenStore(path).Save("");
}

TEST(RestoreTokenStoreTest, IgnoresADamagedFile) {
  const TempDir dir;
  std::ofstream(dir.File("token"), std::ios::binary) << "\xff\xfe";
  EXPECT_EQ(FileRestoreTokenStore(dir.File("token")).Load(), "");
}

TEST(RestoreTokenStoreTest, DefaultPathIsAbsolute) {
  EXPECT_TRUE(std::filesystem::path(DefaultRestoreTokenPath()).is_absolute());
}

}  // namespace test
}  // namespace desktop_screen_recorder
