#ifndef DESKTOP_SCREEN_RECORDER_ERROR_FROM_EXCEPTION_H_
#define DESKTOP_SCREEN_RECORDER_ERROR_FROM_EXCEPTION_H_

#include <windows.h>
#include <unknwn.h>

#include <winrt/base.h>

#include <exception>

#include "recorder_error.h"

namespace desktop_screen_recorder {

// Converts the exception being handled into a RecorderError. Call it only
// inside a catch block. Exceptions other than RecorderErrorException get
// |fallback| as their code.
inline RecorderError ErrorFromCurrentException(ErrorCode fallback) {
  try {
    throw;
  } catch (const RecorderErrorException& e) {
    return e.error();
  } catch (const winrt::hresult_error& e) {
    return {fallback, winrt::to_string(e.message()), e.code()};
  } catch (const std::exception& e) {
    return {fallback, e.what(), std::nullopt};
  } catch (...) {
    return {fallback, "Unknown native error.", std::nullopt};
  }
}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_ERROR_FROM_EXCEPTION_H_
