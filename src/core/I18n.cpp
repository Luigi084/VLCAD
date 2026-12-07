#include "I18n.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSettings>

#include <memory>

namespace {
QString g_current = QStringLiteral("fr");
const char* kContext = "vlcad";
} // namespace

QString vt(const char* fr) { return QCoreApplication::translate(kContext, fr); }

namespace cao::i18n {

QStringList supportedLanguages() {
    return {QStringLiteral("fr"), QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("it")};
}

QString nativeName(const QString& code) {
    if (code == QLatin1String("fr")) return QStringLiteral("Français");
    if (code == QLatin1String("en")) return QStringLiteral("English");
    if (code == QLatin1String("de")) return QStringLiteral("Deutsch");
    if (code == QLatin1String("es")) return QStringLiteral("Español");
    if (code == QLatin1String("it")) return QStringLiteral("Italiano");
    return code;
}

QString systemLanguage() {
    // Première langue préférée du système qui est proposée (ex. « de-CH », « fr-BE »).
    for (const QString& ui : QLocale::system().uiLanguages()) {
        const QString code = ui.left(2).toLower();
        if (supportedLanguages().contains(code)) return code;
    }
    return QStringLiteral("en");
}

QString chosenLanguage() {
    const QString code = QSettings().value(QStringLiteral("ui/language")).toString().trimmed().toLower();
    return supportedLanguages().contains(code) ? code : systemLanguage();
}

void setChosenLanguage(const QString& code) { QSettings().setValue(QStringLiteral("ui/language"), code); }

QString currentLanguage() { return g_current; }

QHash<QString, QString> parseCatalog(const QByteArray& json, QString* error) {
    QHash<QString, QString> map;
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = pe.error != QJsonParseError::NoError ? pe.errorString() : QStringLiteral("objet JSON attendu");
        return map;
    }
    const QJsonObject o = doc.object();
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (it.key().startsWith(QLatin1Char('@')) || !it.value().isString()) continue;
        const QString t = it.value().toString();
        if (!t.isEmpty()) map.insert(it.key(), t);
    }
    return map;
}

QString CatalogTranslator::translate(const char* context, const char* source, const char*, int) const {
    // Seuls les textes de VLCAD (contexte « vlcad ») ; ceux de Qt passent par leur propre traducteur.
    if (!context || qstrcmp(context, kContext) != 0 || !source) return {};
    return m_map.value(QString::fromUtf8(source));
}

bool install(const QString& code) {
    g_current = QStringLiteral("fr");
    if (code == QLatin1String("fr") || !supportedLanguages().contains(code)) return code == QLatin1String("fr");
    QFile f(QStringLiteral(":/i18n/%1.json").arg(code));
    if (!f.open(QIODevice::ReadOnly)) return false;
    QHash<QString, QString> map = parseCatalog(f.readAll());
    if (map.isEmpty()) return false;
    static std::unique_ptr<CatalogTranslator> tr;
    if (tr) QCoreApplication::removeTranslator(tr.get());
    tr = std::make_unique<CatalogTranslator>(std::move(map));
    QCoreApplication::installTranslator(tr.get());
    g_current = code;
    return true;
}

} // namespace cao::i18n
