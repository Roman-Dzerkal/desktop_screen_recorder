#include "output_file.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <system_error>

namespace desktop_screen_recorder {

ErrorCode FileOpenErrorCode(int error_number, ErrorCode otherwise) {
  switch (error_number) {
    case EACCES:
    case EPERM:
    case EROFS:
    case EISDIR:
    case ETXTBSY:
      return ErrorCode::kFileAccessDenied;
    case ENOENT:
    case ENOTDIR:
    case ENAMETOOLONG:
    case EINVAL:
    case ELOOP:
      return ErrorCode::kInvalidOutputPath;
    default:
      return otherwise;
  }
}

void CreateOutputFile(const std::string& path) {
  const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
  if (file >= 0) {
    close(file);
    return;
  }
  const int error = errno;
  throw RecorderErrorException(
      FileOpenErrorCode(error, ErrorCode::kRecordingFailed),
      "Failed to create \"" + path + "\": " + std::generic_category().message(error) + ".", error);
}

void WriteFile(const std::string& path, const std::vector<uint8_t>& bytes) {
  const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
  int error = file >= 0 ? 0 : errno;
  for (size_t done = 0; !error && done < bytes.size();) {
    const ssize_t written = write(file, bytes.data() + done, bytes.size() - done);
    if (written >= 0) {
      done += static_cast<size_t>(written);
    } else if (errno != EINTR) {
      error = errno;
    }
  }
  if (file >= 0 && close(file) != 0 && !error) error = errno;
  if (!error) return;
  throw RecorderErrorException(
      ErrorCode::kFileAccessDenied,
      "Failed to write \"" + path + "\": " + std::generic_category().message(error) + ".", error);
}

}  // namespace desktop_screen_recorder
