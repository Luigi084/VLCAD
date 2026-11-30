#pragma once
#include <functional>
#include <QMap>
#include <QString>
#include <QStringList>

namespace cao::core {

struct CommandResult {
    bool ok = false;
    QString message;
};

// Registre central des commandes : base de la barre de commandes, de la recherche
// de commandes et des raccourcis personnalisables.
class CommandRegistry {
public:
    using Handler = std::function<CommandResult(const QStringList& args)>;

    void add(const QString& name, const QString& help, Handler handler);
    CommandResult execute(const QString& line) const;
    QStringList names() const;
    QString help(const QString& name) const;

private:
    struct Entry { QString help; Handler handler; };
    QMap<QString, Entry> m_commands;
};

} // namespace cao::core
