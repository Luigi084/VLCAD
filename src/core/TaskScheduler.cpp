#include "TaskScheduler.h"
#include <QThread>

namespace cao::core {

TaskScheduler::TaskScheduler() {
    m_pool.setMaxThreadCount(qMax(2, QThread::idealThreadCount()));
}

TaskScheduler& TaskScheduler::instance() {
    static TaskScheduler s;
    return s;
}

int TaskScheduler::threadCount() const { return m_pool.maxThreadCount(); }

void TaskScheduler::setThreadCount(int n) { m_pool.setMaxThreadCount(qMax(1, n)); }

void TaskScheduler::submit(std::function<void(const CancelToken&)> job, const CancelToken& token) {
    m_pool.start([job = std::move(job), token]() { job(token); });
}

bool TaskScheduler::waitForDone(int msecs) { return m_pool.waitForDone(msecs); }

} // namespace cao::core
