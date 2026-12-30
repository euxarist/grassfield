// The link of a phone's calls (docs/specs/connect.md, "Calls"): a phone that rings here by its notifications and never opens that link by
// itself, on a private bus with a pretend bluetoothd, and PipeWire's Telephony service, which serves the calls once the link is open.
#include "bluetooth.h"

#include <QJsonArray>
#include <QJsonObject>

#include <gtest/gtest.h>

using namespace gf::connect;
using namespace gf::connect::pretend;

namespace {

    const QString kCallsOf = QStringLiteral("0000111f-0000-1000-8000-00805f9b34fb");

    // org.pipewire.Telephony with one phone, once its link is open.
    class FakeTelephony : public QDBusVirtualObject {
      public:
        using Interfaces = FakeBluez::Interfaces;
        using Objects    = FakeBluez::Objects;

        explicit FakeTelephony(const QDBusConnection& bus) : m_bus(bus) { m_bus.registerVirtualObject(kRoot, this, QDBusConnection::SubPath); }
        ~FakeTelephony() override {
            m_bus.unregisterService(QStringLiteral("org.pipewire.Telephony"));
            m_bus.unregisterObject(kRoot, QDBusConnection::UnregisterTree);
        }
        bool starts() { return m_bus.registerService(QStringLiteral("org.pipewire.Telephony")); }

        void opens() {
            open = true;
            added(kRoot, kPhone, phone());
        }
        void closes() {
            open = false;
            removed(kRoot, kPhone, QStringLiteral("org.pipewire.Telephony.AudioGateway1"));
        }
        // The phone sends its call's sound here.
        void sounds() {
            QDBusMessage changed = QDBusMessage::createSignal(kPhone, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
            changed.setArguments({QStringLiteral("org.pipewire.Telephony.AudioGatewayTransport1"), QVariantMap{{QStringLiteral("State"), QStringLiteral("active")}}, QStringList()});
            m_bus.send(changed);
        }
        // "": it ends.
        void call(const QString& state, const QString& number = {}) {
            const bool known = !m_state.isEmpty();
            m_state          = state;
            m_number         = number;
            if (state.isEmpty())
                return removed(kPhone, kCall, QStringLiteral("org.pipewire.Telephony.Call1"));
            if (!open)
                return;
            if (!known)
                return added(kPhone, kCall, call());
            QDBusMessage changed = QDBusMessage::createSignal(kCall, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
            changed.setArguments({QStringLiteral("org.pipewire.Telephony.Call1"), QVariantMap{{QStringLiteral("State"), state}}, QStringList()});
            m_bus.send(changed);
        }

        QString introspect(const QString&) const override { return {}; }
        bool    handleMessage(const QDBusMessage& asked, const QDBusConnection& bus) override {
            if (asked.member() == QLatin1String("GetManagedObjects")) {
                Objects objects;
                if (asked.path() == kRoot && open)
                    objects[QDBusObjectPath(kPhone)] = phone();
                if (asked.path() == kPhone && !m_state.isEmpty())
                    objects[QDBusObjectPath(kCall)] = call();
                return bus.send(asked.createReply(QVariant::fromValue(objects)));
            }
            acts.append(asked.member() == QLatin1String("Set") ? (asked.arguments().value(2).value<QDBusVariant>().variant().toBool() ? QStringLiteral("refuse") : QStringLiteral("allow")) : asked.member());
            return bus.send(asked.createReply());
        }

        bool        open = false;
        QStringList acts;

      private:
        const QString kRoot = QStringLiteral("/org/pipewire/Telephony"), kPhone = kRoot + QStringLiteral("/ag0"), kCall = kPhone + QStringLiteral("/call1");

        Interfaces phone() const {
            return {{QStringLiteral("org.pipewire.Telephony.AudioGateway1"), {{QStringLiteral("Address"), QStringLiteral("AA:BB:CC:DD:EE:0F")}}},
                    {QStringLiteral("org.pipewire.Telephony.AudioGatewayTransport1"), {{QStringLiteral("State"), QStringLiteral("idle")}, {QStringLiteral("RejectSCO"), false}}}};
        }
        Interfaces call() const {
            return {{QStringLiteral("org.pipewire.Telephony.Call1"), {{QStringLiteral("LineIdentification"), m_number}, {QStringLiteral("Name"), QString()}, {QStringLiteral("State"), m_state}}}};
        }
        void added(const QString& from, const QString& path, const Interfaces& interfaces) {
            QDBusMessage message = QDBusMessage::createSignal(from, QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("InterfacesAdded"));
            message.setArguments({QVariant::fromValue(QDBusObjectPath(path)), QVariant::fromValue(interfaces)});
            m_bus.send(message);
        }
        void removed(const QString& from, const QString& path, const QString& interface) {
            QDBusMessage message = QDBusMessage::createSignal(from, QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("InterfacesRemoved"));
            message.setArguments({QVariant::fromValue(QDBusObjectPath(path)), QStringList{interface}});
            m_bus.send(message);
        }

        QDBusConnection m_bus;
        QString         m_state, m_number;
    };

    class OnTheLink : public OnBluetooth {
      protected:
        // An iPhone that was added and is heard. `calls`: it says that it has calls to give.
        void heard(bool calls = true) {
            if (calls)
                bluez->uuids.append(kCallsOf);
            pipewire = std::make_unique<FakeTelephony>(*m_theirs);
            added();
            QObject::connect(activities.get(), &Activities::message, activities.get(), [this](const QJsonObject& line) {
                if (line.value(QLatin1String("type")).toString() == QLatin1String("ongoing"))
                    said = line;
            });
            bluez->tell(0, 0, 1);
            ASSERT_TRUE(is(PhoneAlerts::Phone::State::Live));
            bluez->opened = [this] { pipewire->opens(); };
            telephony->start();
            ASSERT_TRUE(pipewire->starts());
        }
        // It notifies a call: Answer and Decline under its own words.
        void notifies(const QByteArray& app = "com.apple.mobilephone", quint32 id = 9) {
            bluez->news[id] = {app, "Ama Mensah", "Appel entrant", at(0), "R\xc3\xa9pondre", "Refuser"};
            bluez->tell(0, 8 | 16, id, 1);
        }
        QString word(const char* field) const { return said.value(QLatin1String(field)).toString(); }
        bool    phase(const char* name) {
            return waitFor([&] { return word("phase") == QLatin1String(name); });
        }
        bool ends() {
            pipewire->call({});
            return waitFor([this] { return telephony->calls(telephony->gateways().first().path).isEmpty(); });
        }
        void clicks(uint number, const char* action) { says("ActionInvoked", {number, QLatin1String(action)}); }
        void TearDown() override {
            pipewire.reset();
            OnBluetooth::TearDown();
        }

        // What the person was told of a sound that stayed on the phone.
        bool told() const {
            return std::any_of(server.shown.cbegin(), server.shown.cend(), [](const QVariantList& s) { return s.value(3).toString().startsWith(QLatin1String("The sound of the call")); });
        }
        bool open() {
            return waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Open && calls->showsFrom(bluez->kAddress); }, CallLink::kSettleMs + 1500);
        }

