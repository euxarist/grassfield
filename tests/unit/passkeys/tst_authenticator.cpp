// The rules of the security key (apps/passkeys/src/authenticator.h), with a pretend Vault, window, proof and clock: nothing is signed without the
// window and the proof, and each browser gets the answer it expects.
#include "authenticator.h"
#include "keys.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <random>

#include <openssl/core_names.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/x509.h>

using namespace grassfield::passkeys;
using Kind = Question::Kind;

namespace {

struct Stored {
    std::string site;
    Account account;
    SecretBytes key;
};

struct Answer {
    std::uint32_t channel = 0;
    Ctap status = Ctap::Ok;
    Bytes body;
};

// The person's side and the system's: each question waits until the test answers it, unless `yes` answers all of them.
struct World {
    std::vector<Stored> vault;
    std::vector<Answer> answers;
    std::vector<std::uint32_t> busy;
    int keptAlive = 0;
    CtapHid::Status lastStatus = CtapHid::Status::Processing;
    bool open = true;
    bool vaultClosed = false;
    bool vaultOpens = true; // when it is let ask
    bool holdUnlock = false;
    int unlocks = 0; // prompts of the Vault
    std::vector<std::function<void(bool)>> prompts; // the ones that nobody answered yet
    bool saves = true;
    int vaultOpened = 0;
    int searches = 0;
    bool holdSearch = false;
    std::vector<std::function<void()>> held; // the searches that the Vault has not answered yet
    int keysRead = 0;
    std::uint64_t now = 1000000;
    std::vector<Question> questions;
    std::function<void(std::optional<std::size_t>)> window;
    std::function<void(bool)> proof;
    std::function<void(bool)> saving;
    bool holdSave = false;
    int proofs = 0;
    int dismissed = 0;
    std::uint8_t next = 1;
    Authenticator key{host()};

    Authenticator::Host host()
    {
        return {
            .answer =
                [this](std::uint32_t c, ByteView b) {
                    ASSERT_FALSE(b.empty());
                    answers.push_back({c, Ctap(b[0]), Bytes(b.begin() + 1, b.end())});
                    if (b.size() > 1) {
                        EXPECT_TRUE(cbor::read(b.subspan(1))) << "an answer that is not canonical";
                    }
                },
            .busy = [this](std::uint32_t c) { busy.push_back(c); },
            .keepAlive =
                [this](std::uint32_t, CtapHid::Status s) {
                    ++keptAlive;
                    lastStatus = s;
                },
            .exists =
                [this](const Authenticator::Query &q, std::function<void(bool)> done) {
                    ++searches;
                    const bool found = std::any_of(vault.begin(), vault.end(), [&](const Stored &s) {
                        return s.site == q.site && (!q.credential || *q.credential == s.account.credential) && (!q.user || *q.user == s.account.user);
                    });
                    if (holdSearch)
                        held.push_back([done, found] { done(found); });
                    else
                        done(found);
                },
            .accounts =
                [this](const std::string &site, bool mayAsk, std::function<void(std::optional<std::vector<Account>>)> done) {
                    ++vaultOpened;
                    const auto answer = [this, site, done](bool opens) {
                        vaultClosed = vaultClosed && !opens;
                        if (vaultClosed)
                            return done(std::nullopt);
                        std::vector<Account> all;
                        for (const Stored &s : vault)
                            if (s.site == site)
                                all.push_back(s.account);
                        done(std::move(all));
                    };
                    if (!vaultClosed || !mayAsk)
                        return answer(false);
                    ++unlocks;
                    if (holdUnlock)
                        prompts.push_back(answer);
                    else
                        answer(vaultOpens);
                },
            .key =
                [this](const std::string &site, const Bytes &credential, std::function<void(SecretBytes)> done) {
                    ++keysRead;
                    for (const Stored &s : vault)
                        if (s.site == site && s.account.credential == credential)
                            return done(SecretBytes(s.key.get()));
                    done({});
                },
            .save =
                [this](const std::string &site, const Account &account, SecretBytes key, std::function<void(bool)> done) {
                    const auto finish = [this, site, account, key = std::make_shared<SecretBytes>(std::move(key)), done](bool well) {
                        if (well)
                            vault.push_back({site, account, SecretBytes(key->get())});
                        done(well);
                    };
                    if (holdSave)
                        saving = finish;
                    else
                        finish(saves);
                },
            .remove = [this](const Bytes &credential) { std::erase_if(vault, [&](const Stored &s) { return s.account.credential == credential; }); },
            .ask =
                [this](const Question &q, std::function<void(std::optional<std::size_t>)> done) {
                    questions.push_back(q);
                    window = std::move(done);
                },
            .prove =
                [this](std::function<void(bool)> done) {
                    ++proofs;
                    proof = std::move(done);
                },
            .dismiss = [this] { ++dismissed; },
            .sessionOpen = [this](std::function<void(bool)> done) { done(open); },
            .now = [this] { return now; },
            .date = [this] { return now / 1000; },
            .random =
                [this](std::size_t size) {
                    Bytes b(size, 0xaa);
                    b[0] = next++;
                    return b;
                },
        };
    }

    void click(std::optional<std::size_t> choice = 0)
    {
        ASSERT_TRUE(window) << "no window";
        std::exchange(window, nullptr)(choice);
    }
    void prove(bool well = true)
    {
        ASSERT_TRUE(proof) << "nobody asks for a proof";
        std::exchange(proof, nullptr)(well);
    }
    Answer last()
    {
        if (answers.empty()) {
            ADD_FAILURE() << "no answer";
            return {0, Ctap(0xff), {}};
        }
        const Answer a = answers.back();
        answers.clear();
        return a;
    }
    // Time passes, as the service has it.
    void wait(std::uint64_t ms)
    {
        for (const std::uint64_t end = now + ms; now < end;) {
            now += 100;
            key.tick();
        }
    }
};

const Bytes kHash(32, 0x42);
const Bytes kUser{9, 8, 7};

struct Create {
    std::string site = "example.org";
    Bytes user = kUser;
    std::string name = "ewa@example.org";
    std::vector<Bytes> excluded = {};
    int algorithm = -7;
    Bytes hash = kHash;

