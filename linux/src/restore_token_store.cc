#include "restore_token_store.h"

#include <gio/gio.h>
#include <glib/gstdio.h>

#include <memory>
#include <utility>

namespace desktop_screen_recorder {

namespace {

using CharPtr = std::unique_ptr<char, decltype(&g_free)>;
CharPtr Own(char* text) { return CharPtr(text, g_free); }

}  // namespace

FileRestoreTokenStore::FileRestoreTokenStore(std::string path) : path_(std::move(path)) {}

std::string FileRestoreTokenStore::Load() const {
  char* content = nullptr;
  gsize length = 0;
  if (!g_file_get_contents(path_.c_str(), &content, &length, nullptr)) return {};
  const CharPtr owned = Own(content);
  // D-Bus accepts only UTF-8; anything else is not our token.
  return g_utf8_validate(content, static_cast<gssize>(length), nullptr)
             ? std::string(content, length)
             : std::string();
}

void FileRestoreTokenStore::Save(const std::string& token) {
  if (token.empty()) {
    g_unlink(path_.c_str());
    return;
  }
  const CharPtr directory = Own(g_path_get_dirname(path_.c_str()));
  g_mkdir_with_parents(directory.get(), 0700);
  GError* error = nullptr;
  if (!g_file_set_contents_full(path_.c_str(), token.data(), static_cast<gssize>(token.size()),
                                G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error)) {
    g_warning("The selected screen could not be remembered: %s", error->message);
    g_error_free(error);
  }
}

std::string DefaultRestoreTokenPath() {
  GApplication* application = g_application_get_default();
  const char* id = application ? g_application_get_application_id(application) : nullptr;
  if (!id) id = g_get_prgname();
  const CharPtr name = Own(g_path_get_basename(id ? id : "flutter"));
  const CharPtr path = Own(g_build_filename(g_get_user_state_dir(), name.get(),
                                            "desktop_screen_recorder", "restore_token", nullptr));
  return path.get();
}

}  // namespace desktop_screen_recorder
