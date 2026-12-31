#include "services/updates/skipped_versions.h"

#include "core/json_file.h"
#include "core/paths.h"

namespace {

QString file()
{
    return paths::appData(u"services/updates/skipped.json"_s);
}

} // namespace

SkippedVersions &SkippedVersions::instance()
{
    static SkippedVersions versions;
    return versions;
}

SkippedVersions::SkippedVersions()
{
    load();
}

void SkippedVersions::load()
{
    m_versions.clear();
    const QJsonObject sources = readJson(file());
    for (auto source = sources.begin(); source != sources.end(); ++source) {
        const QJsonObject packages = source->toObject();
        for (auto package = packages.begin(); package != packages.end(); ++package) {
            if (package->isObject())
                m_versions[{source.key(), package.key()}] = {(*package)[u"name"_s].toString(package.key()),
                                                             (*package)[u"version"_s].toString()};
        }
    }
}

bool SkippedVersions::contains(const QString &source, const updates::Update &update) const
{
    const auto found = m_versions.find({source, update.id});
    return found != m_versions.end() && found->version == update.availableVersion;
}

void SkippedVersions::add(const QString &source, const updates::Update &update)
{
    m_versions[{source, update.id}] = {update.name, update.availableVersion};
    save();
}

void SkippedVersions::remove(const QString &source, const QString &id)
{
    if (m_versions.remove({source, id}) > 0)
        save();
}

void SkippedVersions::save()
{
    QJsonObject sources;
    for (auto entry = m_versions.cbegin(); entry != m_versions.cend(); ++entry) {
        QJsonObject packages = sources[entry.key().first].toObject();
        packages[entry.key().second] = QJsonObject{{u"name"_s, entry->name}, {u"version"_s, entry->version}};
        sources[entry.key().first] = packages;
    }
    writeJson(file(), sources);
    emit changed();
}
