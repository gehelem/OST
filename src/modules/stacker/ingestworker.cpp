#include "ingestworker.h"
#include <fileio.h>

QVariant IngestWorker::process(const QVariant &item)
{
    QString path = item.toString();

    fileio image;
    if (!image.loadImage(path))
    {
        return QVariant();
    }

    emit previewReady(image.getRawQImage());

    return item;
}
