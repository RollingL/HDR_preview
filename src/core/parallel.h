#pragma once
#include <QtGlobal>
#include <algorithm>
#include <thread>
#include <vector>

namespace hdr {

// Runs fn(firstRow, lastRowExclusive) over [0, rows) on all CPU cores and waits.
// fn must only touch the rows it is given.
template <typename Fn>
void parallelRows(int rows, Fn &&fn, int minimumRowsPerTask = 16)
{
    if (rows <= 0)
        return;
    const int cores = std::max(1u, std::thread::hardware_concurrency());
    const int tasks = std::clamp(rows / std::max(1, minimumRowsPerTask), 1, cores);
    if (tasks == 1) {
        fn(0, rows);
        return;
    }
    std::vector<std::thread> threads;
    threads.reserve(tasks - 1);
    for (int task = 1; task < tasks; ++task) {
        const int first = int(qint64(rows) * task / tasks);
        const int last = int(qint64(rows) * (task + 1) / tasks);
        threads.emplace_back([&fn, first, last] { fn(first, last); });
    }
    fn(0, int(qint64(rows) / tasks));
    for (auto &thread : threads)
        thread.join();
}

} // namespace hdr
