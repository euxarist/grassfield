// What a security key answers to a browser (FIDO CTAP 2.0; docs/specs/passkeys.md; ADR-0117), without a system of its own: the Vault, the
// window that asks, the proof that it is the person and the clock are given to it, so the unit tests hold every rule here.
//
// The rule that everything serves: a signature is made in one place (sign()), and the only way there goes through the window, then
// the proof. `uv` and `up` are said nowhere else.
#pragma once

#include "ctaphid.h"
#include "passkey.h"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace grassfield::passkeys {

// CTAP2's answers used here.
enum class Ctap : std::uint8_t {
    Ok = 0x00,
    InvalidCommand = 0x01,
    InvalidParameter = 0x02,
    UnexpectedType = 0x11,
    InvalidCbor = 0x12,
    MissingParameter = 0x14,
    CredentialExcluded = 0x19,
    UnsupportedAlgorithm = 0x26,
    OperationDenied = 0x27,
    InvalidOption = 0x2c,
    Cancelled = 0x2d,
    NoCredentials = 0x2e,
    ActionTimeout = 0x2f,
    NotAllowed = 0x30,
    PinNotSet = 0x35,
};

// What the window asks.
struct Question {
    enum class Kind {
        Create, // make a passkey for this site and account
        Replace, // the same, for an account that has one here
        SignIn, // use one of these
        Exists, // there is one already: nothing to do but read it
        Choose, // the browser asks which of several keys to use; no site is named
    };
    Kind kind = Kind::SignIn;
    std::string site;
    std::vector<Account> accounts;
};

class Authenticator
{
public:
    // Which passkeys: of a site, and of one account or one credential when given. Read from the attributes: nothing is unlocked.
    struct Query {
        std::string site;
        std::optional<Bytes> credential;
        std::optional<Bytes> user;
    };

    struct Host {
        std::function<void(std::uint32_t channel, ByteView body)> answer;
        std::function<void(std::uint32_t channel)> busy;
        std::function<void(std::uint32_t channel, CtapHid::Status status)> keepAlive;

        std::function<void(const Query &query, std::function<void(bool found)>)> exists;
        // The accounts of a site, the newest first. Nothing: the Vault is closed, or stayed so when it was let ask (`mayAsk`) to be unlocked.
        std::function<void(const std::string &site, bool mayAsk, std::function<void(std::optional<std::vector<Account>>)>)> accounts;
        std::function<void(const std::string &site, const Bytes &credential, std::function<void(SecretBytes key)>)> key;
        std::function<void(const std::string &site, const Account &account, SecretBytes key, std::function<void(bool saved)>)> save;
        std::function<void(const Bytes &credential)> remove;

        // The window: the index of the account, nothing when the person refused or closed it.
        std::function<void(const Question &question, std::function<void(std::optional<std::size_t>)>)> ask;
        // The person proves it is them, now.
        std::function<void(std::function<void(bool proved)>)> prove;
        // The window and the proof go: nobody waits for them any more.
        std::function<void()> dismiss;
        // This session is the one on the screen, and is not locked: asked before the Vault, for whatever comes from a browser.
        std::function<void(std::function<void(bool open)>)> sessionOpen;

        std::function<std::uint64_t()> now; // ms, from any start
        std::function<std::uint64_t()> date; // seconds since 1970
        std::function<Bytes(std::size_t)> random;
    };

    // A request waits this long for the person, less when its browser says so before.
    static constexpr std::uint64_t kPatienceMs = 5 * 60 * 1000;
    // The same request sent again after a refusal is refused again without a window.
    static constexpr std::uint64_t kRefusalMs = 2 * 60 * 1000;
    // Questions that led to nothing, our window's and the Vault's: so many come at once, then each one waits longer.
    static constexpr int kFreeFailures = 3;
    static constexpr std::uint64_t kFirstDelayMs = 10 * 1000;
    static constexpr std::uint64_t kLongestDelayMs = 2 * 60 * 1000;
    static constexpr std::uint64_t kForgetFailuresMs = 10 * 60 * 1000;

    explicit Authenticator(Host host);

