#include "startup.h"
#include "render/textrender.h"
#include "samples.h"
#include "views.h"
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QQuickWindow>

namespace cutora {

Application::Application() = default;
Application::~Application()
{
    ExportController::instance()->shutdown();
    m_engine.reset(); // the interface goes before what it shows
}

bool Application::show(const QVariantMap &windowProperties)
{
    QQuickStyle::setStyle("Basic");
    registerFonts(AppController::dataDir("fonts"));
    m_engine = std::make_unique<QQmlApplicationEngine>();
    m_engine->addImageProvider("thumb", new ThumbProvider);
    m_engine->addImageProvider("fx", new SampleProvider);
    m_engine->setInitialProperties(windowProperties);
    m_engine->loadFromModule("Cutora", "Main");
    return !m_engine->rootObjects().isEmpty();
}

} // namespace cutora
