#include "gtk_image_clipboard.h"

#include <gtk/gtk.h>

#include <condition_variable>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace desktop_screen_recorder {

namespace {

using Bytes = std::vector<uint8_t>;

void OnRequested(GtkClipboard*, GtkSelectionData* selection, guint, gpointer data) {
  const auto* png = static_cast<const Bytes*>(data);
  gtk_selection_data_set(selection, gtk_selection_data_get_target(selection), 8, png->data(),
                         static_cast<gint>(png->size()));
}

void OnReplaced(GtkClipboard*, gpointer data) { delete static_cast<Bytes*>(data); }

bool Offer(Bytes png) {
  GdkDisplay* display = gdk_display_get_default();
  if (!display) return false;
  GtkClipboard* clipboard = gtk_clipboard_get_for_display(display, GDK_SELECTION_CLIPBOARD);
  gchar name[] = "image/png";
  const GtkTargetEntry target{name, 0, 0};
  auto owned = std::make_unique<Bytes>(std::move(png));
  if (!gtk_clipboard_set_with_data(clipboard, &target, 1, OnRequested, OnReplaced, owned.get())) {
    return false;
  }
  owned.release();  // Until OnReplaced().
  // A clipboard manager may keep the image when the app exits.
  gtk_clipboard_set_can_store(clipboard, nullptr, 0);
  return true;
}

}  // namespace

struct GtkImageClipboard::State {
  std::mutex mutex;
  std::condition_variable changed;
  bool cancelled = false;
  std::optional<bool> offered;  // The result of the current SetImage().
};

GtkImageClipboard::GtkImageClipboard(std::unique_ptr<IUiDispatcher> ui,
                                     std::unique_ptr<IImageEncoder> png)
    : ui_(std::move(ui)), png_(std::move(png)), state_(std::make_shared<State>()) {}

GtkImageClipboard::~GtkImageClipboard() = default;

void GtkImageClipboard::SetImage(const BgraImage& image) {
  Bytes png = png_->Encode(image, 100);
  std::unique_lock lock(state_->mutex);
  state_->offered.reset();
  if (!state_->cancelled) {
    ui_->Post([state = state_, png = std::move(png)]() mutable {
      std::lock_guard task_lock(state->mutex);
      if (state->cancelled) return;
      state->offered = Offer(std::move(png));
      state->changed.notify_all();
    });
  }
  state_->changed.wait(lock, [this] { return state_->cancelled || state_->offered; });
  if (state_->offered.value_or(false)) return;
  throw RecorderErrorException(ErrorCode::kFileAccessDenied,
                               "Could not put the image on the clipboard.");
}

void GtkImageClipboard::Cancel() {
  std::lock_guard lock(state_->mutex);
  state_->cancelled = true;
  state_->changed.notify_all();
}

}  // namespace desktop_screen_recorder
