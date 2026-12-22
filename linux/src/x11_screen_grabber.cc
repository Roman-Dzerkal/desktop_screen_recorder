#include "x11_screen_grabber.h"

#include <sys/ipc.h>
#include <sys/shm.h>
#include <xcb/shm.h>
#include <xcb/xcb.h>

#include <cerrno>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <utility>
#include <vector>

#include "gst_pipeline.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

constexpr uint8_t kDepth = 24;
constexpr uint32_t kBytesPerPixel = 4;

struct Free {
  void operator()(void* data) const { free(data); }
};
template <typename T>
using Reply = std::unique_ptr<T, Free>;

[[noreturn]] void ThrowUnavailable(const char* message, std::optional<int> error = std::nullopt) {
  throw RecorderErrorException(ErrorCode::kCaptureUnavailable, message, error);
}

// Memory shared with the X server.
struct Segment {
  xcb_shm_seg_t id = 0;
  void* data = nullptr;
  size_t size = 0;
};

}  // namespace

// Kept alive by the buffers that are still in use.
struct X11ScreenGrabber::Connection {
  Connection();
  ~Connection();

  Segment Take(size_t size);
  void Return(Segment segment);
  Segment Create(size_t size);
  void Destroy(const Segment& segment);

  xcb_connection_t* xcb;
  xcb_window_t root = 0;

 private:
  std::mutex mutex_;
  std::vector<Segment> free_;
};

X11ScreenGrabber::Connection::Connection() {
  int screen_number = 0;
  xcb = xcb_connect(nullptr, &screen_number);
  try {
    if (xcb_connection_has_error(xcb)) ThrowUnavailable("The X server could not be reached.");
    const xcb_setup_t* setup = xcb_get_setup(xcb);
    xcb_screen_iterator_t screens = xcb_setup_roots_iterator(setup);
    for (; screens.rem > 1 && screen_number > 0; --screen_number) xcb_screen_next(&screens);
    root = screens.data->root;

    bool supported = screens.data->root_depth == kDepth &&
                     setup->image_byte_order == XCB_IMAGE_ORDER_LSB_FIRST;
    for (auto format = xcb_setup_pixmap_formats_iterator(setup); format.rem;
         xcb_format_next(&format)) {
      if (format.data->depth == kDepth) supported &= format.data->bits_per_pixel == 32;
    }
    if (!supported) ThrowUnavailable("The screen must use 24-bit colors.");

    const Reply<xcb_shm_query_version_reply_t> shm(
        xcb_shm_query_version_reply(xcb, xcb_shm_query_version(xcb), nullptr));
    if (!shm) ThrowUnavailable("The X server does not support shared memory (MIT-SHM).");
  } catch (...) {
    xcb_disconnect(xcb);
    throw;
  }
}

X11ScreenGrabber::Connection::~Connection() {
  for (const Segment& segment : free_) Destroy(segment);
  xcb_disconnect(xcb);
}

Segment X11ScreenGrabber::Connection::Create(size_t size) {
  const int id = shmget(IPC_PRIVATE, size, IPC_CREAT | 0600);
  if (id < 0) ThrowUnavailable("No shared memory for a screen image.", errno);
  void* data = shmat(id, nullptr, 0);
  if (data == reinterpret_cast<void*>(-1)) {
    const int error = errno;
    shmctl(id, IPC_RMID, nullptr);
    ThrowUnavailable("No shared memory for a screen image.", error);
  }
  const Segment segment{xcb_generate_id(xcb), data, size};
  const Reply<xcb_generic_error_t> error(xcb_request_check(
      xcb, xcb_shm_attach_checked(xcb, segment.id, static_cast<uint32_t>(id), /*read_only=*/0)));
  // Removed as soon as both sides detach, even after a crash.
  shmctl(id, IPC_RMID, nullptr);
  if (error || xcb_connection_has_error(xcb)) {
    shmdt(data);
    ThrowUnavailable("The X server cannot share memory with this app; is it remote?");
  }
  return segment;
}

void X11ScreenGrabber::Connection::Destroy(const Segment& segment) {
  xcb_shm_detach(xcb, segment.id);
  shmdt(segment.data);
}

Segment X11ScreenGrabber::Connection::Take(size_t size) {
  std::vector<Segment> outdated;
  std::optional<Segment> found;
  {
    std::lock_guard lock(mutex_);
    while (!free_.empty() && !found) {
      const Segment segment = free_.back();
      free_.pop_back();
      if (segment.size == size) {
        found = segment;
      } else {
        outdated.push_back(segment);  // The captured size changed.
      }
    }
  }
  for (const Segment& segment : outdated) Destroy(segment);
  return found ? *found : Create(size);
}

void X11ScreenGrabber::Connection::Return(Segment segment) {
  std::lock_guard lock(mutex_);
  free_.push_back(segment);
}

X11ScreenGrabber::X11ScreenGrabber() {
  EnsureGStreamerStarted();  // For the buffers.
  connection_ = std::make_shared<Connection>();
}

X11ScreenGrabber::~X11ScreenGrabber() = default;

GstBufferPtr X11ScreenGrabber::Grab(int32_t x, int32_t y, VideoSize size) {
  constexpr int32_t kMin = std::numeric_limits<int16_t>::min();
  constexpr int32_t kMax = std::numeric_limits<int16_t>::max();
  if (x < kMin || y < kMin || x > kMax || y > kMax || size.width == 0 || size.height == 0 ||
      size.width > kMax || size.height > kMax) {
    return nullptr;
  }
  const size_t bytes = size_t{size.width} * size.height * kBytesPerPixel;
  const Segment segment = connection_->Take(bytes);

  xcb_generic_error_t* raw_error = nullptr;
  const Reply<xcb_shm_get_image_reply_t> reply(xcb_shm_get_image_reply(
      connection_->xcb,
      xcb_shm_get_image(connection_->xcb, connection_->root, static_cast<int16_t>(x),
                        static_cast<int16_t>(y), static_cast<uint16_t>(size.width),
                        static_cast<uint16_t>(size.height), ~0u, XCB_IMAGE_FORMAT_Z_PIXMAP,
                        segment.id, 0),
      &raw_error));
  const Reply<xcb_generic_error_t> error(raw_error);
  if (!reply) {
    connection_->Return(segment);
    if (xcb_connection_has_error(connection_->xcb)) {
      ThrowUnavailable("The connection to the X server was lost.");
    }
    return nullptr;
  }

  struct Lease {
    std::shared_ptr<Connection> connection;
    Segment segment;
  };
  return GstBufferPtr(gst_buffer_new_wrapped_full(
      static_cast<GstMemoryFlags>(0), segment.data, bytes, 0, bytes,
      new Lease{connection_, segment}, [](gpointer data) {
        const std::unique_ptr<Lease> lease(static_cast<Lease*>(data));
        lease->connection->Return(lease->segment);
      }));
}

}  // namespace desktop_screen_recorder
