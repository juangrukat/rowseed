#import <Vision/Vision.h>
#include "organizer.h"
#include <QBuffer>

QStringList Organizer::classify(const QImage &image, QString &error)
{
    error.clear();
    QStringList labels;
    @autoreleasepool {
        if (@available(macOS 10.15, *)) {
            QBuffer buffer;
            buffer.open(QIODevice::WriteOnly);
            if (!image.save(&buffer, "PNG")) {
                error = "No image available.";
                return {};
            }
            NSData *data = [NSData dataWithBytes:buffer.data().constData() length:buffer.size()];
            VNImageRequestHandler *handler = [[VNImageRequestHandler alloc] initWithData:data options:@{}];
            VNClassifyImageRequest *request = [[VNClassifyImageRequest alloc] init];
            NSError *failure = nil;
            if ([handler performRequests:@[request] error:&failure]) {
                for (VNClassificationObservation *result in request.results) {
                    if (result.confidence >= 0.25)
                        labels << QString::fromUtf8(result.identifier.UTF8String).replace('_', ' ');
                    if (labels.size() == 5)
                        break;
                }
            } else {
                error = QString::fromUtf8(failure.localizedDescription.UTF8String);
            }
            [handler release];
            [request release];
        } else {
            error = "Image suggestions require macOS 10.15 or later.";
        }
    }
    return labels;
}
