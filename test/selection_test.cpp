#include "qtermwidget.h"
#include "TerminalDisplay.h"

#include <QApplication>
#include <QClipboard>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTest>
#include <unistd.h>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTermWidget term(0);
    QFont font(QStringLiteral("Monospace"), 10);
    font.setStyleHint(QFont::TypeWriter);
    term.setTerminalFont(font);
    term.setHistorySize(100);
    term.setScrollBarPosition(QTermWidget::ScrollBarRight);
    term.setMargin(1);
    term.resize(400, 300);
    term.show();
    term.startTerminalTeletype();
    auto *display = static_cast<Konsole::TerminalDisplay *>(term.focusProxy());
    auto *scroll = display->findChild<QScrollBar *>();
    if (!QTest::qWaitFor([&] { return term.screenColumnsCount() == display->columns()
                                  && term.screenLinesCount() == display->lines(); }))
        qFatal("Terminal did not resize");
    const int cols = term.screenColumnsCount();
    const QByteArray full(cols, 'X');
    QByteArray data = full + "\r\nbeta\r\n";
    for (int i = 0; i < 38; ++i)
        data += "row" + QByteArray::number(i) + "\r\n";
    data += QStringLiteral("a\u6f22bc\r\n").toUtf8();
    data += QByteArray(cols + 1, 'w') + "\r\nbottom";
    if (write(term.getPtySlaveFd(), data.constData(), data.size()) != data.size()
        || !QTest::qWaitFor([&] { return scroll->maximum() == 44 - term.screenLinesCount(); }))
        qFatal("Terminal output did not reach the display");

    auto mouse = [&](QEvent::Type type, QPoint cell, Qt::KeyboardModifiers mods) {
        QPoint p(1 + cell.x() * display->fontWidth(), 1 + cell.y() * display->fontHeight() + display->fontHeight()/2);
        QMouseEvent event(type, p, display->mapToGlobal(p),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, mods);
        QApplication::sendEvent(display, &event);
    };
    auto drag = [&](QPoint from, QList<QPoint> path, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        mouse(QEvent::MouseButtonPress, {cols-2, 0}, Qt::NoModifier);
        mouse(QEvent::MouseButtonRelease, {cols-2, 0}, Qt::NoModifier);
        mouse(QEvent::MouseButtonPress, from, mods);
        for (QPoint p : path)
            mouse(QEvent::MouseMove, p, mods);
        mouse(QEvent::MouseButtonRelease, path.last(), mods);
        return term.selectedTextForCopy();
    };
    auto check = [](const QString &got, const QString &expected) {
        if (got != expected)
            qFatal("Expected [%s], got [%s]", qPrintable(expected), qPrintable(got));
    };

    scroll->setValue(0);
    check(drag({0,0}, {{cols,0}}), QString::fromLatin1(full));
    check(drag({0,0}, {{0,1}}), QString::fromLatin1(full) + QLatin1Char('\n'));
    check(drag({cols,0}, {{1,1}}), QStringLiteral("\nb"));
    check(drag({1,1}, {{cols,0}}), QStringLiteral("\nb"));
    check(drag({0,1}, {{cols,0}}), QStringLiteral("\n"));
    check(drag({10,1}, {{12,1}}), QString());
    check(drag({10,1}, {{0,2}}), QStringLiteral("\n"));
    check(drag({0,1}, {{0,3}}, Qt::ControlModifier), QStringLiteral("betarow0"));
    term.copyClipboard();
    check(QApplication::clipboard()->text(), term.selectedTextForCopy());
    check(term.selectedText(true), QStringLiteral("beta\nrow0\n"));

    scroll->setValue(scroll->maximum());
    const int last = term.screenLinesCount() - 1;
    const int wide = last - 3;
    check(drag({2,wide}, {{5,wide}}), QStringLiteral("bc"));
    check(drag({0,wide}, {{1,wide+1}}, Qt::ControlModifier | Qt::AltModifier),
          QStringLiteral("a\u6f22\nww"));
    check(drag({cols,last-2}, {{1,last-1}}), QStringLiteral("w"));

    mouse(QEvent::MouseButtonPress, {0,last}, Qt::NoModifier);
    mouse(QEvent::MouseMove, {2,last}, Qt::NoModifier);
    check(term.selectedTextForCopy(), QStringLiteral("bo"));
    term.clearSelection(); // Same invalidation as output overwriting the highlight.
    mouse(QEvent::MouseMove, {4,last}, Qt::NoModifier);
    mouse(QEvent::MouseButtonRelease, {4,last}, Qt::NoModifier);
    check(term.selectedTextForCopy(), QStringLiteral("bott"));

    check(drag({0,last}, {{cols,last+1}}), QStringLiteral("bottom"));
    const int row = term.screenLinesCount() - 5;
    const int anchor = scroll->value() + row;
    drag({2,row}, {{2,row+1}, {2,-8}});
    int endRow, endCol;
    term.getSelectionEnd(endRow, endCol);
    if (endRow != anchor || endCol != 1)
        qFatal("Reversing the drag lost its offscreen anchor");

    scroll->setValue(scroll->maximum());
    term.setRenderTopOffset(-3 * display->fontHeight());
    drag({2,2}, {{2,-1}});
    if (scroll->value() != scroll->maximum() - 1)
        qFatal("Dragging above the visible rows did not scroll up one line");
    return 0;
}
