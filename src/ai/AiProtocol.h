#pragma once
#include <vector>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace cao::ai {

// Fournisseurs : Claude (API Anthropic Messages), ChatGPT (API OpenAI Chat Completions), Ollama (API native /api/chat),
// IA personnalisée (serveur personnel, protocole « VLCAD ↔ IA locale » v1 : voir CustomAi.h ; pas de requête de chat ici).
enum class Provider { Anthropic = 0, OpenAI = 1, Ollama = 2, Custom = 3 };
constexpr int kProviderCount = 4;

struct ProviderConfig {
    Provider provider = Provider::Anthropic;
    QString baseUrl;        // vide : adresse officielle ; Ollama : http://IP:11434
    QString model;
    QString apiKey;         // clé API (Anthropic, OpenAI) ou jeton d'un proxy devant Ollama (Bearer)
    QString user, password; // Ollama derrière un proxy à identifiant (authentification Basic), facultatif
    int maxTokens = 8192;   // longueur maximale d'une réponse (Anthropic)
    int contextTokens = 16384;   // Ollama : taille du contexte (num_ctx), sinon la notice serait tronquée
};

QString providerName(Provider p);
QString defaultBaseUrl(Provider p);

struct ToolCall {
    QString id;
    QString name;
    QJsonObject args;
};

// Message de la conversation, indépendant du fournisseur.
struct ChatMessage {
    enum class Role { User, Assistant, Tool } role = Role::User;
    QString text;                    // User, Assistant ; Tool : résultat de l'outil
    std::vector<ToolCall> calls;     // Assistant : appels d'outils demandés
    QString toolCallId, toolName;    // Tool
    bool toolError = false;
};

struct HttpRequest {
    QUrl url;
    QList<QPair<QByteArray, QByteArray>> headers;
    QByteArray body;   // vide : requête GET
};

// Requête de conversation. tools : schémas neutres (name, description, input_schema) ; vide = sans outils.
HttpRequest buildChatRequest(const ProviderConfig& cfg, const QString& system, const std::vector<ChatMessage>& messages,
                             const QJsonArray& tools);

struct ChatReply {
    bool ok = false;
    QString error;
    QString text;
    std::vector<ToolCall> calls;
    int inputTokens = 0, outputTokens = 0, cachedTokens = 0;
};
ChatReply parseChatReply(Provider p, int httpStatus, const QByteArray& body);

// Liste des modèles disponibles (bouton « Lister les modèles »).
HttpRequest buildModelsRequest(const ProviderConfig& cfg);
QStringList parseModels(Provider p, int httpStatus, const QByteArray& body, QString* error = nullptr);

} // namespace cao::ai
