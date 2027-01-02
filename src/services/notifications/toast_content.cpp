#include "services/notifications/toast_content.h"

#include <QTimeZone>
#include <QXmlStreamReader>

namespace {

QDateTime timeFrom(const QString &text)
{
    QDateTime time = QDateTime::fromString(text, Qt::ISODateWithMs);
    if (time.isValid() && time.timeSpec() == Qt::LocalTime)
        time.setTimeZone(QTimeZone::UTC);
    return time;
}

void readText(QXmlStreamReader &xml, ToastContent &toast)
{
    const bool isAttribution = xml.attributes().value("placement"_L1) == "attribution"_L1;
    const QString text = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
    if (!isAttribution && !text.isEmpty())
        toast.texts.append(text);
    else if (isAttribution && toast.attribution.isEmpty())
        toast.attribution = text;
}

void readImage(QXmlStreamReader &xml, ToastContent &toast, bool isOldTemplate)
{
    const QXmlStreamAttributes attributes = xml.attributes();
    const QString source = attributes.value("src"_L1).trimmed().toString();
    const auto placement = attributes.value("placement"_L1);
    // If there are several, use the first one
    const auto keep = [&source](QString &image) {
        const bool isFirst = image.isEmpty();
        if (isFirst)
            image = source;
        return isFirst;
    };
    // The image in templates for Windows 8 is shown in the place of the logo
    if (isOldTemplate || placement == "appLogoOverride"_L1) {
        if (keep(toast.logo))
            toast.logoIsCircle = attributes.value("hint-crop"_L1) == "circle"_L1;
    } else if (placement == "hero"_L1) {
        keep(toast.hero);
    } else if (!attributes.hasAttribute("placement"_L1)) {
        keep(toast.image);
    }
    xml.skipCurrentElement();
}

} // namespace

std::optional<ToastContent> ToastContent::parse(const QString &text)
{
    QXmlStreamReader xml(text);
    ToastContent toast;
    if (!xml.readNextStartElement())
        return std::nullopt;
    const QXmlStreamAttributes attributes = xml.attributes();
    toast.launch = attributes.value("launch"_L1).toString();
    if (attributes.hasAttribute("activationType"_L1))
        toast.activation = attributes.value("activationType"_L1).toString();
    toast.time = timeFrom(attributes.value("displayTimestamp"_L1).toString());
    bool isFirstBinding = true;
    while (xml.readNextStartElement()) {
        if (xml.name() != "visual"_L1) {
            xml.skipCurrentElement();
            continue;
        }
        while (xml.readNextStartElement()) {
            if (xml.name() != "binding"_L1) {
                xml.skipCurrentElement();
                continue;
            }
            const bool isOldTemplate = xml.attributes().value("template"_L1).startsWith("ToastImageAndText"_L1);
            while (xml.readNextStartElement()) {
                if (xml.name() == "text"_L1)
                    readText(xml, toast);
                else if (xml.name() == "image"_L1 && isFirstBinding)
                    readImage(xml, toast, isOldTemplate);
                else
                    xml.skipCurrentElement();
            }
            isFirstBinding = false;
        }
    }
    return xml.hasError() ? std::nullopt : std::optional(toast);
}
