#pragma once
#include <QtGlobal>
#include <algorithm>
#include <functional>

namespace hdr {

// How many threads one parallelRows() call may use. Starts as the number of
// CPU cores. The thumbnail workers lower it: sixteen of them side by side
// would otherwise each try to fill the whole machine.
int parallelThreads();
void setParallelThreads(int threads);

// Runs fn(piece) for every piece in [0, pieces) on up to `threads` threads,
// the calling one included, and waits. The threads are kept for the next call:
// starting a hundred of them for every step of a large image takes longer than
// some of the steps.
void runPieces(int pieces, int threads, const std::function<void(int)> &fn);

// Runs fn(firstRow, lastRowExclusive) over [0, rows) on the CPU cores and waits.
// fn must only touch the rows it is given.
template <typename Fn>
void parallelRows(int rows, Fn &&fn, int minimumRowsPerTask = 16)
{
    if (rows <= 0)
        return;
    const int threads = parallelThreads();
    // More pieces than threads, so that a core that is busy with something
    // else does not hold everybody up at the end.
    const int pieces = threads == 1 ? 1 : std::clamp(rows / std::max(1, minimumRowsPerTask), 1, threads * 4);
    if (pieces == 1) {
        fn(0, rows);
        return;
    }
    runPieces(pieces, threads, [&](int piece) {
        fn(int(qint64(rows) * piece / pieces), int(qint64(rows) * (piece + 1) / pieces));
    });
}

} // namespace hdr
