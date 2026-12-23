#ifndef DESKTOP_SCREEN_RECORDER_CF_PTR_H_
#define DESKTOP_SCREEN_RECORDER_CF_PTR_H_

#include <CoreFoundation/CoreFoundation.h>

#include <utility>

namespace desktop_screen_recorder {

// Owns one reference to a Core Foundation object (CVPixelBufferRef,
// CMSampleBufferRef, ...). Copies retain, destruction releases.
template <typename T>
class CfPtr {
 public:
  CfPtr() = default;
  // Takes over a reference the caller owns (from a Create or Copy call).
  static CfPtr Adopt(T object) { return CfPtr(object); }
  // Adds a reference of its own.
  static CfPtr Retain(T object) {
    if (object) CFRetain(object);
    return CfPtr(object);
  }

  CfPtr(const CfPtr& other) : object_(other.object_) {
    if (object_) CFRetain(object_);
  }
  CfPtr(CfPtr&& other) noexcept : object_(std::exchange(other.object_, nullptr)) {}
  CfPtr& operator=(CfPtr other) noexcept {
    std::swap(object_, other.object_);
    return *this;
  }
  ~CfPtr() {
    if (object_) CFRelease(object_);
  }

  T get() const { return object_; }
  explicit operator bool() const { return object_ != nullptr; }

 private:
  explicit CfPtr(T object) : object_(object) {}
  T object_ = nullptr;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CF_PTR_H_
