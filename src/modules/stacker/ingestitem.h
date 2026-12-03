#ifndef STACKER_INGESTITEM_h_
#define STACKER_INGESTITEM_h_

#include <QMetaType>
#include <QString>

// Pre-process stage input: a file path plus the session epoch it was
// captured under (see Stacker::mEpoch) - carried through to StackerFrame
// so the align+stack stage can tell a frame captured before the last
// Stop apart from one belonging to the current session.
struct IngestItem
{
    QString path;
    quint64 epoch = 0;
};

Q_DECLARE_METATYPE(IngestItem)

#endif
