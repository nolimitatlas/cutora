#pragma once
#include <QThread>
#include <memory>

namespace cutora {

// A thread that runs one function. Always use this instead of std::thread: Qt
// (fonts, painting, signals) keeps data per thread and can only free it safely
// at the end of a QThread.
class Worker {
public:
    Worker() = default;
    template<class F> explicit Worker(const char *name, F &&f) : m_thread(QThread::create(std::forward<F>(f)))
    {
        m_thread->setObjectName(QLatin1String(name));
        m_thread->start();
    }
    Worker(Worker &&) = default;
    Worker &operator=(Worker &&o)
    {
        join();
        m_thread = std::move(o.m_thread);
        return *this;
    }
    ~Worker() { join(); }
    void join()
    {
        if (m_thread)
            m_thread->wait();
        m_thread.reset();
    }

private:
    std::unique_ptr<QThread> m_thread;
};

} // namespace cutora
