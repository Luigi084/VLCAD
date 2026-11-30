#include "CommandRegistry.h"

namespace cao::core {

void CommandRegistry::add(const QString& name, const QString& help, Handler handler) {
    m_commands.insert(name.toLower(), Entry{help, std::move(handler)});
}

CommandResult CommandRegistry::execute(const QString& line) const {
    const QStringList parts = line.trimmed().split(' ', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return {false, QStringLiteral("Commande vide.")};
    const auto it = m_commands.constFind(parts.first().toLower());
    if (it == m_commands.cend())
        return {false, QStringLiteral("Commande inconnue : %1").arg(parts.first())};
    return it->handler(parts.mid(1));
}

QStringList CommandRegistry::names() const { return m_commands.keys(); }

QString CommandRegistry::help(const QString& name) const {
    const auto it = m_commands.constFind(name.toLower());
    return it == m_commands.cend() ? QString() : it->help;
}

} // namespace cao::core
