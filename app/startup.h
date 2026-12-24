#pragma once
#include "appcontroller.h"
#include "exportcontroller.h"
#include "recorder.h"
#include <QQmlApplicationEngine>

namespace cutora {

// The whole application apart from main(), so that tests can run the real thing.
class Application {
public:
    Application();
    ~Application();
    bool show(const QVariantMap &windowProperties = {});
    QQmlApplicationEngine &engine() { return *m_engine; }
    Studio studio{nullptr};
    AppController app{&studio};

private:
    std::unique_ptr<QQmlApplicationEngine> m_engine;
};

} // namespace cutora
