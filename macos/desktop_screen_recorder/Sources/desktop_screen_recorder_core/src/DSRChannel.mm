#import "desktop_screen_recorder_core/DSRChannel.h"

#include <memory>
#include <string>

#include "backend.h"
#include "channel_codec.h"
#include "channel_handler.h"
#include "event_sink.h"
#include "main_queue_dispatcher.h"

@implementation DSRChannelError

- (instancetype)initWithCode:(NSString*)code message:(NSString*)message details:(id)details {
  if ((self = [super init])) {
    _code = [code copy];
    _message = [message copy];
    _details = details;
  }
  return self;
}

@end

NSObject* const DSRMethodNotImplemented = [[NSObject alloc] init];

namespace desktop_screen_recorder {
namespace {

// Passes events to the channel's current event sink.
class ChannelEventSink final : public IEventSink {
 public:
  explicit ChannelEventSink(DSRChannel* channel) : channel_(channel) {}

  void Send(id event) override {
    DSREventSink sink = channel_.eventSink;
    if (sink) sink(event);
  }

  void SendError(const RecorderError& error) override { Send(ToChannelError(error)); }

 private:
  // The channel owns this sink.
  __weak DSRChannel* channel_;
};

}  // namespace
}  // namespace desktop_screen_recorder

@implementation DSRChannel {
  std::unique_ptr<desktop_screen_recorder::ChannelHandler> _handler;
}

- (instancetype)init {
  using namespace desktop_screen_recorder;
  if ((self = [super init])) {
    _handler = std::make_unique<ChannelHandler>(std::make_unique<MainQueueDispatcher>(),
                                                std::make_unique<ChannelEventSink>(self),
                                                CreateBackend());
  }
  return self;
}

- (void)dealloc {
  [self close];
}

- (void)handleMethodCall:(NSString*)method arguments:(id)arguments reply:(DSRReply)reply {
  if (!_handler) return;
  _handler->HandleMethodCall(std::string(method.UTF8String ?: ""), arguments,
                             [reply](id result) { reply(result); });
}

- (void)close {
  _handler.reset();
}

@end
