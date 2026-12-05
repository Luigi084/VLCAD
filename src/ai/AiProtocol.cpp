#include "AiProtocol.h"

#include <QJsonDocument>

namespace cao::ai {
namespace {

QJsonObject parseObject(const QJsonValue& v) {
    if (v.isObject()) return v.toObject();
    if (v.isString()) return QJsonDocument::fromJson(v.toString().toUtf8()).object();
    return {};
}

QString trimSlash(QString s) {
    while (s.endsWith('/')) s.chop(1);
    return s;
}

void addAuth(const ProviderConfig& cfg, HttpRequest& r) {
    switch (cfg.provider) {
    case Provider::Anthropic:
        r.headers.append(qMakePair(QByteArray("x-api-key"), QByteArray(cfg.apiKey.toUtf8())));
        r.headers.append(qMakePair(QByteArray("anthropic-version"), QByteArray("2023-06-01")));
        break;
    case Provider::OpenAI:
        r.headers.append(qMakePair(QByteArray("Authorization"), QByteArray("Bearer " + cfg.apiKey.toUtf8())));
        break;
    case Provider::Ollama:
        // Ollama seul n'a pas d'identifiant ; un proxy devant lui peut demander un jeton ou un identifiant.
        if (!cfg.apiKey.isEmpty()) r.headers.append(qMakePair(QByteArray("Authorization"), QByteArray("Bearer " + cfg.apiKey.toUtf8())));
        else if (!cfg.user.isEmpty()) r.headers.append(qMakePair(QByteArray("Authorization"), QByteArray("Basic " + (cfg.user + ':' + cfg.password).toUtf8().toBase64())));
        break;
    case Provider::Custom:
        break;   // protocole propre (CustomAiClient)
    }
}

QString httpError(int status, const QByteArray& body) {
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    QString msg;
    const QJsonValue e = o.value("error");
    if (e.isObject()) msg = e.toObject().value("message").toString();
    else if (e.isString()) msg = e.toString();
    if (msg.isEmpty()) msg = QString::fromUtf8(body.left(300)).trimmed();
    QString hint;
    if (status == 401 || status == 403) hint = QStringLiteral(" (clé API refusée : vérifiez-la dans Réglages IA)");
    else if (status == 404) hint = QStringLiteral(" (modèle ou adresse introuvable)");
    else if (status == 429) hint = QStringLiteral(" (limite de débit ou crédit épuisé chez le fournisseur)");
    else if (status >= 500) hint = QStringLiteral(" (serveur du fournisseur indisponible, réessayez)");
    return QStringLiteral("HTTP %1%2 : %3").arg(status).arg(hint, msg);
}

} // namespace

QString providerName(Provider p) {
    switch (p) {
    case Provider::Anthropic: return QStringLiteral("Claude (Anthropic)");
    case Provider::OpenAI: return QStringLiteral("ChatGPT (OpenAI)");
    case Provider::Ollama: return QStringLiteral("Ollama (serveur local)");
    case Provider::Custom: return QStringLiteral("IA personnalisée");
    }
    return {};
}

QString defaultBaseUrl(Provider p) {
    switch (p) {
    case Provider::Anthropic: return QStringLiteral("https://api.anthropic.com");
    case Provider::OpenAI: return QStringLiteral("https://api.openai.com");
    case Provider::Ollama: return QStringLiteral("http://localhost:11434");
    case Provider::Custom: return {};
    }
    return {};
}

HttpRequest buildChatRequest(const ProviderConfig& cfg, const QString& system, const std::vector<ChatMessage>& messages,
                             const QJsonArray& tools) {
    HttpRequest r;
    const QString base = trimSlash(cfg.baseUrl.isEmpty() ? defaultBaseUrl(cfg.provider) : cfg.baseUrl);
    r.headers.append(qMakePair(QByteArray("Content-Type"), QByteArray("application/json")));
    addAuth(cfg, r);
    QJsonObject body;
    body["model"] = cfg.model;

    if (cfg.provider == Provider::Anthropic) {
        r.url = QUrl(base + "/v1/messages");
        body["max_tokens"] = cfg.maxTokens;
        // Notice et outils mis en cache (relus à prix réduit d'un appel à l'autre).
        QJsonObject sys{{"type", "text"}, {"text", system}, {"cache_control", QJsonObject{{"type", "ephemeral"}}}};
        body["system"] = QJsonArray{sys};
        if (!tools.isEmpty()) {
            QJsonArray t = tools;
            QJsonObject last = t.last().toObject();
            last["cache_control"] = QJsonObject{{"type", "ephemeral"}};
            t[t.size() - 1] = last;
            body["tools"] = t;
        }
        QJsonArray msgs;
        QJsonArray pendingResults;   // résultats d'outils consécutifs : un seul message « user »
        auto flush = [&] {
            if (!pendingResults.isEmpty()) {
                msgs.append(QJsonObject{{"role", "user"}, {"content", pendingResults}});
                pendingResults = QJsonArray();
            }
        };
        for (const ChatMessage& m : messages) {
            if (m.role == ChatMessage::Role::Tool) {
                pendingResults.append(QJsonObject{{"type", "tool_result"}, {"tool_use_id", m.toolCallId}, {"content", m.text}, {"is_error", m.toolError}});
                continue;
            }
            if (m.role == ChatMessage::Role::User) {
                // Message qui suit des résultats d'outils (demande arrêtée puis nouvelle demande) : même message « user ».
                if (!pendingResults.isEmpty()) {
                    pendingResults.append(QJsonObject{{"type", "text"}, {"text", m.text}});
                    flush();
                } else {
                    msgs.append(QJsonObject{{"role", "user"}, {"content", m.text}});
                }
            } else {
                flush();
                QJsonArray content;
                if (!m.text.isEmpty()) content.append(QJsonObject{{"type", "text"}, {"text", m.text}});
                for (const ToolCall& c : m.calls) content.append(QJsonObject{{"type", "tool_use"}, {"id", c.id}, {"name", c.name}, {"input", c.args}});
                if (content.isEmpty()) content.append(QJsonObject{{"type", "text"}, {"text", "…"}});
                msgs.append(QJsonObject{{"role", "assistant"}, {"content", content}});
            }
        }
        flush();
        body["messages"] = msgs;
    } else {
        // OpenAI Chat Completions et Ollama /api/chat : même forme de messages, outils au format « function ».
        const bool ollama = cfg.provider == Provider::Ollama;
        r.url = QUrl(base + (ollama ? "/api/chat" : "/v1/chat/completions"));
        if (!tools.isEmpty()) {
            QJsonArray t;
            for (const QJsonValue& v : tools) {
                const QJsonObject o = v.toObject();
                t.append(QJsonObject{{"type", "function"},
                                     {"function", QJsonObject{{"name", o.value("name")}, {"description", o.value("description")}, {"parameters", o.value("input_schema")}}}});
            }
            body["tools"] = t;
        }
        QJsonArray msgs;
        msgs.append(QJsonObject{{"role", "system"}, {"content", system}});
        for (const ChatMessage& m : messages) {
            if (m.role == ChatMessage::Role::User) {
                msgs.append(QJsonObject{{"role", "user"}, {"content", m.text}});
            } else if (m.role == ChatMessage::Role::Tool) {
                QJsonObject o{{"role", "tool"}, {"content", m.text}};
                if (ollama) o["tool_name"] = m.toolName;
                else o["tool_call_id"] = m.toolCallId;
                msgs.append(o);
            } else {
                QJsonObject o{{"role", "assistant"}, {"content", m.text}};
                if (!m.calls.empty()) {
                    QJsonArray calls;
                    for (const ToolCall& c : m.calls) {
                        if (ollama) {
                            calls.append(QJsonObject{{"function", QJsonObject{{"name", c.name}, {"arguments", c.args}}}});
                        } else {
                            calls.append(QJsonObject{{"id", c.id}, {"type", "function"},
                                                     {"function", QJsonObject{{"name", c.name},
                                                                              {"arguments", QString::fromUtf8(QJsonDocument(c.args).toJson(QJsonDocument::Compact))}}}});
                        }
                    }
                    o["tool_calls"] = calls;
                }
                msgs.append(o);
            }
        }
        body["messages"] = msgs;
        if (ollama) {
            body["stream"] = false;
            body["options"] = QJsonObject{{"num_ctx", cfg.contextTokens}};
        }
    }
    r.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
    return r;
}

ChatReply parseChatReply(Provider p, int httpStatus, const QByteArray& body) {
    ChatReply out;
    if (httpStatus < 200 || httpStatus >= 300) {
        out.error = httpError(httpStatus, body);
        return out;
    }
    QJsonParseError pe;
    const QJsonObject o = QJsonDocument::fromJson(body, &pe).object();
    if (pe.error != QJsonParseError::NoError) {
        out.error = QStringLiteral("réponse illisible (%1).").arg(pe.errorString());
        return out;
    }
    int autoId = 0;
    if (p == Provider::Anthropic) {
        if (o.value("type").toString() == "error") {
            out.error = o.value("error").toObject().value("message").toString();
            return out;
        }
        for (const QJsonValue& v : o.value("content").toArray()) {
            const QJsonObject c = v.toObject();
            const QString t = c.value("type").toString();
            if (t == "text") out.text += c.value("text").toString();
            else if (t == "tool_use") out.calls.push_back({c.value("id").toString(), c.value("name").toString(), c.value("input").toObject()});
        }
        const QJsonObject u = o.value("usage").toObject();
        out.inputTokens = u.value("input_tokens").toInt() + u.value("cache_read_input_tokens").toInt() + u.value("cache_creation_input_tokens").toInt();
        out.cachedTokens = u.value("cache_read_input_tokens").toInt();
        out.outputTokens = u.value("output_tokens").toInt();
    } else {
        QJsonObject msg;
        if (p == Provider::OpenAI) {
            const QJsonArray choices = o.value("choices").toArray();
            if (choices.isEmpty()) {
                out.error = QStringLiteral("réponse sans contenu.");
                return out;
            }
            msg = choices.first().toObject().value("message").toObject();
            const QJsonObject u = o.value("usage").toObject();
            out.inputTokens = u.value("prompt_tokens").toInt();
            out.outputTokens = u.value("completion_tokens").toInt();
            out.cachedTokens = u.value("prompt_tokens_details").toObject().value("cached_tokens").toInt();
        } else {
            if (o.contains("error")) {
                out.error = o.value("error").toString();
                return out;
            }
            msg = o.value("message").toObject();
            out.inputTokens = o.value("prompt_eval_count").toInt();
            out.outputTokens = o.value("eval_count").toInt();
        }
        out.text = msg.value("content").toString();
        for (const QJsonValue& v : msg.value("tool_calls").toArray()) {
            const QJsonObject c = v.toObject();
            const QJsonObject f = c.value("function").toObject();
            QString id = c.value("id").toString();
            if (id.isEmpty()) id = QStringLiteral("call_%1").arg(++autoId);
            out.calls.push_back({id, f.value("name").toString(), parseObject(f.value("arguments"))});
        }
    }
    out.ok = true;
    return out;
}

HttpRequest buildModelsRequest(const ProviderConfig& cfg) {
    HttpRequest r;
    const QString base = trimSlash(cfg.baseUrl.isEmpty() ? defaultBaseUrl(cfg.provider) : cfg.baseUrl);
    r.url = QUrl(base + (cfg.provider == Provider::Ollama ? "/api/tags" : "/v1/models"));
    addAuth(cfg, r);
    return r;
}

QStringList parseModels(Provider p, int httpStatus, const QByteArray& body, QString* error) {
    QStringList out;
    if (httpStatus < 200 || httpStatus >= 300) {
        if (error) *error = httpError(httpStatus, body);
        return out;
    }
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    if (p == Provider::Ollama) {
        for (const QJsonValue& v : o.value("models").toArray()) out << v.toObject().value("name").toString();
    } else {
        for (const QJsonValue& v : o.value("data").toArray()) {
            const QString id = v.toObject().value("id").toString();
            // OpenAI : seulement les modèles de conversation (pas embeddings, audio, images…).
            if (p == Provider::OpenAI && !(id.startsWith("gpt") || id.startsWith('o'))) continue;
            if (p == Provider::OpenAI && (id.contains("audio") || id.contains("realtime") || id.contains("tts") || id.contains("transcribe") ||
                                          id.contains("image") || id.contains("search")))
                continue;
            out << id;
        }
    }
    out.removeAll(QString());
    out.sort();
    if (out.isEmpty() && error) *error = QStringLiteral("aucun modèle trouvé.");
    return out;
}

} // namespace cao::ai