    void request(std::uint32_t channel, const Bytes &message);
    void cancel(std::uint32_t channel);
    // Every 100 ms while busy().
    void tick();
    bool busy() const { return m_current.has_value(); }
    // Nobody has the device open any more: whatever was asked is over.
    void reset();
    // The Vault's service went, and its prompt with it: what it was asked is never answered.
    void vaultGone() { m_unlocking = std::make_shared<int>(0); }

    static const std::array<std::uint8_t, 16> &aaguid();
    // A name of a site as WebAuthn has them: a domain in its ASCII form (a name in another script reads xn--…, so it never passes for another).
    static bool validSite(std::string_view site);

private:
    enum class Phase { Working, Silent, Paced, Asking, Proving };

    struct Current {
        std::uint32_t channel = 0;
        std::uint64_t serial = 0;
        std::uint64_t since = 0;
        Bytes digest;
        Phase phase = Phase::Working;
        bool shown = false; // there is a window or a proof to take back
        bool asked = false; // the person was asked something: a failure when the request ends without a yes
        std::string site;
        Bytes clientDataHash;
        bool listed = false; // the browser named the passkeys it takes
        std::function<void()> then; // Paced: what comes with its turn
        bool unlocks = false; // and that is the Vault's prompt
    };

    void getInfo(std::uint32_t channel);
    void makeCredential(std::uint32_t channel, const Bytes &message);
    void getAssertion(std::uint32_t channel, const Bytes &message);
    void probe(std::uint32_t channel, const std::string &site, std::vector<Bytes> ids);
    void choose(std::uint32_t channel, const Bytes &message, Ctap yes);

    bool begin(std::uint32_t channel, const Bytes &message);
    // The first of `ids` that is here, from `at` on.
    void findAny(const std::string &site, std::vector<Bytes> ids, std::size_t at, std::function<void(std::optional<Bytes>)> done);
    void whenOpen(std::function<void()> then);
    // What asks the person waits for its turn: the pace, one unlocking prompt at a time, and a session that is open. Locked by then: silence.
    void inTurn(bool unlocks, std::function<void()> then);
    void takeTurn();
    void ask(Question question, std::function<void(std::optional<std::size_t>)> decided);
    // The accounts of the site, none when the Vault stays closed.
    void withAccounts(std::function<void(std::vector<Account>)> then);
    void prove(std::function<void()> then);
    void alreadyHere(const Bytes &credential);
    void create(Account account, bool replaces);
    void sign(const Account &account);

    void refuse();
    // As a key that nobody touches, until the browser gives up.
    void silence();
    void finish(Ctap status, ByteView body = {});
    void reply(std::uint32_t channel, Ctap status, ByteView body = {});
    void failed();
    std::uint64_t delay() const;

    // A callback that does nothing once its request is over.
    template<typename F>
    auto during(F f)
    {
        return [this, serial = m_current->serial, f = std::move(f)](auto &&...args) mutable {
            if (m_current && m_current->serial == serial)
                f(std::forward<decltype(args)>(args)...);
        };
    }

    // The answer of a call that may bring the Vault's prompt. It is never cancelled and outlives a request given up: no request brings another
    // one until it is answered. (What the person has just proved does not wait.)
    template<typename F>
    auto unlocking(F f)
    {
        ++*m_unlocking;
        return [unlocking = m_unlocking, f = std::move(f)](auto &&...args) mutable {
            --*unlocking;
            f(std::forward<decltype(args)>(args)...);
        };
    }

    Host m_host;
    std::optional<Current> m_current;
    std::uint64_t m_serial = 0;
    std::map<std::uint32_t, std::uint64_t> m_probes; // "is this one here?", a channel's own: gone once answered or given up
    Bytes m_refused; // the digest of the last request refused
    std::uint64_t m_refusedAt = 0;
    std::shared_ptr<int> m_unlocking = std::make_shared<int>(0); // calls that may have the Vault's prompt on the screen, of this request or of one given up
    int m_failures = 0;
    std::uint64_t m_failedAt = 0;
    std::deque<std::uint32_t> m_unknown; // channels whose last question was for passkeys that are not here; no more than there are channels
};

} // namespace grassfield::passkeys
