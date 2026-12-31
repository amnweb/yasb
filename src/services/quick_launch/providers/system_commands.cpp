#include "core/background.h"
#include "services/power_menu/power_session.h"
#include "services/quick_launch/providers/providers.h"

namespace {

struct Command
{
    QString action;
    QString title;
    QString description;
    QString icon;
    QStringList words;
};

const QList<Command> &commands()
{
    static const QList<Command> all{
        {u"shutdown"_s,
         u"Shutdown"_s,
         u"Shut down the computer"_s,
         u"shutdown"_s,
         {u"shutdown"_s, u"shut down"_s, u"power off"_s, u"turn off"_s}},
        {u"restart"_s, u"Restart"_s, u"Restart the computer"_s, u"restart"_s, {u"restart"_s, u"reboot"_s}},
        {u"sleep"_s, u"Sleep"_s, u"Put the computer to sleep"_s, u"sleep"_s, {u"sleep"_s, u"stand by"_s, u"standby"_s}},
        {u"hibernate"_s, u"Hibernate"_s, u"Hibernate the computer"_s, u"hibernate"_s, {u"hibernate"_s}},
        {u"lock"_s, u"Lock"_s, u"Lock the workstation"_s, u"lock"_s, {u"lock"_s, u"lock screen"_s}},
        {u"signout"_s,
         u"Sign out"_s,
         u"Sign out of the current session"_s,
         u"sign-out"_s,
         {u"sign out"_s, u"signout"_s, u"log out"_s, u"logout"_s, u"log off"_s, u"logoff"_s}},
        {u"force_shutdown"_s,
         u"Force Shutdown"_s,
         u"Force shutdown (skip app close prompts)"_s,
         u"shutdown"_s,
         {u"force shutdown"_s, u"force shut down"_s}},
        {u"force_restart"_s,
         u"Force Restart"_s,
         u"Force restart (skip app close prompts)"_s,
         u"restart"_s,
         {u"force restart"_s, u"force reboot"_s}},
    };
    return all;
}

// Returns 3 for a complete word, 2 for its start and 1 for any other part
int scoreOf(const Command &command, const QString &text)
{
    int score = 0;
    for (const QString &word : command.words) {
        const bool contains = word.contains(text, Qt::CaseInsensitive);
        const bool starts = word.startsWith(text, Qt::CaseInsensitive);
        score = std::max(score, int(contains) + int(starts) + int(starts && word.size() == text.size()));
    }
    return score;
}

class SystemCommands : public Provider
{
public:
    using Provider::Provider;

    // Ignore very short texts, because pressing Enter would run the command
    bool accepts(const QString &text) const override { return text.size() >= 3; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        QList<std::pair<int, SearchResult>> found;
        for (const Command &command : commands()) {
            if (const int score = scoreOf(command, text); score > 0 || text.isEmpty())
                found.append({score,
                              {.title = command.title,
                               .description = command.description,
                               .icon = quickLaunchIcon(command.icon),
                               .data = {{u"action"_s, command.action}}}});
        }
        std::ranges::stable_sort(found, std::greater(), &std::pair<int, SearchResult>::first);
        QList<SearchResult> results;
        for (const auto &[score, result] : std::as_const(found))
            results.append(result);
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        background::post([action = result.data[u"action"_s].toString()] { PowerSession().run(action); });
        return Close;
    }
};

} // namespace

Provider *makeSystemCommands(const ProviderSettings &settings)
{
    return new SystemCommands(settings);
}
