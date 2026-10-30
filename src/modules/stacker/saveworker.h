#ifndef STACKER_SAVEWORKER_h_
#define STACKER_SAVEWORKER_h_

#include "queueworker.h"

// Save stage: writes the stack's linear result to FITS, overwriting
// the same file each time so it always reflects the current stack.
// Always the raw accumulation - stretch/levels/color balance are
// display-only and never persisted here (see
// notes/NOTES-backend-stacker-module.md).
class SaveWorker : public QueueWorker
{
        Q_OBJECT
    public:
        using QueueWorker::QueueWorker;

        // Set once, from Stacker::onAfterInit() - getWebroot() isn't
        // valid yet at construction time (Controller sets it right
        // after creating the module, not before).
        void setDestinationPath(const QString &path);

    signals:
        void saveFailed(QString path);
        // Emitted once the FITS is written - Stacker re-reads it on its
        // own thread (loadFits() there gives stats/histogram/stretch
        // via fileio::ImgStats()/getRawQImage(), the same pipeline
        // every other module already relies on).
        void saveComplete(QString path);

    protected:
        QVariant process(const QVariant &item) override;

    private:
        QString mDestinationPath;
};

#endif