    Bytes wire() const
    {
        cbor::Writer w;
        w.map(excluded.empty() ? 5 : 6);
        w.number(1).bytes(hash);
        w.number(2).map(1).text("id").text(site);
        w.number(3).map(3).text("id").bytes(user).text("name").text(name).text("displayName").text("Ewa");
        w.number(4).array(1).map(2).text("alg").number(algorithm).text("type").text("public-key");
        if (!excluded.empty()) {
            w.number(5).array(excluded.size());
            for (const Bytes &id : excluded)
                w.map(2).text("id").bytes(id).text("type").text("public-key");
        }
        w.number(7).map(2).text("rk").boolean(true).text("uv").boolean(true);
        Bytes m{0x01};
        m.insert(m.end(), w.data().begin(), w.data().end());
        return m;
    }
};

struct Sign {
    std::string site = "example.org";
    std::vector<Bytes> allowed = {};
    bool up = true;
    Bytes hash = kHash;

    Bytes wire() const
    {
        cbor::Writer w;
        w.map(allowed.empty() ? 3 : 4).number(1).text(site).number(2).bytes(hash);
        if (!allowed.empty()) {
            w.number(3).array(allowed.size());
            for (const Bytes &id : allowed)
                w.map(2).text("id").bytes(id).text("type").text("public-key");
        }
        w.number(5).map(1).text("up").boolean(up);
        Bytes m{0x02};
        m.insert(m.end(), w.data().begin(), w.data().end());
        return m;
    }
};

struct Registered {
    Bytes data;
    Bytes credential;
    Bytes x, y;
};

Registered registered(const Answer &a)
{
    EXPECT_EQ(a.status, Ctap::Ok);
    const auto v = cbor::read(a.body);
    if (!v || !v->find(2))
        return {};
    Registered r{v->find(2)->bytes(), {}, {}, {}};
    EXPECT_EQ(v->find(1)->text(), "none");
    EXPECT_EQ(v->find(3)->entries(), 0u);
    r.credential.assign(r.data.begin() + 55, r.data.begin() + 55 + 32);
    const auto cose = cbor::read(ByteView(r.data).subspan(55 + 32));
    if (!cose)
        return r;
    EXPECT_TRUE(cose->find(1)->isNumber(2));
    EXPECT_TRUE(cose->find(3)->isNumber(-7));
    r.x = cose->value(3).bytes();
    r.y = cose->value(4).bytes();
    return r;
}

bool verifies(const Registered &r, const Bytes &data, const Bytes &hash, const Bytes &signature)
{
    Bytes point{4};
    point.insert(point.end(), r.x.begin(), r.x.end());
    point.insert(point.end(), r.y.begin(), r.y.end());
    char group[] = "P-256";
    OSSL_PARAM params[] = {OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, group, 0),
                           OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY, point.data(), point.size()), OSSL_PARAM_construct_end()};
    EVP_PKEY_CTX *context = EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr);
    EVP_PKEY *key = nullptr;
    bool ok = EVP_PKEY_fromdata_init(context) == 1 && EVP_PKEY_fromdata(context, &key, EVP_PKEY_PUBLIC_KEY, params) == 1;
    Bytes message = data;
    message.insert(message.end(), hash.begin(), hash.end());
    EVP_MD_CTX *digest = EVP_MD_CTX_new();
    ok = ok && EVP_DigestVerifyInit(digest, nullptr, EVP_sha256(), nullptr, key) == 1
        && EVP_DigestVerify(digest, signature.data(), signature.size(), message.data(), message.size()) == 1;
    EVP_MD_CTX_free(digest);
    EVP_PKEY_free(key);
    EVP_PKEY_CTX_free(context);
    return ok;
}

// A passkey made the whole way.
Registered make(World &w, const Create &create = {})
{
    w.key.request(1, create.wire());
    w.click();
    w.prove();
    return registered(w.last());
}

} // namespace

TEST(Authenticator, SaysWhatItIs)
{
    World w;
    w.key.request(1, {0x04});
    const Answer a = w.last();
    EXPECT_EQ(a.status, Ctap::Ok);
    const auto v = cbor::read(a.body);
    ASSERT_TRUE(v);
    ASSERT_EQ(v->find(1)->items().size(), 1u);
    EXPECT_EQ(v->find(1)->items()[0].text(), "FIDO_2_0");
    EXPECT_EQ(v->find(3)->bytes(), Bytes(Authenticator::aaguid().begin(), Authenticator::aaguid().end()));
    EXPECT_TRUE(v->find(4)->find("rk")->boolean());
    EXPECT_TRUE(v->find(4)->find("uv")->boolean());
    EXPECT_TRUE(v->find(4)->find("up")->boolean());
    EXPECT_EQ(v->find(4)->entries(), 3u) << "no clientPin, no pinUvAuthToken: no browser asks for a code";
    EXPECT_EQ(v->find(5)->number(), CtapHid::kMaxMessage);
}

