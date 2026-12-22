#include "hresult_errors.h"

#include <cstdio>

namespace desktop_screen_recorder {

std::string DescribeHresult(const char* what, HRESULT hr) {
  char code[16];
  std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(hr));
  return std::string(what) + " (HRESULT " + code + ").";
}

void CheckHresult(HRESULT hr, ErrorCode code, const char* what) {
  if (FAILED(hr)) throw RecorderErrorException(code, DescribeHresult(what, hr), hr);
}

ErrorCode FileOpenErrorCode(HRESULT hr, ErrorCode otherwise) {
  switch (hr) {
    case E_ACCESSDENIED:
    case HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION):
    case HRESULT_FROM_WIN32(ERROR_WRITE_PROTECT):
      return ErrorCode::kFileAccessDenied;
    case HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND):
    case HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND):
    case HRESULT_FROM_WIN32(ERROR_INVALID_NAME):
    case HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME):
    case HRESULT_FROM_WIN32(ERROR_INVALID_DRIVE):
      return ErrorCode::kInvalidOutputPath;
    default:
      return otherwise;
  }
}

}  // namespace desktop_screen_recorder
