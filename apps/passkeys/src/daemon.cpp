#include "daemon.h"

#include "keys.h"
#include "vault.h"

#include <QDateTime>

#include <systemd/sd-daemon.h>

namespace grassfield::passkeys {

namespace {

// Browsers give a key 3 s without a word (Chromium), 2 s (Firefox).
constexpr int kTickMs = 100;

} // namespace

Daemon::Daemon(const Options &options, const QDBusConnection &systemBus, QObject *parent)
    : QObject(parent)
    , m_person(systemBus)
    , m_consent(options.window)
    , m_hid(hidHost())
    , m_authenticator(authenticatorHost())
    , m_link(options.broker, options.testBroker, linkHost())
{
    m_clock.start();
    m_tick.setInterval(kTickMs);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        m_hid.tick(now());
        m_authenticator.tick();
        watch();
    });
}

void Daemon::start()
{
    vault::watch([this] { m_authenticator.vaultGone(); });
    sd_notify(0, "READY=1\nSTATUS=waiting");
    m_link.start();
}

// The timer runs only while a browser waits for something: nothing wakes this process otherwise.
void Daemon::watch()
{
    const bool wanted = m_hid.receiving() || m_authenticator.busy();
    if (wanted != m_tick.isActive())
        wanted ? m_tick.start() : m_tick.stop();
}

CtapHid::Host Daemon::hidHost()
{
    return {
        .send = [this](const Report &report) { m_link.send(report); },
        .request = [this](std::uint32_t channel, const Bytes &request) { m_authenticator.request(channel, request); },
        .cancel = [this](std::uint32_t channel) { m_authenticator.cancel(channel); },
        .random =
            [] {
                const Bytes b = randomBytes(4);
                if (b.size() != 4)
                    qFatal("grassfield-passkeys: no random numbers");
                return std::uint32_t(b[0]) << 24 | std::uint32_t(b[1]) << 16 | std::uint32_t(b[2]) << 8 | b[3];
            },
    };
}

Link::Host Daemon::linkHost()
{
    return {
        .report =
            [this](const Report &report) {
                m_hid.receive(report, now());
                watch();
            },
        .closed =
            [this] {
                m_hid.reset();
                m_authenticator.reset();
                watch();
            },
        .device = [](bool there) { sd_notify(0, there ? "STATUS=device" : "STATUS=waiting"); },
    };
}

Authenticator::Host Daemon::authenticatorHost()
{
    return {
        .answer = [this](std::uint32_t channel, ByteView body) { m_hid.answer(channel, body); },
        .busy = [this](std::uint32_t channel) { m_hid.fail(channel, CtapHid::Error::ChannelBusy); },
        .keepAlive = [this](std::uint32_t channel, CtapHid::Status status) { m_hid.keepAlive(channel, status); },
        .exists = [](const Authenticator::Query &q, std::function<void(bool)> done) { vault::exists(q.site, q.credential, q.user, std::move(done)); },
        .accounts =
            [](const std::string &site, bool mayAsk, std::function<void(std::optional<std::vector<Account>>)> done) {
                vault::list(site, mayAsk, [mayAsk, done = std::move(done)](vault::Found found) {
                    // Something that stayed closed is a reason to ask; after that, what can be read is what there is.
                    if (!found.answered || (found.locked && (!mayAsk || found.items.empty()))) {
                        done(std::nullopt);
                        return;
                    }
                    std::vector<Account> accounts;
                    for (vault::Item &item : found.items)
                        accounts.push_back(std::move(item.account));
                    done(std::move(accounts));
                });
            },
        .key =
            [](const std::string &site, const Bytes &credential, std::function<void(SecretBytes)> done) {
                vault::read(credential, [site, done = std::move(done)](std::optional<vault::Item> item) {
                    done(item && item->site == site ? std::move(item->key) : SecretBytes());
                });
            },
        .save =
            [](const std::string &site, const Account &account, SecretBytes key, std::function<void(bool)> done) {
                vault::write(vault::Item{site, account, std::move(key)}, std::move(done));
            },
        .remove = [](const Bytes &credential) { vault::remove(credential, [](bool) {}); },
        .ask = [this](const Question &question, std::function<void(std::optional<std::size_t>)> done) { m_consent.ask(question, std::move(done)); },
        .prove = [this](std::function<void(bool)> done) { m_person.prove(std::move(done)); },
        .dismiss =
            [this] {
                m_consent.dismiss();
                m_person.cancel();
            },
        .sessionOpen = [this](std::function<void(bool)> done) { m_person.sessionOpen(std::move(done)); },
        .now = [this] { return now(); },
        .date = [] { return std::uint64_t(QDateTime::currentSecsSinceEpoch()); },
        .random = [](std::size_t size) { return randomBytes(size); },
    };
}

} // namespace grassfield::passkeys