TEST(Authenticator, MakesAPasskeyAndSignsWithIt)
{
    World w;
    w.key.request(1, Create{}.wire());
    ASSERT_EQ(w.questions.size(), 1u);
    EXPECT_EQ(w.questions[0].kind, Kind::Create);
    EXPECT_EQ(w.questions[0].site, "example.org");
    ASSERT_EQ(w.questions[0].accounts.size(), 1u);
    EXPECT_EQ(w.questions[0].accounts[0].name, "ewa@example.org");
    EXPECT_EQ(w.proofs, 0) << "the proof comes after the answer";
    w.click();
    EXPECT_EQ(w.proofs, 1);
    EXPECT_TRUE(w.vault.empty()) << "and the key after the proof";
    EXPECT_TRUE(w.answers.empty());
    w.prove();
    const Registered r = registered(w.last());
    ASSERT_EQ(w.vault.size(), 1u);
    EXPECT_EQ(w.vault[0].account.credential, r.credential);
    ASSERT_GE(r.data.size(), 87u);
    EXPECT_EQ(Bytes(r.data.begin(), r.data.begin() + 32), sha256(ByteView(reinterpret_cast<const std::uint8_t *>("example.org"), 11)));
    EXPECT_EQ(r.data[32], 0x5d) << "present, verified, backup eligible, backed up, with a key";
    EXPECT_EQ(Bytes(r.data.begin() + 33, r.data.begin() + 37), Bytes(4, 0)) << "no counter";

    w.key.request(1, Sign{}.wire());
    ASSERT_EQ(w.questions.size(), 2u);
    EXPECT_EQ(w.questions[1].kind, Kind::SignIn);
    EXPECT_EQ(w.keysRead, 0);
    w.click();
    EXPECT_EQ(w.keysRead, 0) << "the key leaves the Vault after the proof";
    w.prove();
    EXPECT_EQ(w.keysRead, 1);
    const Answer a = w.last();
    ASSERT_EQ(a.status, Ctap::Ok);
    const auto v = cbor::read(a.body);
    ASSERT_TRUE(v);
    EXPECT_EQ(v->find(1)->find("id")->bytes(), r.credential);
    EXPECT_EQ(v->find(2)->bytes()[32], 0x1d);
    EXPECT_EQ(v->find(2)->bytes().size(), 37u);
    EXPECT_TRUE(verifies(r, v->find(2)->bytes(), kHash, v->find(3)->bytes()));
    EXPECT_FALSE(verifies(r, v->find(2)->bytes(), Bytes(32, 1), v->find(3)->bytes()));
    EXPECT_EQ(v->find(4)->find("id")->bytes(), kUser);
    EXPECT_EQ(v->find(4)->find("name")->text(), "ewa@example.org");
    EXPECT_TRUE(v->find(6)->boolean()) << "chosen here: the browser does not ask again";
    EXPECT_EQ(v->find(5), nullptr);

    w.key.request(1, Sign{.allowed = {Bytes(16, 1), r.credential}}.wire());
    w.click();
    w.prove();
    const auto listed = cbor::read(w.last().body);
    ASSERT_TRUE(listed);
    EXPECT_EQ(listed->find(6), nullptr) << "Chromium refuses userSelected when it gave a list";
    EXPECT_EQ(listed->find(4)->entries(), 1u);
}

// The heart of it: every way that is not "yes" then a proof ends without a key read, made or used.
TEST(Authenticator, NothingIsSignedWithoutTheWindowAndTheProof)
{
    World w;
    const Registered r = make(w);
    const auto untouched = [&](Ctap status, const char *what) {
        EXPECT_EQ(w.last().status, status) << what;
        EXPECT_EQ(w.keysRead, 0) << what;
        EXPECT_EQ(w.vault.size(), 1u) << what;
        EXPECT_FALSE(w.key.busy()) << what;
        w.now += Authenticator::kForgetFailuresMs;
    };
    std::uint8_t n = 0;
    for (const bool creates : {true, false}) {
        const auto ask = [&] {
            ++n; // another challenge each time, as a site gives
            w.key.request(1, creates ? Create{.user = {5, n}, .hash = Bytes(32, n)}.wire() : Sign{.hash = Bytes(32, n)}.wire());
        };
        ask();
        w.click(std::nullopt);
        untouched(Ctap::OperationDenied, "refused in the window");
        ask();
        w.click();
        w.prove(false);
        untouched(Ctap::OperationDenied, "no proof");
        ask();
        w.key.cancel(1);
        untouched(Ctap::Cancelled, "the browser gives up while the window is there");
        w.click();
        EXPECT_FALSE(w.proof) << "an answer that comes too late";
        ask();
        w.click();
        w.key.cancel(1);
        untouched(Ctap::Cancelled, "the browser gives up during the proof");
        w.prove();
        EXPECT_TRUE(w.answers.empty());
        EXPECT_EQ(w.keysRead, 0);
        ask();
        w.click();
        w.open = false;
        w.prove();
        untouched(Ctap::OperationDenied, "locked during the proof");
        ask();
        untouched(Ctap::OperationDenied, "locked before the window");
        w.open = true;
        ask();
        w.wait(Authenticator::kPatienceMs);
        untouched(Ctap::ActionTimeout, "nobody answers");
        ask();
        w.click();
        w.key.reset();
        EXPECT_TRUE(w.answers.empty()) << "nobody is there to hear it";
        w.prove();
        EXPECT_TRUE(w.answers.empty());
        EXPECT_EQ(w.keysRead, 0);
        EXPECT_EQ(w.vault.size(), 1u);
        w.now += Authenticator::kForgetFailuresMs;
    }
    // An account that was not offered.
    w.key.request(1, Sign{.hash = Bytes(32, 0xfe)}.wire());
    w.click(1);
    untouched(Ctap::OperationDenied, "a place that is not in the list");
    EXPECT_EQ(w.vault[0].account.credential, r.credential);
}

TEST(Authenticator, ChoosesAmongTheAccountsOfTheSite)
{
    World w;
    const Registered one = make(w, {.user = {1}, .name = "one"});
    const Registered two = make(w, {.user = {2}, .name = "two"});
    make(w, {.site = "other.org", .user = {3}, .name = "elsewhere"});
    w.key.request(1, Sign{}.wire());
    ASSERT_EQ(w.questions.back().accounts.size(), 2u);
    w.click(1);
    w.prove();
    const auto v = cbor::read(w.last().body);
    ASSERT_TRUE(v);
    EXPECT_EQ(v->find(4)->find("name")->text(), "two");
    EXPECT_TRUE(verifies(two, v->find(2)->bytes(), kHash, v->find(3)->bytes()));
    EXPECT_FALSE(verifies(one, v->find(2)->bytes(), kHash, v->find(3)->bytes()));
    w.key.request(1, Sign{.allowed = {two.credential}}.wire());
    ASSERT_EQ(w.questions.back().accounts.size(), 1u) << "only those the site takes";
    EXPECT_EQ(w.questions.back().accounts[0].name, "two");
    w.key.request(1, {0x08});
    EXPECT_EQ(w.last().status, Ctap::NotAllowed) << "there is never a next answer";
}

