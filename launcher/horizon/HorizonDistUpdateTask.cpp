// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonDistUpdateTask.h"

#include "Application.h"
#include "HorizonStore.h"
#include "net/Download.h"

namespace Horizon {

namespace {
constexpr int kMaxRoleSteps = 64;
}

DistUpdateTask::DistUpdateTask(bool withRegistry) : m_withRegistry(withRegistry) {}

bool DistUpdateTask::abort()
{
    if (m_job)
        m_job->abort();
    emitAborted();
    return true;
}

void DistUpdateTask::fetch(const QString& tag, const QString& file, Done done)
{
    const QUrl url(Dist::fill(Dist::builtInBase(), tag, file));
    auto [action, data] = Net::Download::makeByteArray(url);
    m_job = makeShared<NetJob>("Horizon::Dist", APPLICATION->network());
    m_job->setAskRetry(false);
    m_job->addNetAction(action);
    auto request = action.get();
    connect(m_job.get(), &Task::finished, this, [this, request, data, done] {
        if (!isRunning())
            return;
        const bool ok = m_job->wasSuccessful();
        done(ok, request->replyStatusCode(), ok ? *data : QByteArray());
    });
    m_job->start();
}

void DistUpdateTask::executeTask()
{
    setStatus(tr("Checking Horizon's signed lists"));
    nextRoles();
}

void DistUpdateTask::nextRoles()
{
    const auto trusted = Store::trustedRoles();
    const auto file = QString("roles-%1.json").arg(trusted.epoch + 1);
    fetch("dist", file, [this, trusted, file](bool ok, int status, const QByteArray& data) {
        if (!ok) {
            if (status == 404 || status == 403) {
                // no newer epoch: the trusted roles are current
                fetchList(0);
            } else {
                m_warnings << tr("Could not reach Horizon's servers (%1): using the lists downloaded before.").arg(file);
                finish();
            }
            return;
        }
        QString error;
        auto roles = Dist::nextRoles(trusted, data, &error);
        if (!roles) {
            emitFailed(tr("Horizon's %1 was refused: %2").arg(file, error));
            return;
        }
        Store::saveRoles(*roles);
        if (++m_steps >= kMaxRoleSteps) {
            fetchList(0);
            return;
        }
        nextRoles();
    });
}

void DistUpdateTask::fetchList(int index)
{
    QList<Dist::Kind> kinds{ Dist::Kind::Releases };
    if (m_withRegistry)
        kinds << Dist::Kind::Registry;
    if (index >= kinds.size()) {
        finish();
        return;
    }
    const auto kind = kinds[index];
    const auto file = Dist::kindName(kind) + ".json";
    setProgress(index + 1, kinds.size() + 1);
    fetch("dist", file, [this, kind, file, index](bool ok, int, const QByteArray& data) {
        if (!ok) {
            m_warnings << tr("Could not download Horizon's %1: using the one downloaded before.").arg(file);
            fetchList(index + 1);
            return;
        }
        const auto roles = Store::trustedRoles();
        auto stored = Store::storedList(kind);
        QString error;
        auto list = Dist::acceptList(kind, data, roles, stored ? &*stored : nullptr, &error);
        if (!list) {
            // a refused list is never used, and the stored one stays
            emitFailed(tr("Horizon's %1 was refused: %2").arg(file, error));
            return;
        }
        Store::saveList(*list);
        fetchList(index + 1);
    });
}

void DistUpdateTask::finish()
{
    for (const auto& w : m_warnings)
        qWarning() << "Horizon:" << w;
    // offline is fine as long as there is a verified releases list to work from
    QString error;
    if (!Store::storedList(Dist::Kind::Releases, &error)) {
        emitFailed(m_warnings.isEmpty() ? error : m_warnings.join('\n'));
        return;
    }
    if (!m_warnings.isEmpty())
        setDetails(m_warnings.join('\n'));
    emitSucceeded();
}

}  // namespace Horizon
