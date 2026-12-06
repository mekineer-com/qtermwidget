#include "qtermwidget.h"
#include <QApplication>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QUrl>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTermWidget term(0);
    term.startTerminalTeletype();
    QWidget *display = term.focusProxy();
    if (!QMetaObject::invokeMethod(display, "setBracketedPasteMode", Q_ARG(bool, true)))
        return 1;
    QByteArray received;
    QObject::connect(&term, &QTermWidget::sendData,
                     [&](const char *data, int n) { received.append(data, n); });
    auto check = [&](QMimeData &mime, const QByteArray &expected) {
        received.clear();
        QDragEnterEvent enter({}, Qt::CopyAction, &mime, Qt::LeftButton, {});
        QDropEvent drop({}, Qt::CopyAction, &mime, Qt::LeftButton, {});
        QApplication::sendEvent(display, &enter);
        QApplication::sendEvent(display, &drop);
        return drop.isAccepted() && received == "\033[200~" + expected + "\033[201~";
    };
    QMimeData file, text;
    file.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/a b"))});
    const QByteArray bytes("a\0b", 3);
    text.setText(QString::fromUtf8(bytes));
    return check(file, "'/tmp/a b' ") && check(text, bytes) ? 0 : 1;
}
