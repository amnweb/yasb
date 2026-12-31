#include "config/problems.h"

#include <memory>
#include <vector>

namespace {

struct Node
{
    QString name;
    QStringList messages;
    std::vector<std::unique_ptr<Node>> children;

    Node &child(const QString &key)
    {
        for (const auto &node : children) {
            if (node->name == key)
                return *node;
        }
        return *children.emplace_back(std::make_unique<Node>(Node{.name = key}));
    }

    void write(QString &yaml, int depth) const
    {
        const QString indent(depth * 2, u' ');
        for (const QString &message : messages)
            yaml += indent + u"- "_s + message + u'\n';
        for (const auto &node : children) {
            yaml += indent + node->name + u":\n"_s;
            node->write(yaml, depth + 1);
        }
    }
};

} // namespace

void Problems::add(const QStringList &path, const QString &message)
{
    m_problems.append({path, message});
}

QString Problems::toYaml() const
{
    Node root;
    for (const Problem &problem : m_problems) {
        Node *node = &root;
        for (const QString &part : problem.path)
            node = &node->child(part);
        node->messages.append(problem.message);
    }
    QString yaml;
    root.write(yaml, 0);
    return yaml;
}
