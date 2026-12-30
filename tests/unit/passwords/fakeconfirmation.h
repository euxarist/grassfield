// A pretend question for the tests of Grassfield Passwords: it waits until the test answers.
#pragma once

#include "confirmation.h"

#include <functional>
#include <gtest/gtest.h>
#include <utility>

namespace passwords {

class FakeConfirmation : public Confirmation
{
public:
    std::function<void(Answer)> waiting;
    int asked = 0;
    What what = What::Passwords; // of the last question

    void ask(What about, std::function<void(Answer)> done) override
    {
        EXPECT_FALSE(waiting) << "two questions at a time";
        ++asked;
        what = about;
        waiting = std::move(done);
    }
    void answer(Answer answer) { std::exchange(waiting, nullptr)(answer); }
};

} // namespace passwords
