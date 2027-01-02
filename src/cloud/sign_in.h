#pragma once

#include "cloud/api.h"

#include <functional>

namespace cloud {

// The code that the user has to compare with the website, and the address of the website
struct SignInCode
{
    QString text;
    QString url;
};

// Signs in with the browser. Calls show with the code and then waits up to 10 minutes until the user has approved it.
// Throws ApiError with the code expired_token after that time, or background::Cancelled.
void signIn(Api &api, const std::function<void(const SignInCode &)> &show);

} // namespace cloud