// Of another site, or not here: as a key that nobody touches, so that the browser can offer another way.
TEST(Authenticator, WaitsInSilenceWhenItHasNothing)
{
    World w;
    const Registered r = make(w);
    w.questions.clear();
    int count = 0;
    for (const Sign &sign : {Sign{.site = "example.com"}, Sign{.site = "sub.example.org"}, Sign{.allowed = {Bytes(32, 5)}}, Sign{.site = "example.com", .allowed = {r.credential}}}) {
        w.key.request(1, sign.wire());
        EXPECT_TRUE(w.key.busy());
        w.keptAlive = 0;
        w.wait(1000);
        EXPECT_EQ(w.keptAlive, 10);
        EXPECT_EQ(w.lastStatus, CtapHid::Status::WaitingForPerson);
        EXPECT_TRUE(w.answers.empty());
        w.key.cancel(1);
        EXPECT_EQ(w.last().status, Ctap::Cancelled);
        ++count;
    }
    EXPECT_EQ(count, 4);
    EXPECT_TRUE(w.questions.empty());
    EXPECT_EQ(w.dismissed, 1) << "only the first passkey's window";
    // It gives its place to a request that has something.
    w.key.request(1, Sign{.site = "example.com"}.wire());
    w.key.request(2, Sign{}.wire());
    ASSERT_EQ(w.answers.size(), 1u);
    EXPECT_EQ(w.answers[0].channel, 1u);
    EXPECT_EQ(w.answers[0].status, Ctap::Cancelled);
    EXPECT_EQ(w.questions.size(), 1u);
}

TEST(Authenticator, ProbesAreAnsweredWithoutASignature)
{
    World w;
    const Registered r = make(w);
    w.key.request(1, Sign{.allowed = {Bytes(32, 5)}, .up = false}.wire());
    EXPECT_EQ(w.last().status, Ctap::NoCredentials);
    w.key.request(1, Sign{.up = false}.wire());
    EXPECT_EQ(w.last().status, Ctap::NoCredentials) << "without a list, nothing is told";
    w.key.request(1, Sign{.site = "example.com", .allowed = {r.credential}, .up = false}.wire());
    EXPECT_EQ(w.last().status, Ctap::NoCredentials);
    w.key.request(1, Sign{.allowed = {Bytes(64, 5), r.credential}, .up = false}.wire());
    const Answer a = w.last();
    ASSERT_EQ(a.status, Ctap::Ok);
    const auto v = cbor::read(a.body);
    ASSERT_TRUE(v);
    EXPECT_EQ(v->find(1)->find("id")->bytes(), r.credential);
    EXPECT_EQ(v->find(2)->bytes()[32] & 0x05, 0) << "neither present nor verified";
    EXPECT_TRUE(v->find(3)->bytes().empty());
    EXPECT_EQ(v->find(4), nullptr);
    EXPECT_EQ(w.keysRead, 0);
    EXPECT_EQ(w.vaultOpened, 0) << "the Vault stays as it is";
    EXPECT_EQ(w.questions.size(), 1u);
    EXPECT_FALSE(w.key.busy());
}

TEST(Authenticator, SaysThatAPasskeyExistsOnlyOnceItWasRead)
{
    World w;
    const Registered r = make(w);
    w.key.request(1, Create{.excluded = {Bytes(32, 1), r.credential}}.wire());
    EXPECT_EQ(w.questions.back().kind, Kind::Exists);
    EXPECT_TRUE(w.answers.empty());
    w.click();
    EXPECT_EQ(w.last().status, Ctap::CredentialExcluded);
    w.key.request(1, Create{.excluded = {r.credential}, .hash = Bytes(32, 3)}.wire());
    w.click(std::nullopt);
    EXPECT_EQ(w.last().status, Ctap::OperationDenied) << "closed: the site learns nothing";
    EXPECT_EQ(w.vault.size(), 1u);
    w.key.request(1, Create{.user = {4}, .excluded = {Bytes(32, 1)}}.wire());
    EXPECT_EQ(w.questions.back().kind, Kind::Create) << "a passkey of another key";
}

// The one that is here, not the one the site makes now.
TEST(Authenticator, SaysWhoseIsThePasskeyThatExists)
{
    World w;
    make(w, {.user = {1}, .name = "jan@example.org"});
    const Registered r = make(w);
    w.key.request(1, Create{.user = {4}, .name = "new@example.org", .excluded = {r.credential}}.wire());
    ASSERT_EQ(w.questions.back().kind, Kind::Exists);
    ASSERT_EQ(w.questions.back().accounts.size(), 1u);
    EXPECT_EQ(w.questions.back().accounts[0].name, "ewa@example.org");
    EXPECT_EQ(w.questions.back().accounts[0].credential, r.credential);
    w.click();
    EXPECT_EQ(w.last().status, Ctap::CredentialExcluded);
    const std::size_t asked = w.questions.size();
    w.vaultClosed = true;
    w.vaultOpens = false;
    w.key.request(1, Create{.user = {5}, .excluded = {r.credential}}.wire());
    EXPECT_EQ(w.unlocks, 1);
    EXPECT_EQ(w.last().status, Ctap::OperationDenied) << "nobody could read whose it is";
    EXPECT_EQ(w.questions.size(), asked);
}

// Locked, a site gets one answer, and nobody looks whether something is here.
TEST(Authenticator, ALockedSessionAnswersTheSameWhateverIsHere)
{
    World w;
    const Registered r = make(w);
    w.open = false;
    w.searches = w.vaultOpened = 0;
    w.questions.clear();
    std::uint8_t n = 0;
    const std::vector<std::vector<Bytes>> lists{{}, {r.credential}, {Bytes(32, 5)}};
    for (const std::string site : {"example.org", "nothing.example"})
        for (const std::vector<Bytes> &allowed : lists) {
            w.key.request(1, Sign{.site = site, .allowed = allowed, .hash = Bytes(32, ++n)}.wire());
            EXPECT_FALSE(w.key.busy()) << site << " waits";
            EXPECT_EQ(w.last().status, Ctap::OperationDenied) << site;
            w.key.request(1, Create{.site = site, .excluded = allowed, .hash = Bytes(32, ++n)}.wire());
            EXPECT_EQ(w.last().status, Ctap::OperationDenied) << site;
            w.key.request(1, Sign{.site = site, .allowed = allowed, .up = false}.wire());
            const Answer probe = w.last();
            EXPECT_EQ(probe.status, Ctap::NoCredentials) << site;
            EXPECT_TRUE(probe.body.empty());
        }
    EXPECT_EQ(w.searches, 0);
    EXPECT_EQ(w.vaultOpened, 0);
    EXPECT_TRUE(w.questions.empty());
}

