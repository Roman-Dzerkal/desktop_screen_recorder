#include "pasteboard_clipboard.h"

#import <AppKit/AppKit.h>

#include "cg_image.h"

namespace desktop_screen_recorder {

void PasteboardClipboard::SetImage(const BgraImage& image) {
  @autoreleasepool {
    const CfPtr<CGImageRef> cg_image = MakeCgImage(image);
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:cg_image.get()];
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    NSData* tiff = [rep TIFFRepresentation];
    NSPasteboard* pasteboard = NSPasteboard.generalPasteboard;
    [pasteboard clearContents];
    if (!png || !tiff || ![pasteboard setData:png forType:NSPasteboardTypePNG] ||
        ![pasteboard setData:tiff forType:NSPasteboardTypeTIFF]) {
      throw RecorderErrorException(ErrorCode::kFileAccessDenied,
                                   "Failed to put the image on the clipboard.");
    }
  }
}

}  // namespace desktop_screen_recorder
