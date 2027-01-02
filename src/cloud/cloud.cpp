#include "cloud/cloud.h"

#include "cloud/config_files.h"
#include "cloud/operations.h"
#include "core/links.h"
#include "core/paths.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QPointer>
#include <QTimer>

using namespace std::chrono_literals;
using cloud::Api;
using cloud::ApiError;

namespace {

// A shorter time would only make the spinner flicker
constexpr auto LEAST_SPINNER = 1s;

const QString WENT_WRONG = u"Something Went Wrong"_s;

QString website(QLatin1StringView path = {})
{
    return QLatin1StringView(cloud::WEBSITE_URL) + path;
}

} // namespace

Cloud::Cloud(cloud::Outside outside, QObject *parent)
    : QObject(parent)
    , m_outside(std::move(outside))
    , m_session(std::make_shared<cloud::Session>(m_outside.server))
    , m_backups(new cloud::BackupList(this))
{
}

QString Cloud::iconUrl() const
{
    return QUrl::fromLocalFile(paths::appIcon()).toString();
}

QString Cloud::termsUrl() const
{
    return website("/terms"_L1);
}

QString Cloud::privacyUrl() const
{
    return website("/privacy"_L1);
}

int Cloud::noteMaxLength() const
{
    return cloud::LONGEST_NOTE;
}

QString Cloud::logFile() const
{
    return QDir::toNativeSeparators(cloud::dataPath(u"cloud.log"_s));
}

QString Cloud::alwaysKept() const
{
    return QFileInfo(paths::configFile()).fileName();
}

template<typename Work, typename Done>
void Cloud::run(const std::stop_source &source, Work work, Done done, Failed failed)
{
    m_tasks.start([this, stop = source.get_token(), session = m_session, work = std::move(work), done = std::move(done),
                   failed = std::move(failed)] {
        const bool wasSignedIn = session->credentials().isComplete();
        std::invoke_result_t<Work, Api &> result{};
        std::optional<ApiError> error;
        try {
            Api api(*session, stop);
            result = work(api);
        } catch (const background::Cancelled &) {
            return;
        } catch (const ApiError &problem) {
            error = problem;
        } catch (...) {
            error = ApiError{{background::caught(u"An unexpected error, which is in the log"_s)}, u"failed"_s};
        }
        // The destructor of the window waits for its tasks, so this is still valid here. It may already be deleted when
        // the posted function runs.
        background::post([this, window = QPointer(this), stop, session, wasSignedIn, result, error, done, failed] {
            if (!window || stop.stop_requested())
                return;
            if (!error) {
                done(result);
            } else if (wasSignedIn && error->isSignedOut() && !session->credentials().isComplete()) {
                // The session has ended on the server, because it expired or the user signed out on the website
                stopWork();
                settle([this] { showConnect(); });
            } else {
                failed(*error);
            }
        });
    });
}

template<typename Work, typename Done>
void Cloud::operate(Work work, Done done)
{
    if (m_busy) {
        emit messageRequested(WENT_WRONG, u"Something else is still running. Wait for it to finish and try again."_s);
        return;
    }
    setBusy(true);
    const cloud::Status status = [this, window = QPointer(this), stop = m_stop.get_token()](const QString &text) {
        background::post([this, window, stop, text] {
            if (window && !stop.stop_requested())
                setBusy(true, text);
        });
    };
    run(
        m_stop, [work = std::move(work), status](Api &api) { return work(api, status); },
        [this, done = std::move(done)](const auto &result) {
            setBusy(false);
            done(result);
        },
        [this](const ApiError &error) {
            setBusy(false);
            show(WENT_WRONG)(error);
        });
}

Cloud::Failed Cloud::show(const QString &title)
{
    return [this, title](const ApiError &error) { emit messageRequested(title, error.text); };
}

void Cloud::stopWork()
{
    m_stop.request_stop();
    m_stop = {};
    setBusy(false);
}

void Cloud::setPage(const QString &page)
{
    if (std::exchange(m_page, page) != page)
        emit pageChanged();
}

void Cloud::setSignIn(const QString &state, const cloud::SignInCode &code)
{
    m_signInState = state;
    m_code = code;
    emit signInChanged();
}

