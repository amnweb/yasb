#include "addons/addon.h"

QString addons::nameOf(Type type)
{
    switch (type) {
    case Type::Widget:
        return u"widget"_s;
    case Type::Theme:
        return u"theme"_s;
    case Type::Layout:
        return u"layout"_s;
    case Type::Config:
        return u"config"_s;
    }
    return {};
}

std::optional<addons::Type> addons::typeNamed(const QString &name)
{
    for (const Type type : {Type::Widget, Type::Theme, Type::Layout, Type::Config}) {
        if (name == nameOf(type))
            return type;
    }
    return std::nullopt;
}
