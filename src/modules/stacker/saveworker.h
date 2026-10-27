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
        // Re-reads the file just written and reports fileio's own
        // computed stats (same getStats() every other module already
        // uses, e.g. focus.cpp) - lets Gilles verify the stack result
        // actually changes from frame to frame.
        void statsReady(double min, double max, double mean);

    protected:
        QVariant process(const QVariant &item) override;

    private:
        QString mDestinationPath;
};

#endif
