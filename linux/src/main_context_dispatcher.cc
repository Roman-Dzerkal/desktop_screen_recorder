#include "main_context_dispatcher.h"

#include <utility>

namespace desktop_screen_recorder {

namespace {

struct PostedTask {
  std::shared_ptr<bool> alive;
  std::function<void()> run;
};

}  // namespace

MainContextDispatcher::MainContextDispatcher(GMainContext* context)
    : context_(g_main_context_ref(context ? context : g_main_context_default())) {}

MainContextDispatcher::~MainContextDispatcher() {
  *alive_ = false;
  g_main_context_unref(context_);
}

void MainContextDispatcher::Post(std::function<void()> task) {
  // Not g_main_context_invoke(): on the UI thread it would run the task right
  // away, ahead of the ones already queued.
  GSource* source = g_idle_source_new();
  g_source_set_priority(source, G_PRIORITY_DEFAULT);
  g_source_set_callback(
      source,
      [](gpointer data) -> gboolean {
        auto* posted = static_cast<PostedTask*>(data);
        if (*posted->alive) posted->run();
        return G_SOURCE_REMOVE;
      },
      new PostedTask{alive_, std::move(task)},
      [](gpointer data) { delete static_cast<PostedTask*>(data); });
  g_source_attach(source, context_);
  g_source_unref(source);
}

}  // namespace desktop_screen_recorder
