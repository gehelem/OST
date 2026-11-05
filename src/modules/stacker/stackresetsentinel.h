#ifndef STACKER_STACKRESETSENTINEL_h_
#define STACKER_STACKRESETSENTINEL_h_

#include <QMetaType>

// Pushed onto the align+stack queue (instead of calling into
// StackAccumulator directly) so the reset happens in order, on the
// worker's own thread, right alongside whatever frames were already
// queued - never racing against addFrame() running concurrently.
struct StackResetSentinel
{
};

Q_DECLARE_METATYPE(StackResetSentinel)

#endif
