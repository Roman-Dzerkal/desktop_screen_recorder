#ifndef DESKTOP_SCREEN_RECORDER_RESTORE_TOKEN_STORE_H_
#define DESKTOP_SCREEN_RECORDER_RESTORE_TOKEN_STORE_H_

#include <string>

namespace desktop_screen_recorder {

// Remembers the user's last choice in the dialog of the system.
class IRestoreTokenStore {
 public:
  virtual ~IRestoreTokenStore() = default;

  // Empty if there is none.
  virtual std::string Load() const = 0;

  // An empty |token| forgets the choice. Best effort: if it fails, the user is
  // asked again the next time.
  virtual void Save(const std::string& token) = 0;
};

// Keeps it in a file that only the user can read.
class FileRestoreTokenStore final : public IRestoreTokenStore {
 public:
  explicit FileRestoreTokenStore(std::string path);

  std::string Load() const override;
  void Save(const std::string& token) override;

 private:
  const std::string path_;
};

// The file of this app in the user's state directory. Call it on the UI
// thread.
std::string DefaultRestoreTokenPath();

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RESTORE_TOKEN_STORE_H_
