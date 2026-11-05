#ifndef STACKACCUMULATOR_h_
#define STACKACCUMULATOR_h_

#include <opencv2/core.hpp>

// Incremental (Welford-style) frame accumulation: O(1) per frame
// regardless of how many are already stacked, never re-scans
// history. See notes/NOTES-backend-stacker-module.md for the
// rationale, including why median has no exact incremental update
// and is not offered here.
class StackAccumulator
{
    public:
        enum class Mode { Sum, Mean, Min, Max };

        explicit StackAccumulator(Mode mode = Mode::Mean);

        void setMode(Mode mode);
        void reset();

        // Adds a frame to the running accumulation. Returns false
        // (frame dropped, accumulation unchanged) if its shape/type
        // doesn't match what's already accumulated.
        bool addFrame(const cv::Mat &frame);

        // Always a clone - callers must not get a live alias of the
        // internal buffer, since addFrame() keeps mutating it in
        // place on whichever thread owns this accumulator.
        cv::Mat result() const;

        int size() const;

    private:
        Mode mMode;
        cv::Mat mAccumulator;
        int mSize = 0;
};

#endif