TEST(Authenticator, AProbeGivenUpAnswersNothingElse)
{
    World w;
    const Registered r = make(w);
    w.holdSearch = true;
    const Bytes probe = Sign{.allowed = {r.credential}, .up = false}.wire();
    w.key.request(1, probe);
    ASSERT_EQ(w.held.size(), 1u);
    EXPECT_TRUE(w.answers.empty());
    w.key.cancel(1);
    EXPECT_EQ(w.last().status, Ctap::Cancelled) << "the browser that stops it hears so";
    // The channel goes on: the answer of the first probe comes while another request waits.
    w.key.request(1, Sign{.allowed = {Bytes(32, 5)}, .up = false}.wire());
    ASSERT_EQ(w.held.size(), 2u);
    w.held[0]();
    EXPECT_TRUE(w.answers.empty()) << "that was for the request before";
    w.held[1]();
    ASSERT_EQ(w.answers.size(), 1u);
    EXPECT_EQ(w.last().status, Ctap::NoCredentials);
    // Two channels: each has its own.
    w.held.clear();
    w.key.request(1, probe);
    w.key.request(2, probe);
    w.key.cancel(1);
    EXPECT_EQ(w.last().channel, 1u);
    w.held[1]();
    ASSERT_EQ(w.answers.size(), 1u);
    EXPECT_EQ(w.answers[0].channel, 2u);
    EXPECT_EQ(w.last().status, Ctap::Ok);
    // Nobody is there any more.
    w.held.clear();
    w.key.request(1, probe);
    w.key.reset();
    w.held[0]();
    EXPECT_TRUE(w.answers.empty());
}

TEST(Authenticator, ASecondPasskeyForAnAccountTakesTheFirstOnesPlace)
{
    World w;
    const Registered old = make(w);
    make(w, {.user = {1}, .name = "someone else"});
    w.key.request(1, Create{.name = "ewa@new.example"}.wire());
    EXPECT_EQ(w.questions.back().kind, Kind::Replace);
    w.click();
    w.prove();
    const Registered now = registered(w.last());
    ASSERT_EQ(w.vault.size(), 2u);
    EXPECT_NE(w.vault[0].account.credential, old.credential);
    EXPECT_EQ(w.vault[1].account.credential, now.credential);

    w.saves = false;
    w.key.request(1, Create{.hash = Bytes(32, 9)}.wire());
    w.click();
    w.prove();
    EXPECT_EQ(w.last().status, Ctap::OperationDenied);
    ASSERT_EQ(w.vault.size(), 2u) << "the old one goes only once the new one is kept";
    EXPECT_EQ(w.vault[1].account.credential, now.credential);
}

TEST(Authenticator, APasskeyThatNobodyWaitsForIsNotLeftBehind)
{
    World w;
    w.holdSave = true;
    w.key.request(1, Create{}.wire());
    w.click();
    w.prove();
    ASSERT_TRUE(w.saving);
    w.key.cancel(1);
    EXPECT_EQ(w.last().status, Ctap::Cancelled);
    w.saving(true);
    EXPECT_TRUE(w.vault.empty());
    EXPECT_TRUE(w.answers.empty());
}

// The person has not read which site asks: it hears no more, and no sooner, than when nothing is here.
TEST(Authenticator, AVaultThatStaysClosedSignsNothingAndSaysNothing)
{
    World w;
    const Registered r = make(w);
    w.vaultClosed = true;
    w.vaultOpens = false;
    std::uint8_t n = 0;
    for (const std::string site : {"example.org", "nothing.example"})
        for (const bool listed : {false, true}) {
            w.key.request(1, Sign{.site = site, .allowed = listed ? std::vector<Bytes>{r.credential} : std::vector<Bytes>{}, .hash = Bytes(32, ++n)}.wire());
            EXPECT_TRUE(w.key.busy()) << site;
            w.wait(Authenticator::kPatienceMs - 100);
            EXPECT_TRUE(w.answers.empty()) << site << " hears something";
            EXPECT_EQ(w.lastStatus, CtapHid::Status::WaitingForPerson);
            w.wait(100);
            EXPECT_EQ(w.last().status, Ctap::ActionTimeout) << site;
        }
    EXPECT_EQ(w.unlocks, 2) << "only for the site that has one here";
    EXPECT_EQ(w.questions.size(), 1u);
    EXPECT_EQ(w.keysRead, 0);
    // Opened when it asks, it goes on, and what is open is not asked for again.
    w.vaultOpens = true;
    w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
    w.click();
    w.prove();
    EXPECT_EQ(w.last().status, Ctap::Ok);
    w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
    EXPECT_EQ(w.questions.size(), 3u);
    EXPECT_EQ(w.unlocks, 3);
}

// The Vault's prompt is a question like the window: refused or given up, it counts, and the next one waits.
TEST(Authenticator, TheVaultIsNotAskedToOpenAgainAndAgain)
{
    for (const bool creates : {false, true})
        for (const bool givesUp : {false, true}) {
            World w;
            const Registered r = make(w);
            w.vaultClosed = true;
            w.vaultOpens = false;
            w.holdUnlock = givesUp;
            const auto ask = [&](std::uint8_t n) {
                w.key.request(1, creates ? Create{.user = {n}, .excluded = {r.credential}, .hash = Bytes(32, n)}.wire() : Sign{.hash = Bytes(32, n)}.wire());
            };
            std::uint8_t n = 0;
            for (int i = 0; i < 30; ++i) {
                ask(++n);
                w.key.cancel(1);
                // The prompt outlives the request that wanted it; the person closes it then.
                for (const auto &prompt : std::exchange(w.prompts, {}))
                    prompt(false);
            }
            EXPECT_EQ(w.unlocks, Authenticator::kFreeFailures) << creates << givesUp;
            EXPECT_EQ(w.questions.size(), 1u);
            // The pace is the windows' own.
            ask(++n);
            w.wait(Authenticator::kFirstDelayMs - 100);
            EXPECT_EQ(w.unlocks, Authenticator::kFreeFailures) << creates << givesUp;
            w.wait(100);
            EXPECT_EQ(w.unlocks, Authenticator::kFreeFailures + 1) << creates << givesUp;
        }
}