void Cloud::setBusy(bool busy, const QString &text)
{
    m_busy = busy;
    m_busyText = text;
    emit busyChanged();
}

void Cloud::setInfo(const Info &info)
{
    m_info = info;
    emit infoChanged();
}

void Cloud::start()
{
    m_spinner.start();
    if (m_session->load())
        loadAccount(true);
    else
        showConnect();
}

void Cloud::shutdown()
{
    m_signInStop.request_stop();
    stopWork();
}

void Cloud::showConnect()
{
    m_signInStop.request_stop();
    setSignIn(u"idle"_s);
    m_search.clear();
    showList({}, 0, {});
    setPage(u"connect"_s);
}

void Cloud::settle(std::function<void()> action)
{
    const auto shown = m_spinner.isValid() ? m_spinner.durationElapsed() : LEAST_SPINNER;
    m_spinner.invalidate();
    if (shown >= LEAST_SPINNER)
        action();
    else
        QTimer::singleShot(std::chrono::ceil<std::chrono::milliseconds>(LEAST_SPINNER - shown), this,
                           std::move(action));
}

void Cloud::signIn()
{
    // The user may have signed in with yasbc cloud auth in the meantime
    if (m_session->load()) {
        loadAccount(true);
        return;
    }
    m_signInStop = {};
    setSignIn(u"connecting"_s);
    run(
        m_signInStop,
        [this, window = QPointer(this), stop = m_signInStop.get_token()](Api &api) {
            cloud::signIn(api, [&](const cloud::SignInCode &code) {
                background::post([this, window, stop, code] {
                    if (!window || stop.stop_requested())
                        return;
                    setSignIn(u"waiting"_s, code);
                    reopenBrowser();
                });
            });
            return true;
        },
        [this](bool) { loadAccount(true); },
        [this](const ApiError &error) {
            setSignIn(u"idle"_s);
            show(error.code == "expired_token"_L1 ? u"Request Expired"_s : u"Could Not Sign In"_s)(error);
        });
}

void Cloud::cancelSignIn()
{
    showConnect();
}

void Cloud::reopenBrowser()
{
    if (!m_code.url.isEmpty())
        m_outside.open(m_code.url);
}

void Cloud::signOut()
{
    stopWork();
    // Sign out on this PC first, because the server may not answer
    const cloud::Credentials credentials = m_session->credentials();
    m_session->signOut();
    run(
        std::stop_source(),
        [credentials](Api &api) {
            api.signOut(credentials);
            return true;
        },
        [](bool) {}, [](const ApiError &) {});
    showConnect();
}

void Cloud::manageAccount()
{
    m_outside.open(website());
}

void Cloud::openUrl(const QString &url)
{
    m_outside.open(url);
}

void Cloud::loadAccount(bool withBackups)
{
    run(
        m_stop, [](Api &api) { return api.account(); },
        [this, withBackups](const cloud::Account &account) {
            m_account = account;
            emit accountChanged();
            settle([this, withBackups] {
                // The user signed out while the request was running
                if (!m_session->credentials().isComplete())
                    return;
                if (m_page != "settings"_L1)
                    setPage(u"backups"_s);
                if (withBackups)
                    loadBackups(0);
            });
        },
        [this, withBackups](const ApiError &error) {
            // Only the storage usage could not be loaded. The backups are still valid, so stay on this page.
            if (!withBackups)
                return;
            settle([this, error] {
                showConnect();
                show(u"Could Not Connect"_s)(error);
            });
        });
}

void Cloud::loadBackups(int offset)
{
    if (m_account && !m_account->canRead) {
        showList({}, 0, u"Your backups are not available on this plan."_s);
        return;
    }
    run(
        m_stop, [offset, search = m_search](Api &api) { return api.backups(offset, search); },
        [this, offset, search = m_search](const cloud::BackupPage &page) {
            // The search text has changed since this request, so the result is outdated
            if (search != m_search)
                return;
            if (offset > 0) {
                m_loadingMore = false;
                m_total = page.total;
                m_backups->append(page.backups);
            } else {
                showList(page.backups, page.total,
                         search.isEmpty() ? u"No cloud backup snapshots found."_s : u"No backup matches."_s);
            }
        },
        [this, search = m_search](const ApiError &error) {
            if (search != m_search)
                return;
            m_loadingMore = false;
            show(u"Could Not Load Backups"_s)(error);
        });
}

