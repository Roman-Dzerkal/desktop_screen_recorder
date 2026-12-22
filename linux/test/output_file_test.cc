#include "src/output_file.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <cerrno>
#include <filesystem>
#include <fstream>

#include "test/temp_dir.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

RecorderError CreateError(const std::string& path) {
  try {
    CreateOutputFile(path);
  } catch (const RecorderErrorException& e) {
    return e.error();
  }
  ADD_FAILURE() << path << " was created";
  return {};
}

}  // namespace

TEST(OutputFileTest, CreatesOrReplacesTheFile) {
  const TempDir dir;
  const std::string path = dir.File("видео.mp4");
  std::ofstream(path) << "old content";
  CreateOutputFile(path);
  EXPECT_EQ(std::filesystem::file_size(path), 0u);
}

TEST(OutputFileTest, ReportsWhyItFailed) {
  const TempDir dir;
  const RecorderError missing = CreateError(dir.File("missing/a.mp4"));
  EXPECT_EQ(missing.code, ErrorCode::kInvalidOutputPath);
  EXPECT_EQ(missing.hresult, ENOENT);

  std::filesystem::create_directory(dir.File("folder.mp4"));
  EXPECT_EQ(CreateError(dir.File("folder.mp4")).code, ErrorCode::kFileAccessDenied);

  if (geteuid() == 0) return;  // Root may write everywhere.
  std::filesystem::create_directory(dir.File("locked"));
  std::filesystem::permissions(dir.File("locked"), std::filesystem::perms::owner_read |
                                                       std::filesystem::perms::owner_exec);
  const RecorderError denied = CreateError(dir.File("locked/a.mp4"));
  EXPECT_EQ(denied.code, ErrorCode::kFileAccessDenied);
  EXPECT_EQ(denied.hresult, EACCES);
}

}  // namespace test
}  // namespace desktop_screen_recorder
