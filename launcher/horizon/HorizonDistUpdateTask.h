// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>

#include "net/NetJob.h"
#include "tasks/Task.h"

namespace Horizon {

/// Brings Horizon's signed lists up to date: walks roles-<n>.json from the stored checkpoint, then
/// fetches releases.json and registry.json and keeps them if they verify and are not older than the
/// stored ones. Offline, the stored lists stay usable: the task then succeeds with a warning.
class DistUpdateTask : public Task {
    Q_OBJECT
   public:
    /// with `withRegistry` false only the roles and the releases list are updated
    explicit DistUpdateTask(bool withRegistry = true);

    bool canAbort() const override { return true; }
    bool abort() override;

   protected:
    void executeTask() override;

   private:
    using Done = std::function<void(bool ok, int status, const QByteArray& data)>;
    void fetch(const QString& tag, const QString& file, Done done);
    void nextRoles();
    void fetchList(int index);
    void finish();

    bool m_withRegistry;
    int m_steps = 0;
    QStringList m_warnings;
    NetJob::Ptr m_job;
};

}  // namespace Horizon