void Cloud::showList(const QList<cloud::Backup> &backups, int total, const QString &emptyMessage)
{
    m_total = qMax(total, int(backups.size()));
    m_emptyMessage = emptyMessage;
    m_loadingMore = false;
    m_backups->show(backups);
    emit listChanged();
}

void Cloud::loadMore()
{
    if (m_loadingMore || m_backups->count() >= m_total)
        return;
    m_loadingMore = true;
    loadBackups(m_backups->count());
}

void Cloud::search(const QString &text)
{
    if (std::exchange(m_search, text.trimmed()) == m_search)
        return;
    // Prevents scrolling from loading the next page of the old search
    m_loadingMore = true;
    loadBackups(0);
}

void Cloud::backup(const QString &note)
{
    if (!m_account)
        return;
    operate([note, most = m_account->mostPerBackup](
                Api &api, const cloud::Status &status) { return cloud::backUp(api, note, most, status); },
            [this](const QString &id) {
                // Only load the new backup, so that the list keeps its scroll position
                run(
                    m_stop, [id](Api &api) { return api.backup(id); },
                    [this](const cloud::Backup &backup) {
                        if (m_backups->find(backup.id) != nullptr)
                            return;
                        ++m_total;
                        m_backups->prepend(backup);
                    },
                    [this](const ApiError &) {
                        emit messageRequested(u"Backup Complete"_s,
                                              u"The backup was saved, but this list could not be updated. Reopen the "
                                              "window to see it."_s);
                    });
                loadAccount(false);
            });
}

void Cloud::restore(const QString &id)
{
    operate([id, bar = m_outside.bar](Api &api,
                                      const cloud::Status &status) { return cloud::restore(api, id, bar, status); },
            [this](const cloud::Restored &restored) {
                if (!restored.barRuns) {
                    emit messageRequested(u"Restore Complete"_s,
                                          u"Your configuration was restored, but YASB did not restart. Start it "
                                          "manually."_s);
                }
            });
}

void Cloud::saveCopy(const QString &id, const QUrl &folder)
{
    const cloud::Backup *backup = m_backups->find(id);
    if (backup == nullptr || !folder.isLocalFile())
        return;
    operate([backup = *backup, folder = folder.toLocalFile()](
                Api &api, const cloud::Status &status) { return cloud::saveCopy(api, backup, folder, status); },
            [this](const QString &saved) { m_outside.open(saved); });
}

void Cloud::rename(const QString &id, const QString &text)
{
    const cloud::Backup *backup = m_backups->find(id);
    if (backup == nullptr)
        return;
    const QString note = (text.trimmed().isEmpty() ? backup->device : text.trimmed()).left(cloud::LONGEST_NOTE);
    run(
        m_stop,
        [id, note](Api &api) {
            api.setNote(id, note);
            return note;
        },
        [this, id](const QString &saved) {
            if (const cloud::Backup *known = m_backups->find(id)) {
                cloud::Backup changed = *known;
                changed.note = saved;
                m_backups->replace(changed);
            }
        },
        show(WENT_WRONG));
}

void Cloud::share(const QString &id)
{
    run(
        m_stop, [id](Api &api) { return api.share(id); },
        [this, id](const QString &url) {
            if (const cloud::Backup *known = m_backups->find(id)) {
                cloud::Backup changed = *known;
                changed.shareUrl = url;
                m_backups->replace(changed);
            }
            if (!url.isEmpty())
                emit shareLinkReady(url);
        },
        show(WENT_WRONG));
}

void Cloud::unshare(const QString &id)
{
    run(
        m_stop,
        [id](Api &api) {
            api.unshare(id);
            return true;
        },
        [this, id](bool) {
            if (const cloud::Backup *known = m_backups->find(id)) {
                cloud::Backup changed = *known;
                changed.shareUrl.clear();
                m_backups->replace(changed);
            }
        },
        show(WENT_WRONG));
}

