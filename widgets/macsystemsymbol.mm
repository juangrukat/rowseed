#import <AppKit/AppKit.h>

#include <QPixmap>
#include <QString>

QPixmap macSystemSymbol(const QString &name)
{
    if (@available(macOS 11.0, *)) {
        @autoreleasepool {
            NSString *symbolName = [NSString stringWithUTF8String:name.toUtf8().constData()];
            NSImage *symbol = [NSImage imageWithSystemSymbolName:symbolName accessibilityDescription:nil];
            if (!symbol)
                return {};
            NSImageSymbolConfiguration *style = [NSImageSymbolConfiguration
                configurationWithPointSize:32 weight:NSFontWeightRegular];
            NSImage *configured = [symbol imageWithSymbolConfiguration:style];
            NSImage *canvas = [[NSImage alloc] initWithSize:NSMakeSize(48, 48)];
            [canvas lockFocus];
            const NSSize size = [configured size];
            [configured drawInRect:NSMakeRect((48 - size.width) / 2, (48 - size.height) / 2,
                                              size.width, size.height)
                          fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1];
            [canvas unlockFocus];
            NSData *image = [canvas TIFFRepresentation];
            QPixmap result;
            if (image)
                result.loadFromData(static_cast<const uchar *>([image bytes]), [image length], "TIFF");
            [canvas release];
            return result;
        }
    }
    return {};
}
