// Grassfield Phone's backend (docs/specs/phone.md; ADR-0112, Q-171): a call placed by a phone connected with Grassfield Connect, through
// grassfield-connect (org.grassfield.Connect1 on the session bus). The contacts stay in that service, which gives five people at most for what is
// typed; nothing of a call is written on this computer, and nothing is remembered when the window closes.
#pragma once

#include "appearance.h"
#include "phonelogic.h"

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QVariantList>

#include <functional>

namespace phone {

class PhoneApp : public AppearanceSettings
{
    Q_OBJECT
    // What the window shows (stateOf(), phonelogic.h), and the name of the phone it speaks of.
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString phoneName READ phoneName NOTIFY stateChanged)
    // The phones that can call now: {id, name}, and the one that will.
    Q_PROPERTY(QVariantList phones READ phones NOTIFY stateChanged)
    Q_PROPERTY(QString phone READ phone WRITE setPhone NOTIFY stateChanged)
    // It gives its contacts.
    Q_PROPERTY(bool names READ names NOTIFY stateChanged)
    // What is typed, and the people it finds: {name, number, phone, phoneName}. `looking`: they are asked for.
    Q_PROPERTY(QString words READ words WRITE setWords NOTIFY wordsChanged)
    Q_PROPERTY(QVariantList people READ people NOTIFY peopleChanged)
    Q_PROPERTY(bool looking READ looking NOTIFY peopleChanged)
    // A call was asked for, and the phone has not answered yet.
    Q_PROPERTY(bool placing READ placing NOTIFY placingChanged)

public:
    explicit PhoneApp(const QDBusConnection &bus, QObject *parent = nullptr);

    QString state() const { return stateOf(m_lines, m_on); }
    QString phoneName() const;
    QVariantList phones() const;
    QString phone() const { return m_phone; }
    void setPhone(const QString &address);
    bool names() const;
    QString words() const { return m_words; }
    void setWords(const QString &words);
    QVariantList people() const;
    bool looking() const { return m_looking; }
    bool placing() const { return m_placing; }

    Q_INVOKABLE QString callable(const QString &typed) const { return phone::callable(typed); }
    Q_INVOKABLE bool isDigits(const QString &typed) const { return phone::isDigits(typed); }
    Q_INVOKABLE bool sameNumber(const QString &a, const QString &b) const { return phone::sameNumber(a, b); }
    // The phone chosen calls this number, and the sound comes to this computer. The menu bar shows the call.
    Q_INVOKABLE void place(const QString &number);
    // "connect" or "bluetooth".
    Q_INVOKABLE void openSettings(const QString &section);

    // Tests only.
    std::function<bool(const QString &program, const QStringList &args)> start;

public slots:
    void refresh();

signals:
    void stateChanged();
    void wordsChanged();
    void peopleChanged();
    void placingChanged();
    // The phone took the call, or did not: grassfield-connect says why in a notification.
    void placed(bool done);
    // One sentence to show.
    void failed(const QString &message);

private:
    using Answered = std::function<void(bool ok, const QString &text)>;
    void call(const QString &method, const QVariantList &arguments, int timeout, Answered answered);
    void setLines(const QList<Line> &lines, bool on);
    void look();
    const Line *line(const QString &address) const;

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    bool m_on = false;
    QList<Line> m_lines;
    QString m_phone;
    QString m_words;
    QList<Person> m_people;
    bool m_looking = false;
    bool m_placing = false;
    int m_askedState = 0;
    int m_askedPeople = 0;
};

} // namespace phone