TEST(Authenticator, TheVaultIsNotAskedToOpenBehindTheLock)
{
    World w;
    make(w);
    w.vaultClosed = true;
    w.vaultOpens = false;
    std::uint8_t n = 0;
    for (int i = 0; i < Authenticator::kFreeFailures; ++i) {
        w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
        w.key.cancel(1);
    }
    w.answers.clear();
    w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
    w.open = false;
    w.wait(Authenticator::kFirstDelayMs);
    EXPECT_EQ(w.unlocks, Authenticator::kFreeFailures);
    EXPECT_TRUE(w.answers.empty());
    EXPECT_TRUE(w.key.busy());
}

// A passkey that is being kept may have the prompt too.
TEST(Authenticator, ASavingVaultIsNotAskedToOpen)
{
    World w;
    make(w);
    w.holdSave = true;
    w.key.request(1, Create{.user = {5}}.wire());
    w.click();
    w.prove();
    w.key.cancel(1);
    w.answers.clear();
    w.vaultClosed = true;
    w.key.request(1, Sign{}.wire());
    w.wait(1000);
    EXPECT_EQ(w.unlocks, 0);
    w.saving(false);
    w.wait(100);
    EXPECT_EQ(w.unlocks, 1);
    w.click();
    w.prove();
    EXPECT_EQ(w.last().status, Ctap::Ok);
    EXPECT_EQ(w.vault.size(), 1u);
}

TEST(Authenticator, OnePromptOfTheVaultAtATime)
{
    World w;
    make(w);
    w.vaultClosed = true;
    w.holdUnlock = true;
    std::uint8_t n = 0;
    for (int i = 0; i < 30; ++i) {
        w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
        w.now += Authenticator::kForgetFailuresMs; // the pace has nothing to do with it
        w.key.cancel(1);
        w.answers.clear();
    }
    EXPECT_EQ(w.unlocks, 1);
    w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
    w.wait(1000);
    EXPECT_EQ(w.unlocks, 1) << "it is still there, for a request that is over";
    // The Vault's service went, and its prompt with it; an answer of it says nothing of the next one.
    w.key.vaultGone();
    w.wait(100);
    ASSERT_EQ(w.prompts.size(), 2u);
    std::exchange(w.prompts, {w.prompts[1]})[0](false);
    w.key.cancel(1);
    w.answers.clear();
    w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
    w.wait(1000);
    EXPECT_EQ(w.unlocks, 2);
    // Opened after all: the one that waits needs no prompt of its own, and the late answer is nobody's.
    ASSERT_EQ(w.prompts.size(), 1u);
    w.holdUnlock = false;
    std::exchange(w.prompts, {})[0](true);
    EXPECT_TRUE(w.answers.empty());
    EXPECT_EQ(w.questions.size(), 1u);
    w.wait(100);
    EXPECT_EQ(w.questions.size(), 2u);
    EXPECT_EQ(w.unlocks, 2);
    w.click();
    w.prove();
    EXPECT_EQ(w.last().status, Ctap::Ok);
}

TEST(Authenticator, OneRequestAtATime)
{
    World w;
    make(w);
    w.key.request(1, Sign{}.wire());
    w.key.request(2, Create{}.wire());
    w.key.request(3, Sign{.hash = Bytes(32, 1)}.wire());
    EXPECT_EQ(w.busy, (std::vector<std::uint32_t>{2, 3}));
    w.key.cancel(2);
    EXPECT_TRUE(w.key.busy()) << "another program's cancel";
    w.key.request(2, {0x04});
    EXPECT_EQ(w.last().status, Ctap::Ok) << "what it is can always be asked";
    w.click();
    w.prove();
    EXPECT_EQ(w.last().channel, 1u);
}

// Firefox sends a refused request again at once, for ever.
TEST(Authenticator, ARefusedRequestSentAgainGetsNoSecondWindow)
{
    World w;
    make(w);
    w.key.request(1, Sign{}.wire());
    w.click(std::nullopt);
    EXPECT_EQ(w.last().status, Ctap::OperationDenied);
    w.key.request(1, Sign{}.wire());
    EXPECT_EQ(w.last().status, Ctap::ActionTimeout);
    EXPECT_EQ(w.questions.size(), 2u);
    w.key.request(1, Sign{.hash = Bytes(32, 1)}.wire());
    EXPECT_EQ(w.questions.size(), 3u) << "the person tries again: another challenge";
    w.click();
    w.prove();
    EXPECT_EQ(w.last().status, Ctap::Ok);
    w.now += Authenticator::kRefusalMs;
    w.key.request(1, Sign{}.wire());
    EXPECT_EQ(w.questions.size(), 4u);
}

TEST(Authenticator, AProgramThatAsksAgainAndAgainWaitsLongerAndLonger)
{
    World w;
    make(w);
    w.questions.clear();
    std::uint8_t n = 0;
    const auto refuseOnce = [&] {
        w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
        const std::uint64_t from = w.now;
        const std::size_t before = w.questions.size();
        while (!w.window && w.now - from < Authenticator::kPatienceMs)
            w.wait(100);
        const std::uint64_t waited = w.now - from;
        EXPECT_LE(w.questions.size(), before + 1);
        EXPECT_TRUE(w.answers.empty());
        // Every second one by a cancel: opening and closing the window is no way around it.
        if (n % 2)
            w.click(std::nullopt);
        else
            w.key.cancel(1);
        w.window = nullptr;
        w.answers.clear();
        return waited;
    };
    for (int i = 0; i < Authenticator::kFreeFailures; ++i)
        EXPECT_EQ(refuseOnce(), 0u);
    EXPECT_EQ(refuseOnce(), Authenticator::kFirstDelayMs);
    EXPECT_EQ(refuseOnce(), 2 * Authenticator::kFirstDelayMs);
    EXPECT_EQ(refuseOnce(), 4 * Authenticator::kFirstDelayMs);
    EXPECT_EQ(refuseOnce(), 8 * Authenticator::kFirstDelayMs);
    EXPECT_EQ(refuseOnce(), Authenticator::kLongestDelayMs);
    EXPECT_EQ(refuseOnce(), Authenticator::kLongestDelayMs);
    w.key.request(1, Sign{.hash = Bytes(32, 0xf0)}.wire());
    w.wait(Authenticator::kLongestDelayMs);
    w.click();
    w.prove();
    EXPECT_EQ(w.last().status, Ctap::Ok);
    EXPECT_EQ(refuseOnce(), 0u) << "a real sign-in clears it";
}

