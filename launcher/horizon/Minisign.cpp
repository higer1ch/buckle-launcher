// SPDX-License-Identifier: GPL-3.0-only
#include "Minisign.h"

#include <QCryptographicHash>
#include <QStringList>

#include "Ed25519.h"

namespace Horizon {

namespace {

bool fail(QString* error, const QString& why)
{
    if (error)
        *error = why;
    return false;
}

QByteArray decodeBase64Strict(const QString& text, bool* ok)
{
    auto result = QByteArray::fromBase64Encoding(text.trimmed().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    *ok = bool(result);
    return result.decoded;
}

QStringList contentLines(const QString& text)
{
    QStringList out;
    for (auto line : text.split('\n')) {
        line = line.trimmed();
        if (!line.isEmpty())
            out << line;
    }
    return out;
}

}  // namespace

bool minisignVerify(const QString& publicKey, const QByteArray& data, const QString& signature, QString* error)
{
    // public key: optional comment line, then base64("Ed" + key id (8) + key (32))
    auto keyLines = contentLines(publicKey);
    if (!keyLines.isEmpty() && keyLines.first().startsWith("untrusted comment:"))
        keyLines.removeFirst();
    if (keyLines.isEmpty())
        return fail(error, "empty public key");
    bool ok = false;
    const QByteArray key = decodeBase64Strict(keyLines.first(), &ok);
    if (!ok || key.size() != 42 || key.left(2) != "Ed")
        return fail(error, "malformed public key");
    const QByteArray keyId = key.mid(2, 8);
    const QByteArray pk = key.mid(10, 32);

    // signature: untrusted comment, base64(alg + key id + sig), trusted comment, base64(global sig)
    const auto sigLines = contentLines(signature);
    if (sigLines.size() < 4 || !sigLines[0].startsWith("untrusted comment:") || !sigLines[2].startsWith("trusted comment: "))
        return fail(error, "malformed signature file");
    const QByteArray sigBlob = decodeBase64Strict(sigLines[1], &ok);
    if (!ok || sigBlob.size() != 74)
        return fail(error, "malformed signature");
    const QByteArray alg = sigBlob.left(2);
    if (sigBlob.mid(2, 8) != keyId)
        return fail(error, "signed with another key");
    const QByteArray sig = sigBlob.mid(10, 64);

    QByteArray signedData;
    if (alg == "ED") {
        signedData = QCryptographicHash::hash(data, QCryptographicHash::Blake2b_512);
    } else if (alg == "Ed") {
        signedData = data;
    } else {
        return fail(error, "unknown signature algorithm");
    }
    if (!ed25519Verify(pk, signedData, sig))
        return fail(error, "signature does not match the file");

    // the trusted comment is signed together with the signature
    const QByteArray trustedComment = sigLines[2].mid(QStringLiteral("trusted comment: ").size()).toUtf8();
    const QByteArray globalSig = decodeBase64Strict(sigLines[3], &ok);
    if (!ok || globalSig.size() != 64)
        return fail(error, "malformed global signature");
    if (!ed25519Verify(pk, sig + trustedComment, globalSig))
        return fail(error, "trusted comment signature does not match");
    return true;
}

}  // namespace Horizon
