#ifndef DESKTOP_SCREEN_RECORDER_GTK_IMAGE_CLIPBOARD_H_
#define DESKTOP_SCREEN_RECORDER_GTK_IMAGE_CLIPBOARD_H_

#include <memory>

#include "clipboard.h"
#include "image_encoder.h"
#include "ui_dispatcher.h"

namespace desktop_screen_recorder {

// Offers images as PNG on the clipboard, through GTK.
class GtkImageClipboard final : public IClipboard {
 public:
  // |ui| runs tasks on the thread of GTK.
  GtkImageClipboard(std::unique_ptr<IUiDispatcher> ui, std::unique_ptr<IImageEncoder> png);
  ~GtkImageClipboard() override;

  // Waits for the UI thread, so it must not be called there. Throws
  // kFileAccessDenied if the clipboard cannot be used.
  void SetImage(const BgraImage& image) override;

  // Ends a waiting SetImage(), and makes later ones fail. For the UI thread
  // before it waits for the caller of SetImage().
  void Cancel();

 private:
  struct State;

  const std::unique_ptr<IUiDispatcher> ui_;
  const std::unique_ptr<IImageEncoder> png_;
  // Also held by the tasks on the UI thread, which can outlive this object.
  const std::shared_ptr<State> state_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_GTK_IMAGE_CLIPBOARD_H_