TEST(Authenticator, AWindowThatHadToWaitNeedsAnOpenSessionToo)
{
    World w;
    make(w);
    std::uint8_t n = 0;
    const auto refuseAll = [&] {
        for (int i = 0; i < Authenticator::kFreeFailures; ++i) {
            w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
            w.click(std::nullopt);
        }
        w.answers.clear();
        w.questions.clear();
    };
    refuseAll();
    w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
    ASSERT_TRUE(w.questions.empty()) << "it waits";
    w.open = false;
    w.wait(Authenticator::kFirstDelayMs);
    EXPECT_TRUE(w.questions.empty()) << "locked meanwhile: no window";
    EXPECT_TRUE(w.answers.empty()) << "and no word: a site that has nothing here gets none either";
    w.wait(1000);
    EXPECT_TRUE(w.answers.empty());
    EXPECT_EQ(w.lastStatus, CtapHid::Status::WaitingForPerson);
    w.open = true;
    w.wait(1000);
    EXPECT_TRUE(w.questions.empty()) << "it stays so";
    w.key.cancel(1);
    EXPECT_EQ(w.last().status, Ctap::Cancelled);
    w.now += Authenticator::kForgetFailuresMs;
    refuseAll();
    w.key.request(1, Sign{.hash = Bytes(32, ++n)}.wire());
    w.open = false;
    w.wait(Authenticator::kFirstDelayMs / 2);
    w.open = true;
    w.wait(Authenticator::kFirstDelayMs / 2);
    EXPECT_EQ(w.questions.size(), 1u) << "open again when its turn comes";
}

// Firefox, several keys: "which one?". The word of Firefox's empty PIN proof.
static Bytes blink(bool pin)
{
    cbor::Writer w;
    w.map(pin ? 5 : 4).number(1).bytes(kHash).number(2).map(1).text("id").text("make.me.blink");
    w.number(3).map(1).text("id").bytes(Bytes{0}).number(4).array(1).map(2).text("alg").number(-7).text("type").text("public-key");
    if (pin)
        w.number(8).bytes({});
    Bytes m{0x01};
    m.insert(m.end(), w.data().begin(), w.data().end());
    return m;
}

// It remembers "nothing here" for as many channels as there can be, and no more.
TEST(Authenticator, RemembersABoundedNumberOfChannels)
{
    World w;
    const std::uint32_t last = std::uint32_t(CtapHid::kMaxChannels) + 1;
    const Bytes probe = Sign{.allowed = {Bytes(32, 5)}, .up = false}.wire();
    for (std::uint32_t channel = 1; channel <= last; ++channel)
        w.key.request(channel, probe);
    EXPECT_EQ(w.answers.size(), last);
    for (const std::uint32_t known : {last, 2u}) {
        w.key.request(known, blink(true));
        EXPECT_TRUE(w.questions.empty()) << "nothing was here for channel " << known;
        w.key.cancel(known);
    }
    w.key.request(1, blink(true));
    EXPECT_EQ(w.questions.size(), 1u) << "the oldest one is forgotten";
}

TEST(Authenticator, KnowsTheRequestsThatOnlyWantATouch)
{
    World w;
    w.key.request(1, {0x04});
    w.key.request(1, blink(true));
    ASSERT_EQ(w.questions.size(), 1u);
    EXPECT_EQ(w.questions[0].kind, Kind::Choose);
    EXPECT_TRUE(w.questions[0].site.empty());
    w.answers.clear();
    w.click();
    EXPECT_EQ(w.last().status, Ctap::PinNotSet);
    EXPECT_EQ(w.proofs, 0);
    w.key.request(1, {0x0b});
    EXPECT_EQ(w.questions.size(), 2u);
    w.click();
    EXPECT_EQ(w.last().status, Ctap::Ok);

    // Firefox again, once it found nothing for the site here: it waits, and there is nothing to say yes to.
    w.key.request(1, Sign{.allowed = {Bytes(32, 5)}, .up = false}.wire());
    EXPECT_EQ(w.last().status, Ctap::NoCredentials);
    w.key.request(1, blink(true));
    EXPECT_TRUE(w.key.busy());
    w.wait(1000);
    EXPECT_EQ(w.questions.size(), 2u);
    w.key.cancel(1);
    w.last();
    // Chromium's word for the same thing.
    w.key.request(1, blink(false));
    EXPECT_TRUE(w.key.busy());
    EXPECT_EQ(w.questions.size(), 2u);
    w.key.cancel(1);
    EXPECT_TRUE(w.vault.empty());
}

