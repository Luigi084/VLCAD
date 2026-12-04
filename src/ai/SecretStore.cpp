#include "SecretStore.h"

#include <QtGlobal>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincred.h>
#include <string>
#elif defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#else
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#endif

namespace cao::ai {

#if defined(Q_OS_WIN)

namespace {
std::wstring target(const QString& key) { return (QStringLiteral("VLCAD/") + key).toStdWString(); }
} // namespace

bool storeSecret(const QString& key, const QString& value, QString* error) {
    if (value.isEmpty()) {
        deleteSecret(key);
        return true;
    }
    std::wstring t = target(key);
    std::wstring user = L"VLCAD";
    QByteArray blob = value.toUtf8();
    CREDENTIALW c = {};
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = t.data();
    c.UserName = user.data();
    c.CredentialBlobSize = DWORD(blob.size());
    c.CredentialBlob = reinterpret_cast<LPBYTE>(blob.data());
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;
    if (!CredWriteW(&c, 0)) {
        if (error) *error = QStringLiteral("Gestionnaire d'identification : erreur %1").arg(GetLastError());
        return false;
    }
    return true;
}

QString loadSecret(const QString& key) {
    PCREDENTIALW c = nullptr;
    if (!CredReadW(target(key).c_str(), CRED_TYPE_GENERIC, 0, &c) || !c) return {};
    const QString v = QString::fromUtf8(reinterpret_cast<const char*>(c->CredentialBlob), int(c->CredentialBlobSize));
    CredFree(c);
    return v;
}

void deleteSecret(const QString& key) { CredDeleteW(target(key).c_str(), CRED_TYPE_GENERIC, 0); }

QString secretBackendName() { return QStringLiteral("Gestionnaire d'identification Windows"); }

#elif defined(Q_OS_MACOS)

namespace {
// Requête de base : mot de passe générique, service « VLCAD », compte = clé.
CFMutableDictionaryRef query(const QString& key) {
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef service = QStringLiteral("VLCAD").toCFString();
    CFStringRef account = key.toCFString();
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, service);
    CFDictionarySetValue(q, kSecAttrAccount, account);
    CFRelease(service);
    CFRelease(account);
    return q;
}
} // namespace

bool storeSecret(const QString& key, const QString& value, QString* error) {
    deleteSecret(key);
    if (value.isEmpty()) return true;
    CFMutableDictionaryRef q = query(key);
    const QByteArray blob = value.toUtf8();
    CFDataRef data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(blob.constData()), CFIndex(blob.size()));
    CFDictionarySetValue(q, kSecValueData, data);
    const OSStatus s = SecItemAdd(q, nullptr);
    CFRelease(data);
    CFRelease(q);
    if (s != errSecSuccess) {
        if (error) *error = QStringLiteral("Trousseau : erreur %1").arg(int(s));
        return false;
    }
    return true;
}

QString loadSecret(const QString& key) {
    CFMutableDictionaryRef q = query(key);
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef result = nullptr;
    const OSStatus s = SecItemCopyMatching(q, &result);
    CFRelease(q);
    if (s != errSecSuccess || !result) return {};
    QString v;
    if (CFGetTypeID(result) == CFDataGetTypeID()) {
        CFDataRef d = static_cast<CFDataRef>(result);
        v = QString::fromUtf8(reinterpret_cast<const char*>(CFDataGetBytePtr(d)), int(CFDataGetLength(d)));
    }
    CFRelease(result);
    return v;
}

void deleteSecret(const QString& key) {
    CFMutableDictionaryRef q = query(key);
    SecItemDelete(q);
    CFRelease(q);
}

QString secretBackendName() { return QStringLiteral("Trousseau macOS"); }

#else

namespace {
QString secretsPath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/secrets.ini");
}
void protect(const QString& path) {
    if (QFile::exists(path)) QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}
} // namespace

bool storeSecret(const QString& key, const QString& value, QString* error) {
    const QString path = secretsPath();
    {
        // Fichier créé vide avec les bons droits avant d'y écrire quoi que ce soit.
        QFile f(path);
        if (!f.exists() && f.open(QIODevice::WriteOnly)) f.close();
        protect(path);
    }
    QSettings s(path, QSettings::IniFormat);
    if (value.isEmpty()) s.remove(key);
    else s.setValue(key, QString::fromLatin1(value.toUtf8().toBase64()));
    s.sync();
    protect(path);
    if (s.status() != QSettings::NoError) {
        if (error) *error = QStringLiteral("écriture impossible dans %1").arg(path);
        return false;
    }
    return true;
}

QString loadSecret(const QString& key) {
    QSettings s(secretsPath(), QSettings::IniFormat);
    return QString::fromUtf8(QByteArray::fromBase64(s.value(key).toString().toLatin1()));
}

void deleteSecret(const QString& key) { storeSecret(key, QString()); }

QString secretBackendName() { return QStringLiteral("fichier réservé à votre compte (%1), non chiffré").arg(secretsPath()); }

#endif

} // namespace cao::ai
