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
            if (!m_links.value(address).ours || !fresh(address))
                return;
            log(QStringLiteral("the music of a phone came with its calls: left on the phone"));
            m_bluetooth.leaveMusic(address);
        });
        connect(&m_bluetooth, &Bluetooth::parted, this, [this](const QString& address, Bluetooth::End end) {
            const auto link = m_links.find(address);
            if (link == m_links.end())
                return;
            if (end == Bluetooth::End::Lost) {
                // The phone went too far for its calls, and not for its notifications: nobody closed anything.
                link->lost  = monotonicMs();
                link->waits = kFirstMs;
                if (link->left == Bluetooth::End::There && link->ended != 0 && link->lost - link->ended < kTogetherMs) {
                    link->left.reset();
                    review();
                }
                return;
            }
            // What our own request left behind is closed from here too.
            if (end == Bluetooth::End::Here && (link->opening || (link->failed != 0 && monotonicMs() - link->failed < kFirstMs)))
                return;
            link->left = end;
            retire(std::exchange(link->timer, nullptr));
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

    QList<Bluetooth::Phone> CallLink::phones() const {
        QList<Bluetooth::Phone> out;
        for (const Bluetooth::Phone& phone : m_bluetooth.phones()) {
            if (std::none_of(out.cbegin(), out.cend(), [&phone](const Bluetooth::Phone& p) { return p.address == phone.address; }))
                out.append(*m_bluetooth.phone(phone.address));
        }
        return out;
    }

    // Nothing is asked while PipeWire does not answer: it takes the other end of the link.
    bool CallLink::wanted(const Bluetooth::Phone& phone) const { return phone.gives() && m_grants.calls(phone.address) && m_telephony.there() && !served(phone.address); }

    bool CallLink::awaited(const Bluetooth::Phone& phone) const { return !phone.connected && phone.iphone() && m_grants.alerts().contains(phone.address); }

    CallLink::State CallLink::state(const QString& address) const {
        if (served(address))
            return State::Open;
        if (const std::optional<Bluetooth::Phone> phone = m_bluetooth.phone(address); !phone || !phone->gives())
            return State::None;
        return m_links.value(address).opening ? State::Opening : State::Closed;
    }

    bool CallLink::fresh(const QString& address) const {
        const Link link = m_links.value(address);
        return link.opening || (link.opened != 0 && monotonicMs() - link.opened < kFreshMs);
    }

    void CallLink::review() {
        if (const bool able = m_bluetooth.on() && m_telephony.there(); able != std::exchange(m_able, able) && able) {
            // Bluetooth was off, or a session begins: all that was before is over.
            for (Link& link : m_links)
                link.left.reset();
            m_looked = 0;
            QTimer::singleShot(kNearMs, this, &CallLink::look);
        }
        for (const Bluetooth::Phone& phone : phones()) {
            if (!wanted(phone)) {
                if (const auto link = m_links.find(phone.address); link != m_links.end()) {
                    retire(std::exchange(link->timer, nullptr));
                    if (!phone.connected || !m_telephony.there())
                        link->opened = 0;
                    link->since = !served(phone.address) ? 0 : link->since ? link->since : monotonicMs();
                    link->was   = phone.connected;
                    link->usual = phone.usual();
                }
                continue;
            }
            Link& link = m_links[phone.address];
            // It was served, and is not any more.
            if (const qint64 since = std::exchange(link.since, 0); since != 0) {
                if (monotonicMs() - since >= kLastedMs)
                    link.waits = kFirstMs;
                link.opened = 0;
                link.ended = monotonicMs();
                if (phone.connected && (link.lost == 0 || link.ended - link.lost >= kTogetherMs))
                    link.left = Bluetooth::End::There;
            }
            const bool came = phone.connected && !link.was, itself = phone.usual() && !link.usual && !link.opening;
            if (itself || (came && link.left == Bluetooth::End::There))
                link.left.reset();
            if (phone.connected && link.opening)
                link.again = link.again || came; // what was asked before it came can only fail
            else if (phone.connected && !link.left && (!link.timer || itself))
                later(phone.address, itself ? kItselfMs : link.was ? link.waits : kSettleMs);
            // It left: the next time begins anew.
            if (!phone.connected && link.was) {
                retire(std::exchange(link.timer, nullptr));
                link.waits  = kFirstMs;
                link.opened = 0;
            }
            link.was   = phone.connected;
            link.usual = phone.usual();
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
        if (const auto link = m_links.find(address); link != m_links.end()) {
            link->left.reset();
            link->waits = kFirstMs;
            link->again = link->opening;
        }
        open(address);
    }

    void CallLink::look() {
        if (const qint64 now = monotonicMs(); m_looked == 0 || now - m_looked >= kLookMs)
            m_looked = now;
        else
            return;
        for (const Bluetooth::Phone& phone : phones()) {
            if (!m_links.value(phone.address).left)
                open(phone.address);
        }
    }

    void CallLink::close(const QString& address) {
        const auto link = m_links.find(address);
        if (link == m_links.end())
            return;
        retire(std::exchange(link->timer, nullptr));
        // While it opens, it is closed once it is open (open()).
        link->left = Bluetooth::End::Here;
        if (std::exchange(link->opened, 0) != 0)
            m_bluetooth.closeCalls(address);
    }

    void CallLink::open(const QString& address) {
        const std::optional<Bluetooth::Phone> phone = m_bluetooth.phone(address);
        if (!phone || !wanted(*phone) || awaited(*phone) || m_links.value(address).opening)
            return;
        Link& link = m_links[address];
        retire(std::exchange(link.timer, nullptr));
        link.opening = true;
        link.again   = false;
        link.ours    = !phone->usual();
        emit changed();
        m_bluetooth.openCalls(address, [this, address](const QString& error) {
            Link& now   = m_links[address];
            now.opening = false;
            now.failed  = error.isEmpty() ? 0 : monotonicMs();
            if (!error.isEmpty())
                log(QStringLiteral("the calls of a phone did not come: %1").arg(error));
            else if (now.left || !m_grants.calls(address))
                m_bluetooth.closeCalls(address);
            else
                now.opened = monotonicMs();
            // Granted, PipeWire serves the calls a moment later: until then it counts as not there, and is asked again if it never is.
            const int wait = std::exchange(now.again, false) ? kSettleMs : std::exchange(now.waits, std::min(now.waits * 2, kLongestMs));
            // One that is not there is not called again and again: it is when it may be near (look).
            if (const std::optional<Bluetooth::Phone> same = m_bluetooth.phone(address); same && same->connected && !now.left && !served(address))
                later(address, wait);
            emit changed();
        });
    }

} // namespace gf::connect