TEST(Authenticator, RefusesWhatItCannotRead)
{
    World w;
    const auto status = [&](const Bytes &m) {
        w.key.request(1, m);
        EXPECT_FALSE(w.key.busy());
        return w.last().status;
    };
    EXPECT_EQ(status({}), Ctap::InvalidCommand);
    for (const std::uint8_t command : {0x00, 0x03, 0x05, 0x06, 0x07, 0x09, 0x0a, 0x0c, 0x0d, 0x41, 0xff})
        EXPECT_EQ(status({command}), Ctap::InvalidCommand) << int(command);
    for (const std::uint8_t command : {0x01, 0x02}) {
        EXPECT_EQ(status({command}), Ctap::InvalidCbor);
        EXPECT_EQ(status({command, 0x80}), Ctap::InvalidCbor) << "a list";
        EXPECT_EQ(status({command, 0xa0}), Ctap::MissingParameter);
        EXPECT_EQ(status({command, 0xa0, 0x00}), Ctap::InvalidCbor) << "something after it";
        EXPECT_EQ(status({command, 0xa1, 0x01, 0x01}), Ctap::UnexpectedType);
    }
    EXPECT_EQ(status(Create{.algorithm = -257}.wire()), Ctap::UnsupportedAlgorithm);
    EXPECT_EQ(status(Create{.user = {}}.wire()), Ctap::InvalidParameter);
    EXPECT_EQ(status(Create{.user = Bytes(65, 1)}.wire()), Ctap::InvalidParameter);
    EXPECT_EQ(status(Create{.hash = Bytes(31, 1)}.wire()), Ctap::InvalidParameter);
    EXPECT_EQ(status(Sign{.hash = Bytes(33, 1)}.wire()), Ctap::InvalidParameter);
    for (const char *site : {"", ".", "a..b", ".org", "org.", "Example.org", "exa mple.org", "example.org/", "ex\u0430mple.org", "-a.org", "a-.org", "https://a.org", "a.org:443", "a_b.org",
                             "ssh:"}) {
        EXPECT_EQ(status(Create{.site = site}.wire()), Ctap::InvalidParameter) << site;
        EXPECT_EQ(status(Sign{.site = site}.wire()), Ctap::InvalidParameter) << site;
    }
    EXPECT_EQ(status(Create{.site = std::string(64, 'a') + ".org"}.wire()), Ctap::InvalidParameter);
    std::string longest = std::string(63, 'a');
    for (int i = 0; i < 3; ++i)
        longest += "." + std::string(63, 'a');
    EXPECT_FALSE(Authenticator::validSite(longest)) << longest.size();
    EXPECT_TRUE(Authenticator::validSite(longest.substr(0, 253)));
    for (const char *site : {"localhost", "a.b", "xn--exmple-4nf.org", "1.example.org"})
        EXPECT_TRUE(Authenticator::validSite(site)) << site;

    // Options: up is ours to say, unknown ones are left aside, a wrong type is refused; a PIN proof has no PIN.
    const auto with = [](std::uint64_t key, auto put) {
        cbor::Writer w;
        w.map(3).number(1).text("example.org").number(2).bytes(kHash).number(std::int64_t(key));
        put(w);
        Bytes m{0x02};
        m.insert(m.end(), w.data().begin(), w.data().end());
        return m;
    };
    EXPECT_EQ(status(with(5, [](cbor::Writer &w) { w.map(1).text("up").number(1); })), Ctap::UnexpectedType);
    EXPECT_EQ(status(with(5, [](cbor::Writer &w) { w.number(1); })), Ctap::UnexpectedType);
    EXPECT_EQ(status(with(3, [](cbor::Writer &w) { w.array(1).number(1); })), Ctap::UnexpectedType);
    EXPECT_EQ(status(with(3, [](cbor::Writer &w) { w.array(1).map(1).text("id").bytes(kHash); })), Ctap::MissingParameter);
    EXPECT_EQ(status(with(6, [](cbor::Writer &w) { w.bytes(kHash); })), Ctap::InvalidParameter);
    w.key.request(1, with(5, [](cbor::Writer &x) { x.map(2).text("nobody").boolean(true).text("knowsthis").boolean(false); }));
    EXPECT_TRUE(w.key.busy()) << "taken as any other request";
    w.key.cancel(1);
    EXPECT_TRUE(w.questions.empty());
}

TEST(Authenticator, KeepsLongNamesWithinBounds)
{
    World w;
    std::string name;
    for (int i = 0; i < 100; ++i)
        name += "é";
    make(w, {.name = name});
    ASSERT_EQ(w.vault.size(), 1u);
    EXPECT_EQ(w.vault[0].account.name.size(), 128u);
    EXPECT_TRUE(cbor::validUtf8(w.vault[0].account.name));
    make(w, {.user = {1}, .name = "a" + name});
    EXPECT_EQ(w.vault[1].account.name.size(), 127u) << "never half a letter";
    EXPECT_TRUE(cbor::validUtf8(w.vault[1].account.name));
}

TEST(Authenticator, KeysAreWhatTheySay)
{
    auto pair = newKeyPair();
    ASSERT_TRUE(pair);
    EXPECT_FALSE(signWith(pair->key, kHash).empty());
    EXPECT_TRUE(signWith(SecretBytes(), kHash).empty());
    EXPECT_TRUE(signWith(SecretBytes(Bytes(40, 1)), kHash).empty());
    Bytes longer = pair->key.get();
    longer.push_back(0);
    EXPECT_TRUE(signWith(SecretBytes(longer), kHash).empty());
    EVP_PKEY *other = EVP_EC_gen("P-384");
    std::uint8_t *der = nullptr;
    PKCS8_PRIV_KEY_INFO *info = EVP_PKEY2PKCS8(other);
    const int size = i2d_PKCS8_PRIV_KEY_INFO(info, &der);
    ASSERT_GT(size, 0);
    EXPECT_TRUE(signWith(SecretBytes(Bytes(der, der + size)), kHash).empty()) << "another curve";
    OPENSSL_free(der);
    PKCS8_PRIV_KEY_INFO_free(info);
    EVP_PKEY_free(other);
}

// Broken requests, mixed with yes, no, cancels and time: it always comes back to rest, and no key is read without a proof.
TEST(Authenticator, HostileRequests)
{
    std::mt19937 random(6);
    World w;
    const Registered r = make(w);
    const std::vector<Bytes> good{Create{.excluded = {r.credential}}.wire(), Create{.user = {1}}.wire(), Sign{}.wire(), Sign{.allowed = {r.credential}}.wire(),
                                  Sign{.allowed = {r.credential}, .up = false}.wire()};
    int proved = 1, read = 0;
    for (int round = 0; round < 60000; ++round) {
        Bytes m = good[random() % good.size()];
        for (unsigned change = random() % 4; change > 0; --change)
            m[random() % m.size()] = std::uint8_t(random());
        w.key.request(1 + random() % 3, m);
        if (w.window && random() % 2)
            w.click(random() % 3 ? std::optional<std::size_t>(random() % 3) : std::nullopt);
        if (w.proof) {
            const bool well = random() % 2;
            proved += well;
            w.prove(well);
        }
        read = w.keysRead;
        ASSERT_LE(read, proved);
        if (random() % 5 == 0)
            w.key.cancel(1 + random() % 3);
        if (random() % 50 == 0)
            w.key.reset();
        w.now += random() % 60000;
        w.key.tick();
        w.answers.clear();
        w.questions.clear();
        w.busy.clear();
        if (w.vault.size() > 20)
            w.vault.resize(1);
    }
    EXPECT_GT(read, 0);
}
