// SPDX-License-Identifier: GPL-3.0-only
#include "backend.h"

#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickView>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("tailnet.ubapps"); // also names the app's data folder

    qmlRegisterUncreatableType<Backend>("Tailnet", 1, 0, "Backend", "Created in C++");
    Backend backend(app.applicationDirPath());

    QQuickView view;
    view.rootContext()->setContextProperty("backend", &backend);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl::fromLocalFile(app.applicationDirPath() + "/qml/Main.qml"));
    if (view.status() == QQuickView::Error)
        return 1;
    view.show();
    return app.exec();
}
