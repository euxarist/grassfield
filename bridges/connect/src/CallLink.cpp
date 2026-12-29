#include "CallLink.h"

#include "Log.h"
#include "Timers.h"

#include <QDeadlineTimer>

#include <algorithm>
#include <utility>

namespace gf::connect {

    namespace {
        qint64 monotonicMs() { return QDeadlineTimer::current().deadline(); }
    }

    CallLink::CallLink(Bluetooth& bluetooth, Telephony& telephony, Grants& grants, QObject* parent)
        : QObject(parent), m_bluetooth(bluetooth), m_telephony(telephony), m_grants(grants) {
        connect(&m_bluetooth, &Bluetooth::changed, this, &CallLink::review);
        connect(&m_telephony, &Telephony::served, this, &CallLink::review);
        connect(&m_telephony, &Telephony::gatewayAdded, this, &CallLink::review);
        connect(&m_telephony, &Telephony::gatewayRemoved, this, &CallLink::review);
        connect(&m_bluetooth, &Bluetooth::musicCame, this, [this](const QString& address) {
            const Link link = m_links.value(address);
            if (link.opening || (link.opened != 0 && monotonicMs() - link.opened < kMusicMs)) {
                log(QStringLiteral("the music of a phone came with its calls: left on the phone"));
                m_bluetooth.leaveMusic(address);
            }
        });
    }

    CallLink::~CallLink() {
        for (const Link& link : std::as_const(m_links))
            retire(link.timer);
    }

    bool CallLink::served(const QString& address) const {
        const QList<Gateway> gateways = m_telephony.gateways();
        return std::any_of(gateways.cbegin(), gateways.cend(), [&address](const Gateway& g) { return g.address == address; });
    }

    // Nothing is asked while PipeWire does not answer: it takes the other end of the link.
    bool CallLink::wanted(const Bluetooth::Phone& phone) const {
        return phone.paired && phone.calls && m_grants.calls(phone.address) && m_telephony.there() && !served(phone.address);
    }

    bool CallLink::awaited(const Bluetooth::Phone& phone) const { return !phone.connected && phone.iphone() && m_grants.alerts().contains(phone.address); }

    CallLink::State CallLink::state(const QString& address) const {
        if (served(address))
            return State::Open;
        const QList<Bluetooth::Phone> phones = m_bluetooth.phones();
        const auto                    phone  = std::find_if(phones.cbegin(), phones.cend(), [&address](const Bluetooth::Phone& p) { return p.address == address; });
        if (phone == phones.cend() || !phone->calls)
            return State::None;
        return m_links.value(address).opening ? State::Opening : State::Closed;
    }

    void CallLink::review() {
        if (const bool able = m_bluetooth.on() && m_telephony.there(); able != std::exchange(m_able, able) && able)
            QTimer::singleShot(kNearMs, this, [this] { hurry(); });
        for (const Bluetooth::Phone& phone : m_bluetooth.phones()) {
            if (!wanted(phone)) {
                if (const auto link = m_links.find(phone.address); link != m_links.end()) {
                    retire(std::exchange(link->timer, nullptr));
                    link->waits = kFirstMs;
                    link->was   = phone.connected;
                }
                continue;
            }
            Link& link = m_links[phone.address];
            // It has just come, or what kept us from asking is gone. What was asked before it came can only fail.
            if (phone.connected && link.opening)
                link.again = link.again || !link.was;
            else if (phone.connected && !link.timer)
                later(phone.address, link.was ? link.waits : kSettleMs);
            // It left: the next time begins anew.
            if (!phone.connected && link.was) {
                retire(std::exchange(link.timer, nullptr));
                link.waits  = kFirstMs;
                link.opened = 0;
            }
            link.was = phone.connected;
        }
        emit changed();
    }

    void CallLink::later(const QString& address, int ms) {
        Link& link = m_links[address];
        retire(link.timer);
        link.timer = new QTimer(this);
        link.timer->setSingleShot(true);
        connect(link.timer, &QTimer::timeout, this, [this, address] {
            retire(std::exchange(m_links[address].timer, nullptr));
            open(address);
        });
        link.timer->start(ms);
    }

    void CallLink::hurry(const QString& address) {
        for (const Bluetooth::Phone& phone : m_bluetooth.phones()) {
            if (!address.isEmpty() && phone.address != address)
                continue;
            if (const auto link = m_links.find(phone.address); link != m_links.end()) {
                link->waits = kFirstMs;
                link->again = link->opening && !address.isEmpty();
            }
            open(phone.address);
        }
    }

    void CallLink::open(const QString& address) {
        const QList<Bluetooth::Phone> phones = m_bluetooth.phones();
        const auto                    phone  = std::find_if(phones.cbegin(), phones.cend(), [&address](const Bluetooth::Phone& p) { return p.address == address; });
        if (phone == phones.cend() || !wanted(*phone) || awaited(*phone) || m_links.value(address).opening)
            return;
        Link& link = m_links[address];
        retire(std::exchange(link.timer, nullptr));
        link.opening = true;
        link.again   = false;
        emit changed();
        m_bluetooth.openCalls(address, [this, address](const QString& error) {
            Link& now   = m_links[address];
            now.opening = false;
            if (error.isEmpty())
                now.opened = monotonicMs();
            else
                log(QStringLiteral("the calls of a phone did not come: %1").arg(error));
            // Granted, PipeWire serves the calls a moment later: until then it counts as not there, and is asked again if it never is.
            const int wait = std::exchange(now.again, false) ? kSettleMs : std::exchange(now.waits, std::min(now.waits * 2, kLongestMs));
            if (!served(address)) {
                const QList<Bluetooth::Phone> all  = m_bluetooth.phones();
                const auto                    same = std::find_if(all.cbegin(), all.cend(), [&address](const Bluetooth::Phone& p) { return p.address == address; });
                // One that is not there is not called again and again: it is when it may be near (hurry).
                if (same != all.cend() && same->connected)
                    later(address, wait);
            }
            emit changed();
        });
    }

} // namespace gf::connect
