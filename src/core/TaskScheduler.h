#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <QThreadPool>

namespace cao::core {

// Jeton d'annulation partageable entre l'appelant et la tâche.
class CancelToken {
public:
    CancelToken() : m_flag(std::make_shared<std::atomic_bool>(false)) {}
    void cancel() const { m_flag->store(true); }
    bool isCancelled() const { return m_flag->load(); }
private:
    std::shared_ptr<std::atomic_bool> m_flag;
};

// Pool de threads central : aucune tâche de calcul ne doit tourner sur le thread graphique.
class TaskScheduler {
public:
    static TaskScheduler& instance();

    int threadCount() const;
    void setThreadCount(int n);

    // Lance une tâche en arrière-plan. La tâche doit consulter le jeton régulièrement.
    void submit(std::function<void(const CancelToken&)> job, const CancelToken& token = CancelToken());
    bool waitForDone(int msecs = -1);

private:
    TaskScheduler();
    QThreadPool m_pool;
};

} // namespace cao::core
