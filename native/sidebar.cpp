#include <QtWidgets>
#include <QAccessible>
#include <QElapsedTimer>
#include <QImageReader>
#include <QMimeData>
#include <QStylePlugin>
#include <QPluginLoader>
#include <QUuid>
#include <algorithm>
#include <functional>
#include <utility>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QStringConverter>

// QtGui test entry point for offscreen keyboard dispatch.
Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *,QEvent::Type,int,Qt::KeyboardModifiers,
                                   const QString &text={},bool autorepeat=false,ushort count=1);
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow *,const QPointF &local,const QPointF &global,Qt::MouseButtons state,
                                     Qt::MouseButton button,QEvent::Type,Qt::KeyboardModifiers,int timestamp);

static constexpr auto sidebarVersion = CODEX_SIDEBAR_VERSION;

static QString configPath() {
    const auto overridePath = qEnvironmentVariable("TEXSTUDIO_CODEX_SIDEBAR_CONFIG");
    return overridePath.isEmpty() ? QCoreApplication::applicationDirPath()+"/codex-sidebar.json" : overridePath;
}

static QJsonObject configuration() {
    QFile file(configPath());
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

static void writeJson(const QString &path, const QJsonObject &value) {
    if (path.isEmpty()) return;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(value).toJson()); file.commit();
    }
}

#include "appearance.inc"
#include "panel.inc"
#include "edit_origin.inc"
#include "editor_plan.inc"
#include "edit_receipt.inc"
#include "build_integration.inc"
#include "model_picker.inc"
#include "conversation_tabs.inc"
#include "controller.inc"

static void attachWhenReady() {
    if (!qApp || qApp->property("codexSidebarWaiting").toBool()) return;
    qApp->setProperty("codexSidebarWaiting",true);
    auto *timer = new QTimer(qApp);
    auto attempts = QSharedPointer<int>::create(0);
    QObject::connect(timer,&QTimer::timeout,qApp,[timer,attempts] {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            auto *window = qobject_cast<QMainWindow*>(widget);
            if (window && QString(window->metaObject()->className())=="Texstudio") {
                if (!window->findChild<SidebarController*>()) {
                    auto cfg=configuration();
                    if(cfg.value("highlightWindowsStyle").toBool())qApp->setStyleSheet(
                        "QTabBar::tab:selected{background:palette(highlight);color:palette(highlighted-text);font-weight:bold;}"
                        "QTabBar::tab:!selected{background:palette(window);color:palette(window-text);}"
                        "QDockWidget::title{background:palette(highlight);color:palette(highlighted-text);padding:3px;}");
                    new SidebarController(window,cfg);
                }
                timer->stop();timer->deleteLater();return;
            }
        }
        if (++*attempts>120) {timer->stop();timer->deleteLater();}
    });
    timer->start(100);
}

class CodexStylePlugin : public QStylePlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QStyleFactoryInterface" FILE "codexstyle.json")
public:
    QStyle *create(const QString &key) override {
        if (key.compare("codexsidebar",Qt::CaseInsensitive)!=0) return nullptr;
        QStyle *base = nullptr;
        QString requested = configuration().value("baseStyle").toString();
        QStringList choices = {requested,"windows11","windowsvista","Fusion"};
        for (const auto &choice:choices) {
            if (!choice.isEmpty() && choice.compare("codexsidebar",Qt::CaseInsensitive)!=0) base=QStyleFactory::create(choice);
            if(base)break;
        }
        QTimer::singleShot(0,qApp,attachWhenReady);
        return base;
    }
};

#include "moc_panel.cpp"
#include "moc_build_integration.cpp"
#include "moc_controller.cpp"
#include "moc_sidebar.cpp"
