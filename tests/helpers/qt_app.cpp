// Small real Qt application used to drive the gcin input context through X11.
#include <QApplication>
#include <QLineEdit>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QWidget>
#include <QInputMethodEvent>
#include <QTimer>
#include <QFile>
#include <QTextStream>
#include <cstdio>

static void logline(const QString &s)
{
    QFile f(qEnvironmentVariable("QTAPP_LOG"));
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream o(&f);
        o << s << "\n";
    }
}

class Line : public QLineEdit {
public:
    using QLineEdit::QLineEdit;
protected:
    void inputMethodEvent(QInputMethodEvent *e) override {
        if (!e->preeditString().isEmpty() || !e->commitString().isEmpty())
            logline(QString("IM preedit='%1' commit='%2'").arg(e->preeditString(), e->commitString()));
        QLineEdit::inputMethodEvent(e);
    }
};

int main(int argc, char **argv)
{
    QApplication a(argc, argv);
    QWidget w;
    w.setWindowTitle("gcinqt");
    auto *l = new QVBoxLayout(&w);
    auto *line = new Line;
    if (qEnvironmentVariableIsSet("QTAPP_PASSWORD"))
        line->setEchoMode(QLineEdit::Password);
    auto *text = new QTextEdit;
    l->addWidget(line);
    l->addWidget(text);
    w.resize(500, 300);
    w.move(100, 100);

    QObject::connect(line, &QLineEdit::textChanged, [](const QString &s) { logline("LINE " + s); });
    QObject::connect(text, &QTextEdit::textChanged, [text] { logline("TEXT " + text->toPlainText()); });

    w.show();
    line->setFocus();
    logline(QString("START qt=%1 platform=%2 im=%3").arg(qVersion(), a.platformName(), qEnvironmentVariable("QT_IM_MODULE")));
    return a.exec();
}
