#pragma once

#include <QString>

#include <optional>

// Decodes text written by other programs
class TextDecoder
{
public:
    // Creates a decoder for an encoding such as utf-8, cp1252 or shift_jis. Without a name, it tries UTF-8 first and
    // then the OEM code page, which most Windows console programs use. Returns nothing if the name is unknown.
    static std::optional<TextDecoder> forName(const QString &name);

    QString decode(QByteArrayView data) const;

private:
    explicit TextDecoder(unsigned codePage)
        : m_codePage(codePage)
    {
    }

    unsigned m_codePage;
};
