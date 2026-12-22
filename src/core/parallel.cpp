#include "parallel.h"
#include <QThreadPool>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace hdr {

namespace {

std::atomic_int chosenThreads = 0; // 0: not chosen, use every core

int coreCount()
{
    static const int cores = int(std::max(1u, std::thread::hardware_concurrency()));
    return cores;
}

// Never destroyed: a job may still be finishing in some other thread pool
// while the process shuts down.
QThreadPool &helpers()
{
    static QThreadPool *pool = [] {
        auto *created = new QThreadPool;
        created->setMaxThreadCount(coreCount());
        return created;
    }();
    return *pool;
}

struct Job {
    const std::function<void(int)> *fn = nullptr;
    int pieces = 0;
    std::atomic_int next = 0;
    int done = 0;
    std::mutex mutex;
    std::condition_variable finished;

    // Takes pieces until none are left. A helper that gets here late finds
    // nothing to do and never touches `fn`, which may be gone by then.
    void work()
    {
        for (int piece = next++; piece < pieces; piece = next++) {
            (*fn)(piece);
            const std::lock_guard lock(mutex);
            if (++done == pieces)
                finished.notify_one();
        }
    }
};

} // namespace

int parallelThreads()
{
    const int chosen = chosenThreads.load(std::memory_order_relaxed);
    return chosen > 0 ? chosen : coreCount();
}

void setParallelThreads(int threads)
{
    chosenThreads = std::max(1, threads);
}

void runPieces(int pieces, int threads, const std::function<void(int)> &fn)
{
    if (pieces <= 0)
        return;
    const auto job = std::make_shared<Job>();
    job->fn = &fn;
    job->pieces = pieces;
    // The calling thread does its share, so this also finishes when every
    // helper is busy with another image.
    for (int helper = 1; helper < std::min(pieces, threads); ++helper)
        helpers().start([job] { job->work(); });
    job->work();
    std::unique_lock lock(job->mutex);
    job->finished.wait(lock, [&] { return job->done == job->pieces; });
}

} // namespace hdr
