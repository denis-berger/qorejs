#pragma once

#include <QByteArray>
#include <QObject>
#include <QQmlEngine>   // QML_NAMED_ELEMENT
#include <QSize>

#include <memory>

class LocalTtyAnsiTty;

// `LocalTerminal`: the controlling terminal for a script, raw and without a Screen, to show a
// remote one (app/qorejs/remote-client.qml): its ANSI goes out with write(), the keys come in with
// input(). A handle on LocalTtyAnsiTty, which restores the terminal at a signal too.
//
// There is one controlling terminal in a process: not to be used beside a Screen that has it.
class TuiLocalTerminal : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LocalTerminal)
public:
    explicit TuiLocalTerminal(QObject* parent = nullptr);
    ~TuiLocalTerminal() override;

    // Raw mode and the alternate screen; from now on there are input() and resized(). The alternate
    // screen is left from here too, since a remote host that dies cannot do it. A second call does
    // nothing.
    Q_INVOKABLE void start();
    // Restores the terminal. A second call does nothing.
    Q_INVOKABLE void stop();

    // Asked for each time. 80 x 24 if it cannot be found out.
    Q_INVOKABLE int cols() const;
    Q_INVOKABLE int rows() const;
    Q_INVOKABLE bool isInteractive() const;   // isatty(stdout)

    // To stdout as it is, without a newline.
    Q_INVOKABLE bool write(const QByteArray& bytes);

    // A frame [type:u8][len:u32 BE][payload] (plans/011-tui-terminal-abstraction.md §4), of type 1
    // keys, 2 size or 3 handshake. Made here, since JS cannot tell the length of a QByteArray.
    Q_INVOKABLE QByteArray frame(int type, const QByteArray& payload);

signals:
    void input(const QByteArray& bytes);   // local raw keystrokes (start() on)
    void resized(int cols, int rows);      // SIGWINCH
    void closed();

private:
    std::unique_ptr<LocalTtyAnsiTty> m_tty;
};
