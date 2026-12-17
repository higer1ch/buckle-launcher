// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QString>

namespace Horizon {

/// Проверка подписи minisign (https://jedisct1.github.io/minisign/).
/// publicKey — base64 строка ключа (как поле `key` в index.json, "RWT..."), можно с первой строкой "untrusted comment".
/// signature — полный текст файла .minisig (4 строки). Поддерживаются обе схемы: "Ed" (старая) и "ED" (BLAKE2b-512).
/// При ошибке возвращает false и пишет причину в error (если передан).
bool minisignVerify(const QString& publicKey, const QByteArray& data, const QString& signature, QString* error = nullptr);

}  // namespace Horizon
