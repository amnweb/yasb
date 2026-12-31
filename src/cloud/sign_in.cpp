#include "cloud/sign_in.h"

#include "cloud/operations.h"

#include <QDeadlineTimer>

#include <condition_variable>

using namespace std::chrono_literals;

namespace {

const cloud::ApiError INCOMPLETE{{u"Sign-in did not complete. Please try again."_s}, u"incomplete"_s};
const cloud::ApiError EXPIRED{{u"This sign-in request expired. Start again when you are ready."_s}, u"expired_token"_s};

void wait(std::chrono::milliseconds time, const std::stop_token &stop)
{
    std::mutex mutex;
    std::condition_variable_any never;
    std::unique_lock lock(mutex);
    never.wait_for(lock, stop, time, [] { return false; });
    if (stop.stop_requested())
        throw background::Cancelled{};
}

} // namespace

void cloud::signIn(Api &api, const std::function<void(const SignInCode &)> &show)
{
    const QJsonObject request = api.requestSignIn(deviceName());
    const QString device = request[u"device_code"_s].toString();
    const QString url = request[u"verification_uri_complete"_s].toString(request[u"verification_uri"_s].toString());
    // Only open pages of YASB Cloud, because Windows would open any target, including programs
    if (device.isEmpty() || !url.startsWith(QLatin1StringView(settings::CLOUD_URL) + u'/'))
        throw INCOMPLETE;
    show({request[u"user_code"_s].toString(), url});

    // How long the code is valid on the server
    const QDeadlineTimer deadline(10min);
    while (!deadline.hasExpired()) {
        wait(api.session().server().pollInterval, api.stop());
        try {
            if (!api.session().signIn(api.pollSignIn(device)))
                throw INCOMPLETE;
            return;
        } catch (const ApiError &error) {
            if (error.code == EXPIRED.code)
                throw EXPIRED;
            if (error.code == "access_denied"_L1)
                throw ApiError{{u"The request was denied in the browser."_s}, error.code, error.status};
            if (error.code != "authorization_pending"_L1 && error.code != "slow_down"_L1)
                throw;
        }
    }
    throw EXPIRED;
}
