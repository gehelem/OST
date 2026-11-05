#include "stackaccumulator.h"

StackAccumulator::StackAccumulator(Mode mode) : mMode(mode)
{
}

void StackAccumulator::setMode(Mode mode)
{
    mMode = mode;
}

void StackAccumulator::reset()
{
    mAccumulator = cv::Mat();
    mSize = 0;
}

bool StackAccumulator::addFrame(const cv::Mat &frame)
{
    if (mSize == 0)
    {
        mAccumulator = frame.clone();
        mSize = 1;
        return true;
    }

    if (frame.size() != mAccumulator.size() || frame.type() != mAccumulator.type())
    {
        return false;
    }

    switch (mMode)
    {
        case Mode::Sum:
            mAccumulator += frame;
            break;
        case Mode::Mean:
            // Welford running mean: stack += (frame - stack) / (n+1).
            // Equivalent to (stack*n + frame)/(n+1) but doesn't grow a
            // stack*n term, so it doesn't re-accumulate rounding error
            // over a long session.
            mAccumulator += (frame - mAccumulator) / (mSize + 1);
            break;
        case Mode::Min:
            cv::min(mAccumulator, frame, mAccumulator);
            break;
        case Mode::Max:
            cv::max(mAccumulator, frame, mAccumulator);
            break;
    }

    mSize++;
    return true;
}

cv::Mat StackAccumulator::result() const
{
    return mAccumulator.clone();
}

int StackAccumulator::size() const
{
    return mSize;
}