void Cloud::remove(const QString &id)
{
    if (m_backups->find(id) == nullptr)
        return;
    m_backups->setPending(id, true);
    run(
        m_stop,
        [id](Api &api) {
            api.remove(id);
            return true;
        },
        [this, id](bool) {
            m_backups->remove(id);
            m_total = qMax(0, m_total - 1);
            loadAccount(false);
        },
        [this, id](const ApiError &error) {
            m_backups->setPending(id, false);
            show(WENT_WRONG)(error);
        });
}

void Cloud::copyText(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

void Cloud::openSettings()
{
    setInfo({});
    setPage(u"settings"_s);
}

void Cloud::closeSettings()
{
    setPage(u"backups"_s);
}

bool Cloud::store(const cloud::Settings &settings)
{
    m_settings = settings;
    const bool saved = settings.save();
    // Emitted even if nothing changed, because the switch in the window has already moved
    emit settingsChanged();
    if (!saved) {
        emit messageRequested(u"Could Not Save Settings"_s,
                              u"Your settings could not be saved, so they will be forgotten when YASB Cloud closes."_s);
    }
    return saved;
}

void Cloud::setDebugLogging(bool on)
{
    cloud::Settings settings = m_settings;
    settings.detailedLog = on;
    store(settings);
    cloud::setDetailedLog(on);
}

void Cloud::setAutoBackup(bool on)
{
    if (!canWrite()) {
        emit settingsChanged();
        return;
    }
    cloud::Settings settings = m_settings;
    settings.autoBackup = on;
    // Don't create the task if the setting can't be saved. The task would read "off" from the file and remove itself.
    if (!store(settings) && on) {
        settings.autoBackup = false;
        store(settings);
        return;
    }
    run(
        std::stop_source(),
        [setSchedule = m_outside.setSchedule](Api &) {
            // The user can toggle the switch faster than Windows can apply it. Every call waits for the previous one
            // and then reads the setting again, so the last value wins.
            static std::mutex oneAtATime;
            const std::lock_guard lock(oneAtATime);
            setSchedule(cloud::Settings::load().autoBackup);
            return true;
        },
        [](bool) {},
        [this, on](const ApiError &error) {
            qWarning().noquote() << "Could not change the scheduled task -" << error.text;
            if (!on) {
                emit messageRequested(
                    u"Could Not Remove The Task"_s,
                    u"Automatic backup was turned off, but its scheduled task could not be removed. "_s + error.text);
                return;
            }
            cloud::Settings off = m_settings;
            off.autoBackup = false;
            store(off);
            emit messageRequested(u"Could Not Schedule Backups"_s,
                                  u"Automatic backup could not be scheduled. "_s + error.text);
        });
}

void Cloud::addRule(const QString &text)
{
    const QString rule = text.trimmed();
    cloud::Settings settings = m_settings;
    if (rule.isEmpty() || settings.exclude.contains(rule))
        return;
    if (settings.exclude.size() >= cloud::MOST_RULES) {
        setInfo({u"Too many rules"_s, u"The limit is %1."_s.arg(cloud::MOST_RULES), u"warning"_s});
        return;
    }
    settings.exclude.append(rule);
    store(settings);
}

void Cloud::removeRule(const QString &rule)
{
    cloud::Settings settings = m_settings;
    settings.exclude.removeAll(rule);
    store(settings);
}

void Cloud::previewExcluded()
{
    run(
        std::stop_source(),
        [rules = m_settings.exclude](Api &) {
            const auto all = cloud::configFiles({}), kept = cloud::configFiles(rules);
            if (all.size() == kept.size())
                return u"Your rules do not match anything in the configuration folder."_s;
            return u"%1 of %2 files would be left out, saving %3."_s.arg(all.size() - kept.size())
                .arg(all.size())
                .arg(cloud::sizeText(cloud::sizeOf(all) - cloud::sizeOf(kept)));
        },
        [this](const QString &message) { setInfo({u"Preview"_s, message, u"informational"_s}); },
        show(u"Could Not Read Your Configuration"_s));
}

void Cloud::openDocs()
{
    m_outside.open(links::docs() + u"/cloud#excluded-files"_s);
}

void Cloud::openLogFolder()
{
    m_outside.open(QDir::toNativeSeparators(cloud::dataPath()));
}
