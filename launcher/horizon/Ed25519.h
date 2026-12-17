// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>

namespace Horizon {

/// Проверка подписи Ed25519 (RFC 8032). Ключ 32 байта, подпись 64 байта.
/// Арифметика по образцу TweetNaCl (общественное достояние), хеш SHA-512 — из Qt.
bool ed25519Verify(const QByteArray& publicKey, const QByteArray& message, const QByteArray& signature);

}  // namespace Horizon