        const QString                  kOpen = QStringLiteral("ConnectProfile 0000111f"), kLeave = QStringLiteral("DisconnectProfile 0000110a"), kClose = QStringLiteral("DisconnectProfile 0000111f");
        std::unique_ptr<FakeTelephony> pipewire;
        QJsonObject                    said; // the call, as the menu bar has it
    };

    // The phone is connected and does not open it: this computer does, once, and for the calls alone.
    TEST_F(OnTheLink, IsOpenedToAPhoneThatIsHere) {
        heard();
        EXPECT_TRUE(waitFor([this] { return !calls->phones().isEmpty() && calls->phones().first().link == CallLink::State::Opening; }));
        ASSERT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Open; }));
        EXPECT_EQ(bluez->links, QStringList{kOpen});
        ASSERT_TRUE(waitFor([this] { return pipewire->acts == QStringList{QStringLiteral("refuse")}; })); // no sound before someone answers here
        EXPECT_EQ(calls->phones().first().link, CallLink::State::Open);
        // What it plays comes along: nobody asked for it.
        bluez->plays();
        ASSERT_TRUE(waitFor([this] { return bluez->links == QStringList({kOpen, kLeave}); }));
        // Somebody closes the link on the phone, which stays there: it is not opened again until the phone rings, or comes back.
        pipewire->closes();
        ASSERT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Closed; }));
        EXPECT_FALSE(waitFor([this] { return bluez->links.count(kOpen) > 1; }, CallLink::kFirstMs + 500));
        bluez->leaves();
        ASSERT_TRUE(waitFor([this] { return !bluetooth->phones().first().connected && phones->phones().first().state == PhoneAlerts::Phone::State::Away; }));
        comes(QStringLiteral("service0020"));
        EXPECT_TRUE(open());
        EXPECT_EQ(bluez->links.count(kOpen), 2);
    }

    // Too far for its calls, near enough for its notifications: nobody closed anything, so the link is asked for again. Which of the two
    // ends is heard first does not matter.
    TEST_F(OnTheLink, ALinkThatWasLostIsOpenedAgain) {
        bluez->classic = false;
        heard();
        for (const int times : {1, 2, 3}) {
            ASSERT_TRUE(waitFor([&] { return bluez->links.count(kOpen) == times && link->state(bluez->kAddress) == CallLink::State::Open; }, 2 * CallLink::kFirstMs + 1000)) << times;
            bluez->usual();
            ASSERT_TRUE(waitFor([this] { return bluetooth->phones().first().usual(); }));
            if (times == 3)
                break;
            if (times == 1)
                pipewire->closes();
            bluez->usual("Timeout");
            waitFor([] { return false; }, 50);
            if (times == 2)
                pipewire->closes();
        }
        ASSERT_FALSE(waitFor([] { return false; }, CallLink::kTogetherMs));
        // Somebody closed it on the phone. Nothing uses the usual link any more: bluetoothd closes it too, and that is no reason to ask.
        pipewire->closes();
        ASSERT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Closed; }));
        bluez->usual("Local");
        EXPECT_FALSE(waitFor([this] { return bluez->links.count(kOpen) > 3; }, CallLink::kFirstMs));
    }

    // A link that rises for our request and falls with it is not one that was lost: the next tries come later and later. Nor is it one that
    // the phone closed.
    TEST_F(OnTheLink, ARefusalIsNotALoss) {
        bluez->classic   = false;
        bluez->linkError = QStringLiteral("br-connection-refused");
        bluez->falls     = "Remote";
        heard();
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 1; }));
        ASSERT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Closed; }));
        EXPECT_EQ(calls->phones().first().link, CallLink::State::Closed);
        bluez->falls = "Authentication";
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 2; }, CallLink::kFirstMs + 1000));
        EXPECT_FALSE(waitFor([this] { return bluez->links.size() == 3; }, CallLink::kFirstMs + 2000));
        // The person disconnects it, a moment after a failure: heard all the same.
        bluez->parts("org.bluez.Device1", "Local");
        EXPECT_FALSE(waitFor([this] { return bluez->links.size() == 3; }, CallLink::kFirstMs));
    }

    // The person disconnects the phone here. Its notifications come back by themselves, its calls only when it rings.
    TEST_F(OnTheLink, APhoneThatWasLetGoIsLeftAlone) {
        heard();
        ASSERT_TRUE(open());
        pipewire->closes();
        bluez->parts("org.bluez.Device1", "Local");
        bluez->leaves();
        ASSERT_TRUE(waitFor([this] { return !bluetooth->phones().first().connected && phones->phones().first().state == PhoneAlerts::Phone::State::Away; }));
        comes(QStringLiteral("service0020"));
        link->look();
        EXPECT_FALSE(waitFor([this] { return bluez->links.size() > 1; }, CallLink::kSettleMs + 1000));
        bluez->tell(0, 0, 1);
        ASSERT_TRUE(is(PhoneAlerts::Phone::State::Live));
        notifies();
        EXPECT_TRUE(waitFor([this] { return bluez->links == QStringList({kOpen, kOpen}); }, 1000));
    }

    // Never to a phone whose calls the person switched off, nor to one that has none to give.
    TEST_F(OnTheLink, IsNotOpenedUnasked) {
        heard();
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        EXPECT_FALSE(waitFor([this] { return !bluez->links.isEmpty(); }, CallLink::kNearMs + 500));
        notifies();
        ASSERT_TRUE(shown(1));
        EXPECT_FALSE(waitFor([this] { return !bluez->links.isEmpty(); }, 300));
        // Switched on, it does not wait.
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, true), QString());
        EXPECT_TRUE(waitFor([this] { return bluez->links == QStringList{kOpen}; }, 500));
        // Switched off, the phone does not keep this computer as its hands-free set.
        ASSERT_TRUE(open());
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        EXPECT_TRUE(waitFor([this] { return bluez->links == QStringList({kOpen, kClose}); }, 500));
        EXPECT_EQ(calls->setAllowed(QStringLiteral("AA:BB:CC:DD:EE:01"), false), QStringLiteral("unknown"));
    }

    const QByteArray kAma = "BEGIN:VCARD\r\nVERSION:3.0\r\nFN:Ama Mensah\r\nTEL;TYPE=CELL:+237 6 99 12 34 56\r\nEND:VCARD\r\n";
    const QString    kAsked = QStringLiteral("pbap AA:BB:CC:DD:EE:0F");

    // Bluetooth says a number and nothing else: the phone's contacts have the name, for a call that comes and for one that is made there.
    TEST_F(OnTheLink, ACallHasTheNameOfTheContacts) {
        obex->book = kAma;
        ASSERT_TRUE(obex->starts());
        heard();
        ASSERT_TRUE(open());
        ASSERT_TRUE(waitFor([this] { return obex->closed.size() == 1; })); // read, and the phone has its session back
        EXPECT_EQ(obex->opened, QStringList{kAsked});
        for (const QString& file : std::as_const(obex->files))
            EXPECT_FALSE(QFile::exists(file)) << qPrintable(file);
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("699123456"));
        ASSERT_TRUE(phase("ringing"));
        EXPECT_EQ(word("title"), QStringLiteral("Ama Mensah"));
        ASSERT_TRUE(ends());
        pipewire->call(QStringLiteral("dialing"), QStringLiteral("+237699123456"));
        ASSERT_TRUE(phase("dialing"));
        EXPECT_EQ(word("title"), QStringLiteral("Ama Mensah"));
        ASSERT_TRUE(ends());
        // Nobody's: the number, and what is known is not read again for it.
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("+33102030405"));
        ASSERT_TRUE(phase("ringing"));
        EXPECT_EQ(word("title"), QStringLiteral("+33102030405"));
        EXPECT_TRUE(calls->phones().first().names);
        EXPECT_EQ(obex->opened, QStringList{kAsked});
        pipewire->call({});
        // They go with the phone.
        pipewire->closes();
        EXPECT_TRUE(waitFor([this] { return books->nameOf(bluez->kAddress, QStringLiteral("699123456")).isEmpty(); }));
    }

    // Somebody is found by their name, however it is typed, or by their number, to be called.
    TEST_F(OnTheLink, TheContactsCanBeCalled) {
        obex->book = kAma + QByteArray("BEGIN:VCARD\r\nVERSION:3.0\r\nFN:\xc3\x89wa Ndongo\r\nTEL:+237 677 00 00 01\r\nTEL:677000001\r\nTEL:222 30 40 50\r\nTEL:*123#\r\nEND:VCARD\r\n");
        ASSERT_TRUE(obex->starts());
        heard();
        ASSERT_TRUE(open());
        ASSERT_TRUE(waitFor([this] { return !calls->callees(QStringLiteral("ama")).isEmpty(); }));
        const auto found = [this](const char* words) {
            QStringList out;
            for (const Calls::Callee& callee : calls->callees(QString::fromUtf8(words)))
                out.append(callee.name + QLatin1Char(' ') + callee.number);
            return out;
        };
        const QStringList ewa{QStringLiteral("Éwa Ndongo +237677000001"), QStringLiteral("Éwa Ndongo 222304050")};
        EXPECT_EQ(found("ewa"), ewa);
        EXPECT_EQ(found("NDON éw"), ewa);
        EXPECT_EQ(found("677 000"), ewa.mid(0, 1));
        EXPECT_EQ(calls->callees(QStringLiteral("ewa")).first().address, bluez->kAddress);
        EXPECT_EQ(calls->calleesFor(QStringLiteral("677")), (QJsonArray{QJsonObject{{QStringLiteral("name"), QString::fromUtf8("\xc3\x89wa Ndongo")}, {QStringLiteral("number"), QStringLiteral("+237677000001")}, {QStringLiteral("phone"), bluez->kAddress}}}));
        for (const char* nobody : {"", " ", "dongo", "ewa mensah", "12", "*"})
            EXPECT_TRUE(found(nobody).isEmpty()) << nobody;
        // They go with the phone, and with its calls.
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        EXPECT_TRUE(found("ewa").isEmpty());
        obex->book = kAma;
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, true), QString());
        EXPECT_TRUE(waitFor([this] { return !calls->callees(QStringLiteral("ama")).isEmpty(); }));
        EXPECT_TRUE(found("ewa").isEmpty());
    }

    // Its owner has not allowed them yet: it is asked a few times, then once more for a number that nobody knows, and the call that rings
    // takes its name.
    TEST_F(OnTheLink, ContactsAllowedLaterNameTheCallThatRings) {
        obex->book    = kAma;
        obex->refuses = {QStringLiteral("pbap")};
        ASSERT_TRUE(obex->starts());
        heard();
        books->setTimes(20);
        ASSERT_TRUE(open());
        ASSERT_TRUE(waitFor([this] { return obex->opened.size() == PhoneBooks::kTries; }));
        EXPECT_TRUE(waitFor([this] { return !calls->phones().first().names; }));
        EXPECT_FALSE(waitFor([this] { return obex->opened.size() > PhoneBooks::kTries; }, 200));
        obex->refuses.clear();
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("0699123456"));
        ASSERT_TRUE(phase("ringing"));
        EXPECT_TRUE(waitFor([this] { return word("title") == QStringLiteral("Ama Mensah"); }));
        EXPECT_EQ(obex->opened.size(), PhoneBooks::kTries + 1);
        EXPECT_TRUE(calls->phones().first().names);
    }

    // A phone that gives nobody has not said yes, and obexd does not run while it is not asked.
    TEST_F(OnTheLink, ContactsOfNobodyAreARefusal) {
        const QString start = QStringLiteral("StartUnit ") + Obex::kUnit, stop = QStringLiteral("StopUnit ") + Obex::kUnit;
        obex->book = "BEGIN:VCARD\r\nVERSION:3.0\r\nFN:Moi\r\nEND:VCARD\r\n";
        heard();
        books->setTimes(300);
        ASSERT_TRUE(open());
        ASSERT_TRUE(waitFor([&] { return units == QStringList{start}; }));
        ASSERT_TRUE(obex->starts());
        ASSERT_TRUE(waitFor([&] { return units == QStringList({start, stop}); }));
        EXPECT_FALSE(calls->phones().first().names);
        EXPECT_EQ(obex->opened.size(), 1);
        ASSERT_TRUE(waitFor([this] { return obex->closed.size() == PhoneBooks::kTries; }));
        obex->book = kAma;
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("0699123456"));
        EXPECT_TRUE(waitFor([this] { return word("title") == QStringLiteral("Ama Mensah"); }));
        EXPECT_TRUE(calls->phones().first().names);
    }

    // Switched off while they come, nothing of them stays on this computer.
    TEST_F(OnTheLink, ContactsThatWereComingLeaveNoFile) {
        obex->book = kAma;
        obex->end.clear();
        ASSERT_TRUE(obex->starts());
        heard();
        ASSERT_TRUE(open());
        ASSERT_TRUE(waitFor([this] { return obex->files.size() == 1; }));
        ASSERT_TRUE(QFile::exists(obex->files.first()));
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); // these tests have no loop that does it
        EXPECT_TRUE(waitFor([this] { return obex->closed.size() == 1 && !QFile::exists(obex->files.first()); }));
    }

    // The phone asks its owner. Switched off and on meanwhile, it is not asked twice: obexd would not answer. Off when it says yes, nothing is
    // read, and it has its session back.
    TEST_F(OnTheLink, ContactsThatAreAskedForAreAskedOnce) {
        obex->book = kAma;
        obex->asks = true;
        ASSERT_TRUE(obex->starts());
        heard();
        ASSERT_TRUE(open());
        ASSERT_TRUE(waitFor([this] { return obex->opened.size() == 1; }));
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, true), QString());
        obex->allows();
        ASSERT_TRUE(waitFor([this] { return !books->nameOf(bluez->kAddress, QStringLiteral("699123456")).isEmpty(); }));
        EXPECT_EQ(obex->opened, QStringList{kAsked});
        EXPECT_TRUE(waitFor([this] { return obex->closed.size() == 1; }));
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        obex->asks = true;
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, true), QString());
        ASSERT_TRUE(waitFor([this] { return obex->opened.size() == 2; }));
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        obex->allows();
        EXPECT_TRUE(waitFor([this] { return obex->closed.size() == 2; }));
        EXPECT_EQ(obex->files.size(), 1);
        EXPECT_TRUE(books->of(bluez->kAddress).people().isEmpty());
    }

    // The same when this service stops.
    TEST_F(OnTheLink, ContactsThatNobodyWaitsForAreClosed) {
        obex->asks = true;
        ASSERT_TRUE(obex->starts());
        heard();
        ASSERT_TRUE(open());
        ASSERT_TRUE(waitFor([this] { return obex->opened.size() == 1; }));
        phones.reset();
        texts.reset();
        calls.reset();
        books.reset();
        obex->allows();
        EXPECT_TRUE(waitFor([this] { return obex->closed.size() == 1; }));
    }

    // obexd runs while they are read, and no longer. Without the calls they are neither read nor kept.
    TEST_F(OnTheLink, ContactsAreReadForTheCallsAlone) {
        const QString start = QStringLiteral("StartUnit ") + Obex::kUnit, stop = QStringLiteral("StopUnit ") + Obex::kUnit;
        obex->book = kAma;
        heard();
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        pipewire->opens();
        ASSERT_TRUE(waitFor([this] { return !telephony->gateways().isEmpty(); }));
        EXPECT_FALSE(waitFor([this] { return !units.isEmpty(); }, 200));
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, true), QString());
        ASSERT_TRUE(waitFor([&] { return units == QStringList{start}; }));
        ASSERT_TRUE(obex->starts());
        ASSERT_TRUE(waitFor([&] { return units == QStringList({start, stop}); }));
        EXPECT_EQ(books->nameOf(bluez->kAddress, QStringLiteral("699123456")), QStringLiteral("Ama Mensah"));
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        EXPECT_TRUE(books->of(bluez->kAddress).people().isEmpty());
        EXPECT_EQ(obex->opened, QStringList{kAsked});
    }

    // Another computer offers the same profile, and a phone can be blocked.
    TEST_F(OnTheLink, IsOpenedToAPhoneAlone) {
        bluez->uuids = QStringList{kCallsOf};
        bluez->icon  = QStringLiteral("computer");
        pipewire     = std::make_unique<FakeTelephony>(*m_theirs);
        start();
        telephony->start();
        ASSERT_TRUE(pipewire->starts());
        bluez->connects();
        bluez->pairs(bluez->uuids);
        EXPECT_FALSE(waitFor([this] { return !bluez->links.isEmpty(); }, CallLink::kNearMs + 500));
        EXPECT_TRUE(calls->phones().isEmpty());
        bluez->says({{QStringLiteral("Icon"), QStringLiteral("phone")}, {QStringLiteral("Blocked"), true}});
        EXPECT_FALSE(waitFor([this] { return !calls->phones().isEmpty() || !bluez->links.isEmpty(); }, CallLink::kSettleMs + 500));
        bluez->says({{QStringLiteral("Blocked"), false}});
        EXPECT_TRUE(waitFor([this] { return !calls->phones().isEmpty() && calls->phones().first().link == CallLink::State::Opening; }));
    }

    TEST_F(OnTheLink, AMusicOfTheirOwnIsLeftAlone) {
        heard();
        bluez->plays();
        pipewire->opens(); // the phone opened it
        ASSERT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Open; }));
        bluez->plays();
        EXPECT_FALSE(waitFor([this] { return !bluez->links.isEmpty(); }, CallLink::kNearMs + 500));
    }

    // It was connected by the person, for its music: this computer waits for it to open the link itself, and what comes after is not ours to
    // take away either.
    TEST_F(OnTheLink, TheMusicOfAPhoneThatWasConnectedIsLeftAlone) {
        bluez->classic = true;
        heard();
        EXPECT_FALSE(waitFor([this] { return !bluez->links.isEmpty(); }, CallLink::kSettleMs + 1500));
        ASSERT_TRUE(waitFor([this] { return bluez->links == QStringList{kOpen}; }, CallLink::kItselfMs));
        bluez->plays();
        EXPECT_FALSE(waitFor([this] { return bluez->links.contains(kLeave); }, 500));
    }

    // The phone was in a call when the link came, and sent the sound before it was told not to: the link goes, and the sound with it.
    TEST_F(OnTheLink, ASoundThatNobodyAskedForGoesBack) {
        heard();
        ASSERT_TRUE(open());
        pipewire->call(QStringLiteral("active"), QStringLiteral("112"));
        pipewire->sounds();
        EXPECT_TRUE(waitFor([this] { return bluez->links.contains(kClose); }, 1000));
        EXPECT_FALSE(pipewire->acts.contains(QStringLiteral("Activate")));
    }

    // Answered here, and the phone gives a sound without a call: the person is told, and nothing listens.
    TEST_F(OnTheLink, ASoundWithoutACallGoesBack) {
        heard();
        ASSERT_TRUE(open());
        notifies("net.x.Chat");
        ASSERT_TRUE(shown(1));
        clicks(1, "positive");
        ASSERT_TRUE(waitFor([this] { return !bluez->written.isEmpty(); }));
        pipewire->sounds();
        EXPECT_FALSE(waitFor([this] { return bluez->links.contains(kClose); }, 1000));
        EXPECT_TRUE(waitFor([this] { return told() && bluez->links.contains(kClose); }, Calls::kAnswerMs + 1000));
    }

    // Granted, and nothing serves them: it is not about to come for ever.
    TEST_F(OnTheLink, ALinkThatBringsNoCallsIsSaidClosed) {
        heard();
        bluez->opened = nullptr;
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 1; }));
        EXPECT_EQ(link->state(bluez->kAddress), CallLink::State::Opening);
        EXPECT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Closed; }, CallLink::kFirstMs + 1000));
        bluez->opened = [this] { pipewire->opens(); };
        link->hurry(bluez->kAddress);
        ASSERT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Open; }));
        pipewire.reset(); // PipeWire is gone
        EXPECT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Closed; }));
    }

    // Over the network a phone says that it rings with its own name: the one that has this name in Bluetooth is asked for its calls, also after
    // somebody closed them.
    TEST_F(OnTheLink, APhoneThatRingsOverTheNetworkIsAsked) {
        heard();
        ASSERT_TRUE(open());
        pipewire->closes();
        ASSERT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Closed; }));
        calls->announced(QStringLiteral("Another phone"), QStringLiteral("112"), QStringLiteral("Kofi"));
        EXPECT_FALSE(waitFor([this] { return bluez->links.size() > 1; }, 500));
        calls->announced(calls->phones().first().name, QStringLiteral("112"), QStringLiteral("Kofi"));
        EXPECT_TRUE(waitFor([this] { return bluez->links == QStringList({kOpen, kOpen}); }, 500));
    }

    // It rings: the link is opened at once, the call takes the notification's place in the menu bar, with the name and the app that the
    // phone's calls do not say.
    TEST_F(OnTheLink, ACallThatIsNotifiedComesToTheMenuBar) {
        heard();
        bluez->linkError = QStringLiteral("br-connection-page-timeout");
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 1; }));
        bluez->linkError.clear();
        pipewire->call(QStringLiteral("incoming"));
        notifies("net.x.Chat");
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 2; }, 1000)); // not in 8 s
        ASSERT_TRUE(phase("ringing"));
        EXPECT_EQ(word("title"), QStringLiteral("Ama Mensah"));
        EXPECT_EQ(word("subtitle"), QStringLiteral("Incoming Chat call on “Ewa’s phone”"));
        EXPECT_TRUE(waitFor([this] { return int(server.closed.size()) == int(server.shown.size()); }));
        // Answered there, it is said as long as it goes on, and its sound can come.
        pipewire->call(QStringLiteral("active"));
        ASSERT_TRUE(phase("active"));
        EXPECT_EQ(word("title"), QStringLiteral("Ama Mensah"));
        EXPECT_FALSE(said.value(QLatin1String("here")).toBool());
        EXPECT_EQ(said.value(QLatin1String("actions")).toArray().last().toObject().value(QLatin1String("id")).toString(), QStringLiteral("move-here"));
        pipewire->call({});
        // The next one is somebody else's.
        bluez->tell(2, 0, 9, 1);
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("112"));
        ASSERT_TRUE(phase("ringing"));
        EXPECT_EQ(word("title"), QStringLiteral("112"));
        EXPECT_EQ(word("subtitle"), QStringLiteral("Incoming call on “Ewa’s phone”"));
    }

    // A name is that of the call which was notified, and of no other: not of the next one after the person declined, or closed it, nor of
    // one that the person makes.
    TEST_F(OnTheLink, ANameDoesNotPassToAnotherCall) {
        heard();
        ASSERT_TRUE(open());
        notifies("net.x.Chat");
        ASSERT_TRUE(shown(1));
        clicks(1, "negative");
        says("NotificationClosed", {1u, 2u});
        ASSERT_TRUE(waitFor([this] { return bluez->written.contains(alerts::action(9, false).toHex()); }));
        bluez->tell(2, 0, 9, 1);
        waitFor([] { return false; }, 100);
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("112"));
        ASSERT_TRUE(phase("ringing"));
        EXPECT_EQ(word("title"), QStringLiteral("112"));
        EXPECT_EQ(word("subtitle"), QStringLiteral("Incoming call on “Ewa’s phone”"));
        pipewire->call({});
        // It still rings there, and the person makes a call.
        notifies("net.x.Chat", 10);
        ASSERT_TRUE(shown(2));
        pipewire->call(QStringLiteral("dialing"), QStringLiteral("113"));
        ASSERT_TRUE(phase("dialing"));
        EXPECT_EQ(word("title"), QStringLiteral("113"));
        pipewire->call({});
        // The phone leaves while it rings.
        bluez->leaves();
        ASSERT_TRUE(waitFor([this] { return !bluetooth->phones().first().connected && phones->phones().first().state == PhoneAlerts::Phone::State::Away; }));
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("114"));
        ASSERT_TRUE(waitFor([this] { return word("title") == QStringLiteral("114"); }));
    }

    // Answered for nothing: with the calls switched off the phone alone has it, and a caller can give up. No other call takes its place, and
    // nothing is said of it.
    TEST_F(OnTheLink, AnAnswerIsForItsCallAlone) {
        heard();
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, false), QString());
        notifies();
        ASSERT_TRUE(shown(1));
        clicks(1, "positive");
        ASSERT_TRUE(waitFor([this] { return bluez->written.contains(alerts::action(9, true).toHex()); }));
        bluez->tell(2, 0, 9, 1);
        EXPECT_EQ(calls->setAllowed(bluez->kAddress, true), QString());
        ASSERT_TRUE(open());
        // Another one goes on already.
        pipewire->call(QStringLiteral("active"), QStringLiteral("112"));
        ASSERT_TRUE(phase("active"));
        notifies("net.x.Chat", 10);
        ASSERT_TRUE(shown(2));
        clicks(2, "positive");
        EXPECT_FALSE(waitFor([this] { return pipewire->acts.contains(QStringLiteral("Activate")); }, 500));
        // The phone says something else in the place of that call, with a button of its own: it is no answer any more.
        bluez->tell(2, 0, 10, 1);
        pipewire->call({});
        notifies("net.x.Chat", 11);
        ASSERT_TRUE(shown(3));
        bluez->news[11].positive = "OK";
        bluez->tell(1, 8 | 16, 11, 4);
        ASSERT_TRUE(shown(4));
        EXPECT_EQ(server.actions(3).value(1), QStringLiteral("OK"));
        notifies("net.x.Chat", 12);
        ASSERT_TRUE(shown(5));
        clicks(5, "positive");
        ASSERT_TRUE(waitFor([this] { return bluez->written.contains(alerts::action(12, true).toHex()); }));
        // The one that was answered comes, and its caller gives up.
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("113"));
        ASSERT_TRUE(waitFor([this] { return word("title") == QStringLiteral("Ama Mensah"); }));
        pipewire->call({});
        waitFor([] { return false; }, 100);
        pipewire->call(QStringLiteral("active"), QStringLiteral("114")); // answered by hand on the phone
        EXPECT_FALSE(waitFor([this] { return told() || pipewire->acts.contains(QStringLiteral("Activate")); }, Calls::kAnswerMs + 500));
    }

    // An iPhone that is away comes by itself, and is not called: that would keep bluetoothd busy while it comes.
    TEST_F(OnTheLink, AnIphoneThatIsAwayIsNotCalled) {
        heard();
        bluez->leaves();
        ASSERT_TRUE(waitFor([this] { return !bluetooth->phones().first().connected && phones->phones().first().state == PhoneAlerts::Phone::State::Away; }));
        link->look();
        link->hurry(bluez->kAddress);
        EXPECT_FALSE(waitFor([this] { return !bluez->links.isEmpty(); }, 500));
        comes(QStringLiteral("service0020"));
        EXPECT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Open; }, CallLink::kSettleMs + 1000));
        EXPECT_EQ(bluez->links, QStringList{kOpen});
    }

    // Another phone is. It comes before that has failed: it does not wait as long as after a failure.
    TEST_F(OnTheLink, APhoneThatComesWhileItIsCalled) {
        heard();
        ASSERT_TRUE(grants->setAlerts(bluez->kAddress, false));
        bluez->leaves();
        ASSERT_TRUE(waitFor([this] { return !bluetooth->phones().first().connected; }));
        bluez->paging = true;
        link->hurry(bluez->kAddress);
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 1; }));
        bluez->comes(QStringLiteral("service0020"));
        ASSERT_TRUE(waitFor([this] { return bluetooth->phones().first().connected; }));
        bluez->paging = false;
        bluez->pageFails();
        EXPECT_TRUE(waitFor([this] { return bluez->links.size() == 2; }, CallLink::kSettleMs + 1000));
        EXPECT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Open; }));
    }

    // Answered in the notification, before the link was there: the voice comes to this computer with the call.
    TEST_F(OnTheLink, AnsweredInTheNotificationTheVoiceComes) {
        heard();
        bluez->linkError = QStringLiteral("br-connection-page-timeout");
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 1; }));
        notifies();
        ASSERT_TRUE(shown(1));
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 2; }));
        clicks(1, "positive");
        ASSERT_TRUE(waitFor([this] { return bluez->written.contains(alerts::action(9, true).toHex()) && bluez->links.size() == 3; }));
        // The phone does not hear that one either. The person waits: the next is not 8 s later.
        bluez->linkError.clear();
        ASSERT_TRUE(waitFor([this] { return bluez->links.size() == 4; }, CallLink::kSettleMs + 1000));
        bluez->tell(2, 0, 9, 1); // it no longer rings there
        pipewire->call(QStringLiteral("active"), QStringLiteral("699123456"));
        ASSERT_TRUE(waitFor([this] { return pipewire->acts.contains(QStringLiteral("Activate")); }));
        EXPECT_EQ(pipewire->acts, (QStringList{QStringLiteral("refuse"), QStringLiteral("allow"), QStringLiteral("Activate")}));
        ASSERT_TRUE(phase("active"));
        EXPECT_EQ(word("title"), QStringLiteral("Ama Mensah"));
        EXPECT_TRUE(said.value(QLatin1String("here")).toBool());
        EXPECT_EQ(server.shown.size(), 1);
    }

    // An iPhone that was paired without its calls: the person is told what to do about it.
    TEST_F(OnTheLink, ASoundThatCannotComeIsSaid) {
        heard(false);
        EXPECT_EQ(link->state(bluez->kAddress), CallLink::State::None);
        EXPECT_TRUE(calls->phones().isEmpty());
        notifies();
        ASSERT_TRUE(shown(1));
        clicks(1, "positive");
        ASSERT_TRUE(waitFor([this] { return server.shown.size() == 2; }, Calls::kAnswerMs + 2000));
        EXPECT_EQ(server.text(1, 3), QStringLiteral("The sound of the call stayed on the phone"));
        EXPECT_EQ(server.text(1, 4), QStringLiteral("“Ewa’s phone” was added without its calls. In Bluetooth settings, forget it, then add it again."));
        EXPECT_TRUE(bluez->links.isEmpty());
    }

    // The link is open, and the app that rings makes no call of the phone's: its notification is all there is.
    TEST_F(OnTheLink, ACallThatTheLinkDoesNotCarryIsNotified) {
        heard();
        ASSERT_TRUE(waitFor([this] { return link->state(bluez->kAddress) == CallLink::State::Open && calls->showsFrom(bluez->kAddress); }));
        notifies("net.x.Chat");
        EXPECT_FALSE(waitFor([this] { return !server.shown.isEmpty(); }, PhoneAlerts::kRingMs - 400));
        ASSERT_TRUE(shown(1));
        EXPECT_EQ(server.text(0, 3), QStringLiteral("Ama Mensah"));
        // One that comes in time is not.
        notifies("com.apple.mobilephone", 10);
        pipewire->call(QStringLiteral("incoming"), QStringLiteral("112"));
        ASSERT_TRUE(phase("ringing"));
        EXPECT_EQ(word("title"), QStringLiteral("Ama Mensah"));
        EXPECT_FALSE(waitFor([this] { return server.shown.size() > 1; }, PhoneAlerts::kRingMs + 300));
        pipewire->call({});
        // Its words change while it waits for its call: it shows all the same, with our own words for what Answer does.
        notifies("net.x.Chat", 11);
        waitFor([] { return false; }, 300);
        bluez->news[11].title = "Kofi";
        bluez->tell(1, 8 | 16, 11, 1);
        ASSERT_TRUE(shown(2));
        EXPECT_EQ(server.text(1, 3), QStringLiteral("Kofi"));
        EXPECT_EQ(server.actions(1), (QStringList{QStringLiteral("positive"), QStringLiteral("Answer"), QStringLiteral("negative"), QStringLiteral("Decline")}));
    }

} // namespace
