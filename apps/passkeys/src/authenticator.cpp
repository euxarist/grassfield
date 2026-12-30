#include "authenticator.h"

#include "keys.h"

#include <algorithm>
#include <utility>

namespace grassfield::passkeys {

namespace {

enum Command : std::uint8_t { MakeCredential = 0x01, GetAssertion = 0x02, GetInfo = 0x04, GetNextAssertion = 0x08, Selection = 0x0b };

// The flags of the authenticator data. A passkey is born "backed up" and says so for ever: it lives in the Vault, which Grassfield's
// backups can carry, and a site may refuse one whose flags change (ADR-0117).
constexpr std::uint8_t kPresent = 0x01;
constexpr std::uint8_t kVerified = 0x04;
constexpr std::uint8_t kBackupEligible = 0x08;
constexpr std::uint8_t kBackedUp = 0x10;
constexpr std::uint8_t kAttested = 0x40;

constexpr std::string_view kPublicKey = "public-key";
constexpr int kEs256 = -7;
// Chromium and Firefox ask a key to "blink" with a request for this site, which exists nowhere (ADR-0117).
constexpr std::string_view kBlink = "make.me.blink";
constexpr std::size_t kLongestName = 128;

using cbor::Value;

struct CreateRequest {
    Bytes clientDataHash;
    std::string site;
    Account account;
    std::vector<Bytes> excluded;
};

struct SignRequest {
    Bytes clientDataHash;
    std::string site;
    std::vector<Bytes> allowed;
    bool listed = false;
    bool silent = false;
};

// Cut between two characters.
std::string cut(std::string text)
{
    std::size_t size = std::min(text.size(), kLongestName);
    while (size < text.size() && size > 0 && (static_cast<std::uint8_t>(text[size]) & 0xc0) == 0x80)
        --size;
    text.resize(size);
    return text;
}

Ctap wanted(const Value &map, std::uint64_t key, Value::Type type, const Value *&out)
{
    out = map.find(key);
    return !out ? Ctap::MissingParameter : out->is(type) ? Ctap::Ok : Ctap::UnexpectedType;
}

Ctap readHash(const Value &map, std::uint64_t key, Bytes &hash)
{
    const Value *value = nullptr;
    if (const Ctap status = wanted(map, key, Value::Type::Bytes, value); status != Ctap::Ok)
        return status;
    hash = value->bytes();
    return hash.size() == 32 ? Ctap::Ok : Ctap::InvalidParameter;
}

// A list of passkeys, each {id, type, …}. One of another type is no passkey of ours.
Ctap readList(const Value &map, std::uint64_t key, std::vector<Bytes> &ids)
{
    const Value *list = map.find(key);
    if (!list)
        return Ctap::Ok;
    if (!list->is(Value::Type::Array))
        return Ctap::UnexpectedType;
    for (const Value &item : list->items()) {
        const Value *id = item.find("id");
        const Value *type = item.find("type");
        if (!item.is(Value::Type::Map) || !id || !type)
            return item.is(Value::Type::Map) ? Ctap::MissingParameter : Ctap::UnexpectedType;
        if (!id->is(Value::Type::Bytes) || !type->is(Value::Type::Text))
            return Ctap::UnexpectedType;
        if (type->text() == kPublicKey)
            ids.push_back(id->bytes());
    }
    return Ctap::Ok;
}

// An option, `otherwise` when it is absent. The ones nobody here knows are left aside, as CTAP2 asks.
Ctap readOption(const Value &map, std::uint64_t key, std::string_view name, bool otherwise, bool &value)
{
    value = otherwise;
    const Value *options = map.find(key);
    if (!options)
        return Ctap::Ok;
    if (!options->is(Value::Type::Map))
        return Ctap::UnexpectedType;
    if (const Value *option = options->find(name)) {
        if (!option->is(Value::Type::Bool))
            return Ctap::UnexpectedType;
        value = option->boolean();
    }
    return Ctap::Ok;
}

Ctap readName(const Value &map, std::string_view key, std::string &out)
{
    const Value *value = map.find(key);
    if (value && !value->is(Value::Type::Text))
        return Ctap::UnexpectedType;
    out = value ? cut(value->text()) : std::string();
    return Ctap::Ok;
}

Ctap firstOf(std::initializer_list<Ctap> all)
{
    const auto bad = std::find_if(all.begin(), all.end(), [](Ctap s) { return s != Ctap::Ok; });
    return bad == all.end() ? Ctap::Ok : *bad;
}

Ctap readCreate(const Value &map, CreateRequest &out)
{
    const Value *rp = nullptr;
    const Value *user = nullptr;
    const Value *algorithms = nullptr;
    bool up = true, rk = false, uv = false;
    if (const Ctap status = firstOf({readHash(map, 1, out.clientDataHash), wanted(map, 2, Value::Type::Map, rp), wanted(map, 3, Value::Type::Map, user),
                                     wanted(map, 4, Value::Type::Array, algorithms), readList(map, 5, out.excluded), readOption(map, 7, "up", true, up),
                                     readOption(map, 7, "rk", false, rk), readOption(map, 7, "uv", false, uv)});
        status != Ctap::Ok)
        return status;
    const Value *site = rp->find("id");
    const Value *id = user->find("id");
    if (!site || !id)
        return Ctap::MissingParameter;
    if (!site->is(Value::Type::Text) || !id->is(Value::Type::Bytes))
        return Ctap::UnexpectedType;
    out.site = site->text();
    out.account.user = id->bytes();
    if (const Ctap status = firstOf({readName(*user, "name", out.account.name), readName(*user, "displayName", out.account.displayName)}); status != Ctap::Ok)
        return status;
    if (!Authenticator::validSite(out.site) || out.account.user.empty() || out.account.user.size() > 64)
        return Ctap::InvalidParameter;
    // A key that nobody is asked about does not exist here.
    if (!up)
        return Ctap::InvalidOption;
    // Every passkey is one the site can ask for without naming it, and every one is verified: rk and uv, whatever they say, change nothing.
    for (const Value &item : algorithms->items()) {
        const Value *algorithm = item.find("alg");
        const Value *type = item.find("type");
        if (algorithm && type && algorithm->isNumber(kEs256) && type->is(Value::Type::Text) && type->text() == kPublicKey)
            return Ctap::Ok;
    }
    return Ctap::UnsupportedAlgorithm;
}

Ctap readSign(const Value &map, SignRequest &out)
{
    const Value *site = nullptr;
    bool up = true, uv = false;
    if (const Ctap status = firstOf({wanted(map, 1, Value::Type::Text, site), readHash(map, 2, out.clientDataHash), readList(map, 3, out.allowed),
                                     readOption(map, 5, "up", true, up), readOption(map, 5, "uv", false, uv)});
        status != Ctap::Ok)
        return status;
    out.site = site->text();
    if (!Authenticator::validSite(out.site))
        return Ctap::InvalidParameter;
    const Value *list = map.find(3);
    out.listed = list && !list->items().empty();
    out.silent = !up;
    return Ctap::Ok;
}

Bytes authenticatorData(const std::string &site, std::uint8_t flags)
{
    Bytes data = sha256(ByteView(reinterpret_cast<const std::uint8_t *>(site.data()), site.size()));
    data.push_back(flags | kBackupEligible | kBackedUp);
    // The counter of signatures: 0, always. A copy of the Vault on another computer would count on its own, and a site would take
    // the lower of the two for a stolen key; 0 says that nothing is counted (WebAuthn, section 6.1.1).
    data.resize(data.size() + 4, 0);
    return data;
}

} // namespace

const std::array<std::uint8_t, 16> &Authenticator::aaguid()
{
    // Grassfield's own, drawn at random once (5fd49ce5-7179-4655-b655-069a52b43cf2): it names the kind of keeper, the same for everyone.
    static constexpr std::array<std::uint8_t, 16> id{0x5f, 0xd4, 0x9c, 0xe5, 0x71, 0x79, 0x46, 0x55, 0xb6, 0x55, 0x06, 0x9a, 0x52, 0xb4, 0x3c, 0xf2};
    return id;
}

bool Authenticator::validSite(std::string_view site)
{
    if (site.empty() || site.size() > 253)
        return false;
    std::size_t label = 0;
    for (std::size_t i = 0; i <= site.size(); ++i) {
        if (i == site.size() || site[i] == '.') {
            if (label == 0 || label > 63 || site[i - 1] == '-' || site[i - label] == '-')
                return false;
            label = 0;
            continue;
        }
        const char c = site[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
            return false;
        ++label;
    }
    return true;
}

Authenticator::Authenticator(Host host)
    : m_host(std::move(host))
{
}

void Authenticator::reply(std::uint32_t channel, Ctap status, ByteView body)
{
    Bytes message{std::uint8_t(status)};
    message.insert(message.end(), body.begin(), body.end());
    m_host.answer(channel, message);
}

void Authenticator::request(std::uint32_t channel, const Bytes &message)
{
    const bool unknown = std::erase(m_unknown, channel) > 0;
    switch (message.empty() ? 0 : message[0]) {
    case GetInfo:
        getInfo(channel);
        return;
    case MakeCredential: {
        const auto map = cbor::read(ByteView(message).subspan(1));
        const Value *pin = map ? map->find(8) : nullptr;
        const Value *rp = map ? map->find(2) : nullptr;
        const Value *site = rp ? rp->find("id") : nullptr;
        const bool blink = site && site->is(Value::Type::Text) && site->text() == kBlink;
        const bool emptyPin = pin && pin->is(Value::Type::Bytes) && pin->bytes().empty();
        if (!blink && !emptyPin) {
            makeCredential(channel, message);
            return;
        }
        // Nothing is to be made: the browser waits for a touch. Either it has several keys and asks which one to use (an empty PIN
        // proof), or it found nothing here for the site and only waits. No window for that second one: there is nothing to say yes to.
        if (emptyPin && !unknown)
            choose(channel, message, Ctap::PinNotSet);
        else if (begin(channel, message))
            silence();
        return;
    }
    case GetAssertion:
        getAssertion(channel, message);
        return;
    case Selection:
        choose(channel, message, Ctap::Ok);
        return;
    case GetNextAssertion:
        reply(channel, Ctap::NotAllowed); // the account is chosen here, so there is never a second answer
        return;
    default:
        reply(channel, Ctap::InvalidCommand);
    }
}

void Authenticator::getInfo(std::uint32_t channel)
{
    cbor::Writer w;
    w.map(4);
    w.number(1).array(1).text("FIDO_2_0");
    w.number(3).bytes(aaguid());
    // No clientPin: no browser asks for a code. uv: this side verifies the person by itself.
    w.number(4).map(3).text("rk").boolean(true).text("up").boolean(true).text("uv").boolean(true);
    w.number(5).number(CtapHid::kMaxMessage);
    reply(channel, Ctap::Ok, w.data());
}

bool Authenticator::begin(std::uint32_t channel, const Bytes &message)
{
    if (m_current) {
        // One request at a time. One that only waits, with nothing here for it, gives its place.
        if (m_current->phase != Phase::Silent) {
            m_host.busy(channel);
            return false;
        }
        finish(Ctap::Cancelled);
    }
    Bytes digest = sha256(message);
    // Firefox sends a refused request again, at once and for ever: this answer ends it.
    if (!m_refused.empty() && digest == m_refused && m_host.now() - m_refusedAt < kRefusalMs) {
        reply(channel, Ctap::ActionTimeout);
        return false;
    }
    m_current = Current{};
    m_current->channel = channel;
    m_current->serial = ++m_serial;
    m_current->since = m_host.now();
    m_current->digest = std::move(digest);
    return true;
}

void Authenticator::findAny(const std::string &site, std::vector<Bytes> ids, std::size_t at, std::function<void(std::optional<Bytes>)> done)
{
    while (at < ids.size() && ids[at].size() != kCredentialSize)
        ++at;
    if (at == ids.size()) {
        done(std::nullopt);
        return;
    }
    const Query query{site, ids[at], std::nullopt};
    m_host.exists(query, [this, site, ids = std::move(ids), at, done = std::move(done)](bool found) mutable {
        if (found)
            done(ids[at]);
        else
            findAny(site, std::move(ids), at + 1, std::move(done));
    });
}

void Authenticator::whenOpen(std::function<void()> then)
{
    m_host.sessionOpen(during([this, then = std::move(then)](bool open) {
        if (open)
            then();
        else
            refuse();
    }));
}

void Authenticator::inTurn(bool unlocks, std::function<void()> then)
{
    m_current->unlocks = unlocks;
    m_current->then = std::move(then);
    m_current->phase = Phase::Paced;
    takeTurn();
}

void Authenticator::takeTurn()
{
    if (delay() > 0 || (m_current->unlocks && *m_unlocking > 0))
        return; // tick() comes back
    m_current->phase = Phase::Working;
    m_host.sessionOpen(during([this](bool open) {
        if (!open) {
            silence(); // locked during the wait: as when nothing is here
            return;
        }
        const auto then = std::move(m_current->then);
        then();
    }));
}

void Authenticator::ask(Question question, std::function<void(std::optional<std::size_t>)> decided)
{
    inTurn(false, [this, question = std::move(question), decided = std::move(decided)] {
        m_current->phase = Phase::Asking;
        m_current->shown = m_current->asked = true;
        m_host.ask(question, during([this, decided](std::optional<std::size_t> choice) {
            if (m_current->phase != Phase::Asking)
                return;
            m_current->phase = Phase::Working;
            decided(choice);
        }));
    });
}

void Authenticator::withAccounts(std::function<void(std::vector<Account>)> then)
{
    m_host.accounts(m_current->site, false, during([this, then = std::move(then)](std::optional<std::vector<Account>> all) {
        if (all) {
            then(std::move(*all));
            return;
        }
        // Closed: the Vault's own prompt comes, a question like the window.
        inTurn(true, [this, then] {
            m_current->asked = true;
            m_host.accounts(m_current->site, true, unlocking(during([this, then](std::optional<std::vector<Account>> opened) {
                if (opened)
                    m_current->asked = false; // it was answered
                then(opened ? std::move(*opened) : std::vector<Account>());
            })));
        });
    }));
}

void Authenticator::prove(std::function<void()> then)
{
    m_current->phase = Phase::Proving;
    m_host.prove(during([this, then = std::move(then)](bool proved) {
        if (m_current->phase != Phase::Proving)
            return;
        m_current->phase = Phase::Working;
        if (!proved)
            refuse();
        else
            whenOpen(then); // locked meanwhile: nothing is signed
    }));
}

void Authenticator::choose(std::uint32_t channel, const Bytes &message, Ctap yes)
{
    if (!begin(channel, message))
        return;
    whenOpen([this, yes] {
        ask({Question::Kind::Choose, {}, {}}, [this, yes](std::optional<std::size_t> choice) {
            if (choice)
                finish(yes);
            else
                refuse();
        });
    });
}

void Authenticator::makeCredential(std::uint32_t channel, const Bytes &message)
{
    const auto map = cbor::read(ByteView(message).subspan(1));
    if (!map || !map->is(Value::Type::Map)) {
        reply(channel, Ctap::InvalidCbor);
        return;
    }
    CreateRequest request;
    Ctap status = readCreate(*map, request);
    if (status == Ctap::Ok && map->find(8))
        status = Ctap::InvalidParameter; // a PIN proof, of a PIN that nobody could set
    if (status != Ctap::Ok) {
        reply(channel, status);
        return;
    }
    if (!begin(channel, message))
        return;
    m_current->site = request.site;
    m_current->clientDataHash = request.clientDataHash;
    const auto afterExcluded = [this, account = request.account](std::optional<Bytes> excluded) {
        if (excluded) {
            alreadyHere(*excluded);
            return;
        }
        m_host.exists({m_current->site, std::nullopt, account.user}, during([this, account](bool found) {
            ask({found ? Question::Kind::Replace : Question::Kind::Create, m_current->site, {account}}, [this, account, found](std::optional<std::size_t> choice) {
                if (!choice)
                    refuse();
                else
                    prove([this, account, found] { create(account, found); });
            });
        }));
    };
    whenOpen([this, excluded = std::move(request.excluded), afterExcluded] { findAny(m_current->site, excluded, 0, during(afterExcluded)); });
}

void Authenticator::alreadyHere(const Bytes &credential)
{
    // The window names the account of the passkey that is here, which may not be the one the site makes now.
    withAccounts([this, credential](std::vector<Account> all) {
        std::erase_if(all, [&](const Account &account) { return account.credential != credential; });
        if (all.empty()) {
            refuse(); // the Vault stayed closed
            return;
        }
        // The site learns that this computer has the passkey only once the person has seen it.
        ask({Question::Kind::Exists, m_current->site, {all.front()}}, [this](std::optional<std::size_t> read) {
            if (read)
                finish(Ctap::CredentialExcluded);
            else
                refuse();
        });
    });
}

void Authenticator::create(Account account, bool replaces)
{
    account.credential = m_host.random(kCredentialSize);
    account.created = m_host.date();
    auto pair = newKeyPair();
    if (account.credential.size() != kCredentialSize || !pair) {
        refuse();
        return;
    }
    Bytes data = authenticatorData(m_current->site, kPresent | kVerified | kAttested);
    data.insert(data.end(), aaguid().begin(), aaguid().end());
    data.push_back(0);
    data.push_back(std::uint8_t(kCredentialSize));
    data.insert(data.end(), account.credential.begin(), account.credential.end());
    cbor::Writer cose;
    cose.map(5).number(1).number(2).number(3).number(kEs256).number(-1).number(1).number(-2).bytes(pair->x).number(-3).bytes(pair->y);
    data.insert(data.end(), cose.data().begin(), cose.data().end());
    cbor::Writer w;
    w.map(3).number(1).text("none").number(2).bytes(data).number(3).map(0);

    const std::string site = m_current->site;
    m_host.save(site, account, std::move(pair->key), unlocking([this, serial = m_current->serial, site, account, replaces, body = w.data()](bool saved) {
        if (!m_current || m_current->serial != serial) {
            // The browser gave up meanwhile: a passkey that no site knows would stay in the Vault.
            if (saved)
                m_host.remove(account.credential);
            return;
        }
        if (!saved) {
            refuse();
            return;
        }
        m_failures = 0;
        finish(Ctap::Ok, body);
        if (!replaces)
            return;
        // The one it takes the place of goes only now that the new one is kept. The Vault is open: it just kept it.
        m_host.accounts(site, false, [this, account](std::optional<std::vector<Account>> all) {
            if (!all)
                return;
            for (const Account &other : *all)
                if (other.user == account.user && other.credential != account.credential)
                    m_host.remove(other.credential);
        });
    }));
}

void Authenticator::getAssertion(std::uint32_t channel, const Bytes &message)
{
    const auto map = cbor::read(ByteView(message).subspan(1));
    if (!map || !map->is(Value::Type::Map)) {
        reply(channel, Ctap::InvalidCbor);
        return;
    }
    SignRequest request;
    Ctap status = readSign(*map, request);
    if (status == Ctap::Ok && map->find(6))
        status = Ctap::InvalidParameter;
    if (status != Ctap::Ok) {
        reply(channel, status);
        return;
    }
    if (request.silent) {
        probe(channel, request.site, std::move(request.allowed));
        return;
    }
    if (!begin(channel, message))
        return;
    m_current->site = request.site;
    m_current->clientDataHash = request.clientDataHash;
    m_current->listed = request.listed;

    const auto offer = [this, allowed = request.allowed](std::vector<Account> accounts) {
        if (m_current->listed)
            std::erase_if(accounts, [&](const Account &account) { return std::find(allowed.begin(), allowed.end(), account.credential) == allowed.end(); });
        if (accounts.empty()) {
            // The Vault stayed closed. The person has not read which site asks: it learns no more than when nothing is here.
            silence();
            return;
        }
        ask({Question::Kind::SignIn, m_current->site, accounts}, [this, accounts](std::optional<std::size_t> choice) {
            if (!choice || *choice >= accounts.size())
                refuse();
            else
                prove([this, account = accounts[*choice]] { sign(account); });
        });
    };
    const auto found = [this, offer](bool here) {
        if (!here) {
            // As a key that nobody touches: the browser offers the person's phone or another key meanwhile. "No passkey" would end
            // the whole request in Chromium.
            silence();
            return;
        }
        withAccounts(offer);
    };
    // Open first: in a locked session the answer is the same whether something is here or not.
    whenOpen([this, allowed = std::move(request.allowed), found] {
        if (m_current->listed)
            findAny(m_current->site, allowed, 0, during([found](std::optional<Bytes> id) { found(id.has_value()); }));
        else
            m_host.exists({m_current->site, std::nullopt, std::nullopt}, during(found));
    });
}

void Authenticator::probe(std::uint32_t channel, const std::string &site, std::vector<Bytes> ids)
{
    // "Is one of these here?", asked without the person. Said from the attributes, with no signature and neither flag of the person: nobody
    // can sign in with it. In a locked session, none is.
    const std::uint64_t serial = m_probes[channel] = ++m_serial;
    const auto say = [this, channel, site, serial](std::optional<Bytes> id) {
        // Over: its channel has begun something else since, and would take this for the answer.
        const auto mine = m_probes.find(channel);
        if (mine == m_probes.end() || mine->second != serial)
            return;
        m_probes.erase(mine);
        if (!id) {
            m_unknown.push_back(channel);
            if (m_unknown.size() > CtapHid::kMaxChannels)
                m_unknown.pop_front();
            reply(channel, Ctap::NoCredentials);
            return;
        }
        cbor::Writer w;
        w.map(3).number(1).map(2).text("id").bytes(*id).text("type").text(kPublicKey);
        w.number(2).bytes(authenticatorData(site, 0)).number(3).bytes({});
        reply(channel, Ctap::Ok, w.data());
    };
    m_host.sessionOpen([this, site, ids = std::move(ids), say](bool open) {
        if (open)
            findAny(site, ids, 0, say);
        else
            say(std::nullopt);
    });
}

void Authenticator::sign(const Account &account)
{
    m_host.key(m_current->site, account.credential, unlocking(during([this, account](SecretBytes key) {
        const Bytes data = authenticatorData(m_current->site, kPresent | kVerified);
        Bytes message = data;
        message.insert(message.end(), m_current->clientDataHash.begin(), m_current->clientDataHash.end());
        const Bytes signature = signWith(key, message);
        if (signature.empty()) {
            refuse();
            return;
        }
        const bool listed = m_current->listed;
        const bool named = !listed && !account.name.empty();
        const bool shown = !listed && !account.displayName.empty();
        cbor::Writer w;
        w.map(listed ? 4 : 5);
        w.number(1).map(2).text("id").bytes(account.credential).text("type").text(kPublicKey);
        w.number(2).bytes(data);
        w.number(3).bytes(signature);
        w.number(4).map(1 + std::size_t(named) + std::size_t(shown)).text("id").bytes(account.user);
        if (named)
            w.text("name").text(account.name);
        if (shown)
            w.text("displayName").text(account.displayName);
        if (!listed)
            w.number(6).boolean(true); // chosen here: the browser does not ask again
        m_failures = 0;
        finish(Ctap::Ok, w.data());
    })));
}

void Authenticator::silence()
{
    failed();
    m_current->phase = Phase::Silent;
}

void Authenticator::failed()
{
    if (!std::exchange(m_current->asked, false))
        return;
    const std::uint64_t now = m_host.now();
    if (now - m_failedAt >= kForgetFailuresMs)
        m_failures = 0;
    ++m_failures;
    m_failedAt = now;
}

std::uint64_t Authenticator::delay() const
{
    const std::uint64_t past = m_host.now() - m_failedAt;
    if (m_failures < kFreeFailures || past >= kForgetFailuresMs)
        return 0;
    const std::uint64_t wait = std::min(kFirstDelayMs << std::min(m_failures - kFreeFailures, 8), kLongestDelayMs);
    return past >= wait ? 0 : wait - past;
}

void Authenticator::refuse()
{
    m_refused = m_current->digest;
    m_refusedAt = m_host.now();
    failed();
    finish(Ctap::OperationDenied);
}

void Authenticator::finish(Ctap status, ByteView body)
{
    const std::uint32_t channel = m_current->channel;
    const bool shown = m_current->shown;
    m_current.reset();
    if (shown)
        m_host.dismiss();
    reply(channel, status, body);
}

void Authenticator::cancel(std::uint32_t channel)
{
    if (m_probes.erase(channel) > 0)
        reply(channel, Ctap::Cancelled); // goes nowhere when the channel began again
    if (!m_current || m_current->channel != channel)
        return;
    failed();
    finish(Ctap::Cancelled);
}

void Authenticator::tick()
{
    if (!m_current)
        return;
    if (m_host.now() - m_current->since >= kPatienceMs) {
        failed();
        finish(Ctap::ActionTimeout);
        return;
    }
    if (m_current->phase == Phase::Paced)
        takeTurn();
    if (m_current)
        m_host.keepAlive(m_current->channel, m_current->phase == Phase::Working ? CtapHid::Status::Processing : CtapHid::Status::WaitingForPerson);
}

void Authenticator::reset()
{
    m_probes.clear();
    m_unknown.clear();
    if (!m_current)
        return;
    failed();
    const bool shown = m_current->shown;
    m_current.reset();
    if (shown)
        m_host.dismiss();
}

} // namespace grassfield::passkeys
