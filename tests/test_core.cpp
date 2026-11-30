#include <QtTest>
#include <atomic>
#include "core/CommandRegistry.h"
#include "core/TaskScheduler.h"

using namespace cao::core;

class TestCore : public QObject {
    Q_OBJECT
private slots:
    void schedulerRunsAllJobs() {
        std::atomic_int count{0};
        auto& s = TaskScheduler::instance();
        for (int i = 0; i < 1000; ++i)
            s.submit([&](const CancelToken&) { ++count; });
        QVERIFY(s.waitForDone(10000));
        QCOMPARE(count.load(), 1000);
    }
    void cancelTokenIsObserved() {
        CancelToken t;
        std::atomic_bool sawCancel{false};
        auto& s = TaskScheduler::instance();
        s.submit([&](const CancelToken& tok) {
            while (!tok.isCancelled()) QThread::msleep(1);
            sawCancel = true;
        }, t);
        t.cancel();
        QVERIFY(s.waitForDone(5000));
        QVERIFY(sawCancel.load());
    }
    void registryExecutesAndRejects() {
        CommandRegistry r;
        r.add("ping", "test", [](const QStringList& a) { return CommandResult{true, a.join(',')}; });
        QCOMPARE(r.execute("PING a b").message, QString("a,b"));
        QVERIFY(!r.execute("inconnue").ok);
        QVERIFY(!r.execute("").ok);
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "test_core.moc"
